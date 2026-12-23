#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace ghost
{
GhostProcessor::GhostProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                          // 1.2: optional Key (sidechain) for Detect From: Key and Breath's Key mode.
                          .withInput ("Key (Sidechain)", juce::AudioChannelSet::stereo(), false)),
      state (*this, nullptr, "GHOST", createLayout()),
      midiLearn (*this)
{
    engine.attach (state);
    abSlots[0] = abSlots[1] = captureValues();
    startTimerHz (30); // MIDI-learned CCs reach the parameters within ~33 ms
    for (int s = 0; s < kNumSlots; ++s)
        state.addParameterListener (spec (slotTypePid (s)).id, this);
    state.addParameterListener (spec (EC_QUALITY).id, this);
}

GhostProcessor::~GhostProcessor()
{
    stopTimer();
    if (conjureThread.joinable()) conjureThread.join();   // a Conjure in flight finishes (under a second)
    for (int s = 0; s < kNumSlots; ++s)
        state.removeParameterListener (spec (slotTypePid (s)).id, this);
    state.removeParameterListener (spec (EC_QUALITY).id, this);
}

void GhostProcessor::parameterChanged (const juce::String&, float)
{
    reportLatency (engine.latencyForCurrentParams());
}

void GhostProcessor::reportLatency (int latency)
{
    // Called from the audio thread and from parameter listeners (which can run on any thread,
    // the audio thread included). Our own atomic says whether anything changed, so nobody reads
    // JUCE's plain-int latency while another thread writes it, and a try-lock keeps two
    // reporters from interleaving without ever blocking. A reporter that finds the lock busy
    // skips: the other one is reporting, and processBlock re-checks every block.
    if (latency == reportedLatency.load (std::memory_order_acquire)) return;
    const juce::SpinLock::ScopedTryLockType tl (latencyLock);
    if (! tl.isLocked()) return;
    reportedLatency.store (latency, std::memory_order_release);
    setLatencySamples (latency);
}

void GhostProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    player.prepare (sampleRate, samplesPerBlock);
    bypassRing.setSize (2, kBypassRing);
    bypassRing.clear();
    bypassWrite = 0;
    delayedDry.setSize (2, std::max (1, samplesPerBlock));
    keyScratch.setSize (2, std::max (1, samplesPerBlock));
    wasBypassed = false;
    reportLatency (engine.latency());
}

void GhostProcessor::reset()
{
    // Hosts call this on stop or seek, and some while the music is still sounding
    // (VST3 setProcessing, CLAP reset), from any thread: the engine clears the tails
    // on the audio thread, at once over silence and faded to dry otherwise.
    engine.requestReset();
}

bool GhostProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    const auto in = layouts.getMainInputChannelSet();
    if (! (in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono() || in.isDisabled()))
        return false;
    // Key (optional): off, mono or stereo.
    if (layouts.inputBuses.size() > 1)
    {
        const auto key = layouts.getChannelSet (true, 1);
        if (! key.isDisabled() && key != juce::AudioChannelSet::mono() && key != juce::AudioChannelSet::stereo())
            return false;
    }
    return true;
}

int GhostProcessor::captureKey (const juce::AudioBuffer<float>& buffer)
{
    // Read the Key before anything writes to the buffer: with a mono main input the
    // Key's first channel sits where the right output channel goes.
    if (getBusCount (true) < 2 || ! getBus (true, 1)->isEnabled()) return 0;
    const int first = getChannelIndexInProcessBlockBuffer (true, 1, 0);
    const int count = juce::jmin (getBus (true, 1)->getNumberOfChannels(), buffer.getNumChannels() - first, 2);
    if (count <= 0) return 0;
    const int n = buffer.getNumSamples();
    if (keyScratch.getNumSamples() < n) keyScratch.setSize (2, n, false, false, true);   // a host over its block size
    for (int c = 0; c < count; ++c) keyScratch.copyFrom (c, 0, buffer, first + c, 0, n);
    return count;
}

TransportInfo GhostProcessor::readTransport()
{
    TransportInfo tr;
    if (auto* head = getPlayHead())
        if (auto pos = head->getPosition())
        {
            tr.playing = pos->getIsPlaying();
            if (auto ppq = pos->getPpqPosition())     { tr.hasPpq = true; tr.ppq = *ppq; }
            if (auto bpm = pos->getBpm())             { tr.hasBpm = true; tr.bpm = *bpm; }
            if (auto t = pos->getTimeInSamples())     { tr.hasSamplePos = true; tr.samplePos = *t; }
        }
    return tr;
}

void GhostProcessor::prepareInput (juce::AudioBuffer<float>& buffer)
{
    const int n = buffer.getNumSamples();
    const int ins = getMainBusNumInputChannels();   // not the Key's channels
    if (ins == 0) buffer.clear();
    else if (ins == 1) buffer.copyFrom (1, 0, buffer, 0, 0, n); // mono in -> stereo out
    if (isStandalone())
        player.addTo (buffer);
}

void GhostProcessor::delayDry (const juce::AudioBuffer<float>& in, int latency)
{
    const int n = in.getNumSamples();
    // Hosts may occasionally exceed the announced block size.
    if (delayedDry.getNumSamples() < n) delayedDry.setSize (2, n, false, false, true);
    latency = juce::jlimit (0, kBypassRing - 1, latency);
    for (int c = 0; c < 2; ++c)
    {
        auto* ring = bypassRing.getWritePointer (c);
        const auto* src = in.getReadPointer (c);
        auto* out = delayedDry.getWritePointer (c);
        int w = bypassWrite;
        for (int i = 0; i < n; ++i)
        {
            ring[w] = src[i];
            out[i] = ring[(w - latency) & (kBypassRing - 1)];
            w = (w + 1) & (kBypassRing - 1);
        }
    }
    bypassWrite = (bypassWrite + n) & (kBypassRing - 1);
}

void GhostProcessor::crossfade (juce::AudioBuffer<float>& buffer, bool towardsDry)
{
    const int len = std::min (kFade, buffer.getNumSamples());
    for (int c = 0; c < 2; ++c)
    {
        auto* d = buffer.getWritePointer (c);
        const auto* dry = delayedDry.getReadPointer (c);
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            const float t = i < len ? (float) (i + 1) / (float) len : 1.0f;
            const float w = towardsDry ? t : 1.0f - t;
            d[i] += (dry[i] - d[i]) * w;
        }
    }
}

void GhostProcessor::handleMidi (const juce::MidiBuffer& midi, bool playPads)
{
    // Notes 36-40 (C1 to E1 in most DAWs, any channel) hold the five pads.
    constexpr int kFirstPadNote = 36;
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isController())
            midiLearn.handleCc (m.getControllerNumber(), m.getControllerValue());
        else if (playPads && (m.isNoteOn() || m.isNoteOff()))
        {
            const int pad = m.getNoteNumber() - kFirstPadNote;
            if (juce::isPositiveAndBelow (pad, (int) Engine::kNumMidiPads))
                engine.midiPads[(size_t) pad].store (m.isNoteOn(), std::memory_order_relaxed);
        }
        else if (m.isAllNotesOff() || m.isAllSoundOff())
            for (auto& p : engine.midiPads) p.store (false, std::memory_order_relaxed);
    }
}

void GhostProcessor::timerCallback()
{
    midiLearn.applyPending();
    applyPendingConjure();
}

// --- Conjure (1.3), Styles and Mutate (1.4) ---------------------------------------------
ConjureRequest GhostProcessor::makeConjureRequest (bool newChain, uint32_t seed, bool mutate)
{
    ConjureRequest req;
    req.current.resize ((size_t) NUM_PARAMS);
    for (int i = 0; i < NUM_PARAMS; ++i) req.current[(size_t) i] = paramValue (i);
    for (int s = 0; s < kNumSlots; ++s) req.locked[(size_t) s] = slotLocks[(size_t) s].load();
    req.newChain = newChain;
    req.seed = seed;
    req.style = juce::jlimit (0, (int) CS_Count - 1, ui.conjureStyle.load());
    req.mutate = mutate;
    req.mutateAmount = juce::jlimit (0, 2, ui.mutateAmount.load());
    return req;
}

void GhostProcessor::applyConjured (const ConjureResult& r, bool mutated)
{
    if (! r.ok) return;
    juce::String previousName;
    {
        const juce::ScopedLock sl (sessionLock);
        previousName = presetName;
        conjureUndo.push_back ({ captureValues(), presetName });
        if (conjureUndo.size() > 16) conjureUndo.erase (conjureUndo.begin());
    }
    // A whole new sound, like a preset: through the gate. A mutation keeps the corners
    // (it is the same sound, moved a little); a new sound clears them.
    lowkei::SoundChangeGate::Scope change (engine.soundGate);
    for (int i = 0; i < NUM_PARAMS; ++i)
    {
        if (! isSoundParameter (i)) continue;
        if (std::abs (paramValue (i) - r.plain[(size_t) i]) > 1.0e-6f) setParamValue (i, r.plain[(size_t) i]);
    }
    conjureLevel.store (r.levelDb);
    if (mutated)
        setPresetName (previousName.endsWith (" (Mutated)") ? previousName : previousName + " (Mutated)");
    else
    {
        for (int c = 0; c < 4; ++c) clearCorner (c);
        setPresetName ("Conjured " + juce::String (++conjureCount));
    }
    updateHostDisplay (ChangeDetails().withParameterInfoChanged (true));
}

void GhostProcessor::startConjure (ConjureRequest req, bool mutated)
{
    if (conjuring.exchange (true)) return;
    if (conjureThread.joinable()) conjureThread.join();
    conjureThread = std::thread ([this, req = std::move (req), mutated]
    {
        auto result = std::make_unique<ConjureResult> (ghost::conjure (req));
        const juce::ScopedLock sl (sessionLock);
        conjureReady = std::move (result);
        pendingIsMutate = mutated;
    });
}

void GhostProcessor::conjure (bool newChain)
{
    if (conjuring.load()) return;
    startConjure (makeConjureRequest (newChain, static_cast<uint32_t> (juce::Random::getSystemRandom().nextInt()) | 1u), false);
}

void GhostProcessor::mutate()
{
    if (conjuring.load()) return;
    startConjure (makeConjureRequest (false, static_cast<uint32_t> (juce::Random::getSystemRandom().nextInt()) | 1u, true), true);
}

void GhostProcessor::applyPendingConjure()
{
    std::unique_ptr<ConjureResult> ready;
    bool mutated = false;
    {
        const juce::ScopedLock sl (sessionLock);
        ready = std::move (conjureReady);
        mutated = pendingIsMutate;
    }
    if (ready == nullptr) return;
    applyConjured (*ready, mutated);
    conjuring.store (false);
}

ConjureResult GhostProcessor::conjureNow (bool newChain, uint32_t seed)
{
    const auto r = ghost::conjure (makeConjureRequest (newChain, seed));
    applyConjured (r, false);
    return r;
}

ConjureResult GhostProcessor::mutateNow (uint32_t seed)
{
    const auto r = ghost::conjure (makeConjureRequest (false, seed, true));
    applyConjured (r, true);
    return r;
}

bool GhostProcessor::undoConjure()
{
    UndoEntry previous;
    {
        const juce::ScopedLock sl (sessionLock);
        if (conjureUndo.empty()) return false;
        previous = std::move (conjureUndo.back());
        conjureUndo.pop_back();
    }
    lowkei::SoundChangeGate::Scope change (engine.soundGate);
    applyValues (previous.values);
    setPresetName (previous.name);
    return true;
}

void GhostProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    handleMidi (midi, true);
    midi.clear(); // Ghost is an effect: nothing is passed on
    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2 || n == 0)
        return;
    const int keyChannels = captureKey (buffer);
    prepareInput (buffer);
    delayDry (buffer, engine.latencyForCurrentParams());

    engine.process (buffer.getWritePointer (0), buffer.getWritePointer (1), n, readTransport(),
                    keyChannels > 0 ? keyScratch.getReadPointer (0) : nullptr,
                    keyChannels > 1 ? keyScratch.getReadPointer (1) : nullptr);

    if (wasBypassed) // coming back from bypass: fade from the delayed dry into Ghost
    {
        crossfade (buffer, false);
        wasBypassed = false;
    }
    reportLatency (engine.latency());
}

void GhostProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    // MIDI learn keeps working while bypassed; pads are released so nothing
    // is left held when the plug-in comes back.
    handleMidi (midi, false);
    for (auto& p : engine.midiPads) p.store (false, std::memory_order_relaxed);
    midi.clear();
    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2 || n == 0)
        return;
    const int keyChannels = captureKey (buffer);
    prepareInput (buffer);
    const int latency = engine.latencyForCurrentParams();
    delayDry (buffer, latency);

    if (! wasBypassed)
    {
        // Entering bypass: run Ghost once more and fade it out into the delayed dry.
        engine.process (buffer.getWritePointer (0), buffer.getWritePointer (1), n, readTransport(),
                        keyChannels > 0 ? keyScratch.getReadPointer (0) : nullptr,
                        keyChannels > 1 ? keyScratch.getReadPointer (1) : nullptr);
        crossfade (buffer, true);
        wasBypassed = true;
    }
    else
    {
        for (int c = 0; c < 2; ++c)
            buffer.copyFrom (c, 0, delayedDry, c, 0, n);
    }
    // Report the same latency as when active, so the host never re-aligns.
    reportLatency (latency);
}

// ---- Programs (factory presets exposed to the host, e.g. FL Studio's list) ---
int GhostProcessor::getNumPrograms() { return (int) factoryPresets().size(); }

void GhostProcessor::setCurrentProgram (int index)
{
    if (juce::isPositiveAndBelow (index, getNumPrograms()))
        loadFactoryPreset (index);
}

const juce::String GhostProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, getNumPrograms()) ? factoryPresets()[(size_t) index].name : juce::String();
}

void GhostProcessor::loadFactoryPreset (int index)
{
    const auto& list = factoryPresets();
    if (! juce::isPositiveAndBelow (index, (int) list.size())) return;
    // A whole new sound: the engine fades to dry, swaps every setting at once and
    // fades back in, so a preset never clicks or plays half of each sound.
    lowkei::SoundChangeGate::Scope change (engine.soundGate);
    applyPreset (state, list[(size_t) index]);
    for (int c = 0; c < 4; ++c) clearCorner (c);
    currentProgram = index;
    setPresetName (list[(size_t) index].name);
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

// ---- State ------------------------------------------------------------------
juce::ValueTree GhostProcessor::cornersToTree() const
{
    juce::ValueTree t ("OUIJA");
    for (int c = 0; c < 4; ++c)
    {
        juce::ValueTree corner ("CORNER");
        corner.setProperty ("valid", engine.corners.valid[(size_t) c].load(), nullptr);
        if (engine.corners.valid[(size_t) c].load())
            for (int i = 0; i < NUM_PARAMS; ++i)
                if (isMorphable (i))
                    corner.setProperty (spec (i).id, engine.corners.values[(size_t) c][(size_t) i].load(), nullptr);
        t.appendChild (corner, nullptr);
    }
    return t;
}

void GhostProcessor::cornersFromTree (const juce::ValueTree& t)
{
    for (int c = 0; c < 4; ++c)
    {
        const auto corner = t.getChild (c);
        const bool valid = corner.isValid() && (bool) corner.getProperty ("valid", false);
        for (int i = 0; i < NUM_PARAMS; ++i)
            if (isMorphable (i))
            {
                const float fallback = state.getParameter (spec (i).id)->getValue();
                engine.corners.values[(size_t) c][(size_t) i].store (valid ? (float) corner.getProperty (spec (i).id, fallback) : fallback);
            }
        engine.corners.valid[(size_t) c].store (valid);
    }
}

juce::ValueTree GhostProcessor::soundTree()
{
    // Parameters + Spirit Board corners + the preset name. This is all a preset
    // holds: the view (Easy/Pro, size), the MIDI map and A/B stay with the session.
    auto tree = state.copyState();
    for (auto* tag : { "OUIJA", "UI", "MIDIMAP", "COMPARE" })
        tree.removeChild (tree.getChildWithName (tag), nullptr);
    tree.appendChild (cornersToTree(), nullptr);
    tree.setProperty ("presetName", getPresetName(), nullptr);
    tree.setProperty ("version", JucePlugin_VersionString, nullptr);
    return tree;
}

void GhostProcessor::applySoundTree (const juce::ValueTree& source, bool releasePads)
{
    // User presets and host state loads (Serato's own preset browser loads this way
    // while playing) are sound changes like any preset.
    lowkei::SoundChangeGate::Scope change (engine.soundGate);
    auto tree = source.createCopy();
    const auto corners = tree.getChildWithName ("OUIJA");
    setPresetName (tree.getProperty ("presetName", getPresetName()));
    for (auto* tag : { "UI", "MIDIMAP", "COMPARE" })
        tree.removeChild (tree.getChildWithName (tag), nullptr);
    // A sound saved by an older version lacks the parameters added since (1.2: Detect
    // From, Manifest Mode, Breath Source, Revenant). APVTS would leave those at their
    // *current* values, so a 1.1 session loaded after (say) Detect was set to Key would
    // stay on Key. Every missing parameter loads at its default: the sound it was saved with.
    for (int i = 0; i < NUM_PARAMS; ++i)
        if (! tree.getChildWithProperty ("id", spec (i).id).isValid())
            if (auto* prm = state.getParameter (spec (i).id))
            {
                juce::ValueTree child ("PARAM");
                child.setProperty ("id", spec (i).id, nullptr);
                child.setProperty ("value", prm->convertFrom0to1 (prm->getDefaultValue()), nullptr);
                tree.appendChild (child, nullptr);
            }
    state.replaceState (tree);
    if (releasePads)
        for (int pid : { FX_BANISH, FX_POSSESS, FX_GRAB, FX_SPIRIT, FX_REWIND })
            if (auto* p = state.getParameter (spec (pid).id)) p->setValueNotifyingHost (0.0f);
    cornersFromTree (corners);
}

void GhostProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto tree = soundTree();
    juce::ValueTree uiTree ("UI");
    uiTree.setProperty ("mode", ui.proMode.load() ? "pro" : "easy", nullptr);
    uiTree.setProperty ("reducedMotion", ui.reducedMotion.load(), nullptr);
    uiTree.setProperty ("gpu", ui.gpuRenderer.load(), nullptr);
    if (ui.scaleChosen.load()) uiTree.setProperty ("scale", ui.scale.load(), nullptr);
    uiTree.setProperty ("slot", ui.selectedSlot.load(), nullptr);
    uiTree.setProperty ("tab", ui.rightTab.load(), nullptr);
    uiTree.setProperty ("conjureStyle", ui.conjureStyle.load(), nullptr);   // 1.4
    uiTree.setProperty ("mutateAmount", ui.mutateAmount.load(), nullptr);
    uiTree.setProperty ("ritualLane", ui.ritualLane.load(), nullptr);
    tree.appendChild (uiTree, nullptr);
    midiLearn.writeState (tree);
    writeCompare (tree);
    if (auto xml = tree.createXml())
        copyXmlToBinary (*xml, destData);
}

void GhostProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (juce::Identifier ("GHOST")))   // not state.state: another thread may be replacing it
        return;
    const auto tree = juce::ValueTree::fromXml (*xml);
    // A project restores exactly what was saved, including a latched pad.
    applySoundTree (tree, false);
    midiLearn.readState (tree);
    readCompare (tree);
    const auto uiTree = tree.getChildWithName ("UI");
    if (uiTree.isValid())
    {
        ui.proMode = uiTree.getProperty ("mode", "easy").toString() == "pro";
        ui.reducedMotion = uiTree.getProperty ("reducedMotion", false);
        ui.gpuRenderer = uiTree.getProperty ("gpu", false);
        ui.scaleChosen = uiTree.hasProperty ("scale");
        ui.scale = juce::jlimit (0.6f, 2.0f, (float) uiTree.getProperty ("scale", 1.0f));
        ui.selectedSlot = juce::jlimit (0, kNumSlots - 1, (int) uiTree.getProperty ("slot", 0));
        ui.rightTab = juce::jlimit (0, 3, (int) uiTree.getProperty ("tab", 0));   // 1.4: 3 (Ritual) was clamped to 2 in 1.3
        ui.conjureStyle = juce::jlimit (0, (int) CS_Count - 1, (int) uiTree.getProperty ("conjureStyle", 0));
        ui.mutateAmount = juce::jlimit (0, 2, (int) uiTree.getProperty ("mutateAmount", 1));
        ui.ritualLane = juce::jlimit (0, 1, (int) uiTree.getProperty ("ritualLane", 0));
    }
    // Every parameter may have changed: tell the host to re-read them all
    // (CLAP hosts rescan values on this; clap-validator checks it).
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

// ---- User presets ---------------------------------------------------------
bool GhostProcessor::saveUserPreset (const juce::String& name)
{
    const auto clean = juce::File::createLegalFileName (name.trim());
    if (clean.isEmpty()) return false;
    auto folder = userPresetFolder();
    if (! folder.createDirectory()) return false;
    setPresetName (name.trim());
    auto tree = soundTree(); // the sound only: no view, MIDI map or A/B
    for (auto child : tree)  // and never a held pad
        for (int pid : { FX_BANISH, FX_POSSESS, FX_GRAB, FX_SPIRIT, FX_REWIND })
            if (child.getProperty ("id").toString() == spec (pid).id) child.setProperty ("value", 0.0f, nullptr);
    auto xml = tree.createXml();
    return xml != nullptr && xml->writeTo (folder.getChildFile (clean + ".ghostpreset"));
}

bool GhostProcessor::loadUserPreset (const juce::File& file)
{
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName (state.state.getType())) return false;
    // Presets saved by v1.0 also carried the view settings; only the sound is applied.
    applySoundTree (juce::ValueTree::fromXml (*xml), true);
    setPresetName (file.getFileNameWithoutExtension());
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
    return true;
}

juce::Array<juce::File> GhostProcessor::userPresets() const
{
    auto files = userPresetFolder().findChildFiles (juce::File::findFiles, false, "*.ghostpreset");
    files.sort();
    return files;
}

// ---- Ouija ------------------------------------------------------------------
void GhostProcessor::captureCorner (int corner)
{
    for (int i = 0; i < NUM_PARAMS; ++i)
        if (isMorphable (i))
            engine.corners.values[(size_t) corner][(size_t) i].store (state.getParameter (spec (i).id)->getValue());
    engine.corners.valid[(size_t) corner].store (true);
}

void GhostProcessor::clearCorner (int corner)
{
    engine.corners.valid[(size_t) corner].store (false);
}

void GhostProcessor::summonCorners()
{
    // Seeded variations of the modules that are currently in the chain.
    const auto seed = (uint32_t) paramValue (GL_SEED);
    juce::Array<int> active;
    for (int s = 0; s < kNumSlots; ++s)
        active.addIfNotAlreadyThere ((int) paramValue (slotTypePid (s)));
    for (int c = 0; c < 4; ++c)
    {
        rng::Rand r (rng::hash (seed, 0x0D1A + (uint32_t) c));
        for (int i = 0; i < NUM_PARAMS; ++i)
        {
            if (! isMorphable (i)) continue;
            float v = state.getParameter (spec (i).id)->getValue();
            const int m = spec (i).module;
            const bool isMix = juce::String (spec (i).id).endsWith ("_mix");
            if ((m > 0 && active.contains (m)) || i == GL_ROOM_X || i == GL_ROOM_DEPTH)
                v = juce::jlimit (0.0f, 1.0f, v + r.nextBi() * (isMix ? 0.15f : 0.35f));
            engine.corners.values[(size_t) c][(size_t) i].store (v);
        }
        engine.corners.valid[(size_t) c].store (true);
    }
}

// ---- Mod matrix -------------------------------------------------------------
int GhostProcessor::addModRoute (int source, int pid, float amount)
{
    const int dst = destIndexForParam (pid);
    if (dst <= 0 || source <= MS_None || source >= MS_Count) return -1;
    // Reuse an existing route for the same pair, else take the first free one.
    int target = -1;
    for (int r = 0; r < kNumRoutes && target < 0; ++r)
        if ((int) paramValue (routePid (r, 0)) == source && (int) paramValue (routePid (r, 1)) == dst)
            target = r;
    for (int r = 0; r < kNumRoutes && target < 0; ++r)
        if ((int) paramValue (routePid (r, 0)) == MS_None || (int) paramValue (routePid (r, 1)) == 0)
            target = r;
    if (target < 0) return -1;
    const bool bipolar = source >= MS_W1 && source <= MS_W4;
    setParamValue (routePid (target, 0), (float) source);
    setParamValue (routePid (target, 1), (float) dst);
    setParamValue (routePid (target, 2), amount);
    setParamValue (routePid (target, 3), bipolar ? 1.0f : 0.0f);
    return target;
}

void GhostProcessor::removeModRoutesFor (int pid)
{
    for (int r : routesFor (pid))
    {
        setParamValue (routePid (r, 0), 0.0f);
        setParamValue (routePid (r, 1), 0.0f);
        setParamValue (routePid (r, 2), 0.0f);
    }
}

juce::Array<int> GhostProcessor::routesFor (int pid) const
{
    juce::Array<int> result;
    const int dst = destIndexForParam (pid);
    if (dst <= 0) return result;
    for (int r = 0; r < kNumRoutes; ++r)
        if ((int) paramValue (routePid (r, 1)) == dst && (int) paramValue (routePid (r, 0)) != MS_None
            && std::abs (paramValue (routePid (r, 2))) > 1.0e-6f)
            result.add (r);
    return result;
}

void GhostProcessor::swapSlots (int a, int b)
{
    if (a == b) return;
    lowkei::SoundChangeGate::Scope change (engine.soundGate);   // the chain re-orders at once
    const float ta = paramValue (slotTypePid (a)), tb = paramValue (slotTypePid (b));
    const float ba = paramValue (slotBypassPid (a)), bb = paramValue (slotBypassPid (b));
    setParamValue (slotTypePid (a), tb); setParamValue (slotTypePid (b), ta);
    setParamValue (slotBypassPid (a), bb); setParamValue (slotBypassPid (b), ba);
    // A Conjure lock belongs to the module, so it moves with it (1.3).
    const bool la = slotLocks[(size_t) a].load(), lb = slotLocks[(size_t) b].load();
    slotLocks[(size_t) a].store (lb); slotLocks[(size_t) b].store (la);
}

// ---- MIDI learn helpers -------------------------------------------------------
int GhostProcessor::paramIndex (int pid) const
{
    if (auto* p = state.getParameter (spec (pid).id)) return p->getParameterIndex();
    return -1;
}

// ---- A/B compare and morph --------------------------------------------------------
bool GhostProcessor::isSoundParameter (int index) const
{
    // Everything except the momentary pads: compare and morph never press a pad.
    if (! juce::isPositiveAndBelow (index, NUM_PARAMS)) return false;
    return index < FX_BANISH || index > FX_REWIND;
}

std::vector<float> GhostProcessor::captureValues() const
{
    std::vector<float> v;
    for (auto* p : getParameters()) v.push_back (p->getValue());
    return v;
}

void GhostProcessor::applyValues (const std::vector<float>& values)
{
    const auto& params = getParameters();
    for (int i = 0; i < params.size() && i < (int) values.size(); ++i)
    {
        if (! isSoundParameter (i)) continue;
        if (std::abs (params[i]->getValue() - values[(size_t) i]) > 1.0e-7f)
            params[i]->setValueNotifyingHost (values[(size_t) i]);
    }
}

void GhostProcessor::selectSlot (int slot)
{
    slot = juce::jlimit (0, 1, slot);
    const int current = activeSlot.load();
    if (slot == current) return;
    std::vector<float> recall;
    {
        const juce::ScopedLock sl (sessionLock);
        // Mid-morph, the live sound is a blend: leave the stored slot as it was.
        if (std::abs (morphAmount.load() - (float) current) < 1.0e-6f)
            abSlots[(size_t) current] = captureValues();
        if (! abUsed[(size_t) slot])
        {
            abSlots[(size_t) slot] = abSlots[(size_t) current];
            abUsed[(size_t) slot] = true;
        }
        recall = abSlots[(size_t) slot];
    }
    activeSlot.store (slot);
    morphAmount.store ((float) slot);
    lowkei::SoundChangeGate::Scope change (engine.soundGate);   // A/B: fade, swap, fade
    applyValues (recall);   // outside the lock: the host hears about each change
}

void GhostProcessor::copyActiveToOtherSlot()
{
    const juce::ScopedLock sl (sessionLock);
    const int current = activeSlot.load();
    abSlots[(size_t) current] = captureValues();
    abSlots[(size_t) (1 - current)] = abSlots[(size_t) current];
    abUsed = { true, true };
}

void GhostProcessor::morph (float amount)
{
    amount = juce::jlimit (0.0f, 1.0f, amount);
    std::array<std::vector<float>, 2> ab;
    {
        const juce::ScopedLock sl (sessionLock);   // re-entrant: copyActiveToOtherSlot locks too
        const int current = activeSlot.load();
        // Before the first morph, the live sound is the active slot's content.
        if (! abUsed[1 - (size_t) current]) copyActiveToOtherSlot();
        if (std::abs (morphAmount.load() - (float) current) < 1.0e-6f)
            abSlots[(size_t) current] = captureValues(); // keep edits made since the last switch
        morphAmount.store (amount);
        ab = abSlots;
    }
    const auto& params = getParameters();
    std::vector<float> out (ab[0].size());
    for (size_t i = 0; i < out.size() && i < (size_t) params.size() && i < ab[1].size(); ++i)
    {
        const float a = ab[0][i], b = ab[1][i];
        const bool stepped = params[(int) i]->isDiscrete() || params[(int) i]->isBoolean();
        out[i] = stepped ? (amount < 0.5f ? a : b) : a + (b - a) * amount;
    }
    applyValues (out);
}

void GhostProcessor::writeCompare (juce::ValueTree& root) const
{
    juce::ValueTree compare ("COMPARE");
    const int active = activeSlot.load();
    compare.setProperty ("active", active, nullptr);
    // The active slot is the live sound (saved as the parameters); store the other one if used.
    const int other = 1 - active;
    const juce::ScopedLock sl (sessionLock);
    if (abUsed[(size_t) other])
    {
        juce::ValueTree slot ("SLOT");
        slot.setProperty ("index", other, nullptr);
        for (int i = 0; i < NUM_PARAMS && i < (int) abSlots[(size_t) other].size(); ++i)
            slot.setProperty (spec (i).id, abSlots[(size_t) other][(size_t) i], nullptr);
        compare.appendChild (slot, nullptr);
    }
    root.appendChild (compare, nullptr);
}

void GhostProcessor::readCompare (const juce::ValueTree& root)
{
    const auto live = captureValues();
    const auto compare = root.getChildWithName ("COMPARE");
    const auto slot = compare.getChildWithName ("SLOT");
    const bool hasOther = slot.isValid();
    const int active = hasOther ? juce::jlimit (0, 1, (int) compare.getProperty ("active", 0)) : 0;
    auto values = live;
    if (hasOther)
        for (int i = 0; i < NUM_PARAMS && i < (int) values.size(); ++i)
            if (slot.hasProperty (spec (i).id)) // parameters missing from an older save keep the live value
                values[(size_t) i] = juce::jlimit (0.0f, 1.0f, (float) slot.getProperty (spec (i).id));

    const juce::ScopedLock sl (sessionLock);
    abSlots[(size_t) active] = live;
    abSlots[(size_t) (1 - active)] = values;
    abUsed = { true, hasOther };
    activeSlot.store (active);
    morphAmount.store ((float) active);
}

void GhostProcessor::setTapTempo()
{
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    if (! tapTimes.isEmpty() && now - tapTimes.getLast() > 2.0)
        tapTimes.clear();
    tapTimes.add (now);
    while (tapTimes.size() > 5) tapTimes.remove (0);
    if (tapTimes.size() >= 2)
    {
        const double avg = (tapTimes.getLast() - tapTimes.getFirst()) / (tapTimes.size() - 1);
        if (avg > 0.0) setParamValue (GL_BPM, (float) juce::jlimit (40.0, 240.0, 60.0 / avg));
    }
}
} // namespace ghost

// Plugin entry point.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ghost::GhostProcessor();
}
