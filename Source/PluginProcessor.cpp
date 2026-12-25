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
    state.addParameterListener (spec (GL_SCENE).id, this);   // 1.6: the host recalls Scenes
    for (auto* prm : getParameters()) prm->addListener (&gestureWatcher);   // 1.6: undo
}

GhostProcessor::~GhostProcessor()
{
    stopTimer();
    if (conjureThread.joinable()) conjureThread.join();   // a Conjure in flight finishes (under a second)
    for (int s = 0; s < kNumSlots; ++s)
        state.removeParameterListener (spec (slotTypePid (s)).id, this);
    state.removeParameterListener (spec (EC_QUALITY).id, this);
    state.removeParameterListener (spec (GL_SCENE).id, this);
    for (auto* prm : getParameters()) prm->removeListener (&gestureWatcher);
}

void GhostProcessor::parameterChanged (const juce::String& id, float value)
{
    if (id == spec (GL_SCENE).id)
    {
        // From the host (automation, a program change) or the GUI: recall it on the message
        // thread. Ghost setting it after a recall is not a request.
        if (! settingSceneParam.load() && value >= 0.5f) hostSceneRequest.store ((int) std::lround (value));
        return;
    }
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
    // Notes 36-40 (C1 to E1 in most DAWs, any channel) hold the five pads; every other note
    // tunes Hollow and Medium and sets the Note and Velocity sources. 1.8: they reach the
    // engine with their place in the block and take effect at that exact sample.
    using K = Engine::MidiKind;
    constexpr int kFirstPadNote = 36;
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        const int at = meta.samplePosition;
        if (m.isController())
        {
            midiLearn.handleCc (m.getControllerNumber(), m.getControllerValue());
            if (m.getControllerNumber() == 1)   // 1.7: the Mod Wheel source
            {
                if (playPads) engine.queueMidi (at, K::ModWheel, 1, (float) m.getControllerValue() / 127.0f);
                else engine.midiModWheel01.store ((float) m.getControllerValue() / 127.0f, std::memory_order_relaxed);
            }
        }
        else if (m.isPitchWheel())              // 1.7: the Pitch Bend source (0.5 is centre)
        {
            if (playPads) engine.queueMidi (at, K::Bend, 0, (float) m.getPitchWheelValue() / 16383.0f);
            else engine.midiBend01.store ((float) m.getPitchWheelValue() / 16383.0f, std::memory_order_relaxed);
        }
        else if (playPads && (m.isNoteOn() || m.isNoteOff()))
        {
            const int pad = m.getNoteNumber() - kFirstPadNote;
            if (juce::isPositiveAndBelow (pad, (int) Engine::kNumMidiPads))
                engine.queueMidi (at, K::Pad, pad, m.isNoteOn() ? 1.0f : 0.0f);
            else
                engine.queueMidi (at, K::Note, m.getNoteNumber(), m.isNoteOn() ? juce::jmax (1.0e-3f, m.getFloatVelocity()) : 0.0f);
        }
        else if (m.isAllNotesOff() || m.isAllSoundOff())
        {
            if (playPads) engine.queueMidi (at, K::AllOff, 0, 0.0f);
            else for (auto& p : engine.midiPads) p.store (false, std::memory_order_relaxed);
        }
    }
}

void GhostProcessor::timerCallback()
{
    ++suppressUndo;                 // a learned CC moves a control like automation, not an edit
    midiLearn.applyPending();
    --suppressUndo;
    applyPendingConjure();
    commitScene();                  // 1.6
    syncMorphCorners();             // 1.7: Scene Morph
    commitMorph();
    if (const int hs = hostSceneRequest.exchange (0); hs > 0) recallScene (hs - 1);   // the Scene parameter
    commitTransaction();            // 1.6: this tick's gestures are one undo step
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
    if (req.style == CS_Favourites)   // 1.7: the starred presets' sounds
    {
        juce::StringArray names;
        {
            const juce::ScopedLock sl (sessionLock);
            names = favouriteNames;
        }
        for (const auto& name : names)
            if (auto v = presetPlain (name); ! v.empty()) req.favourites.push_back (std::move (v));
    }
    return req;
}

void GhostProcessor::setFavourites (const juce::StringArray& names)
{
    const juce::ScopedLock sl (sessionLock);
    favouriteNames = names;
}

std::vector<float> GhostProcessor::presetPlain (const juce::String& name) const
{
    // A factory preset: every default, then its values; else a user preset file of that name.
    std::vector<float> v ((size_t) NUM_PARAMS);
    for (int i = 0; i < NUM_PARAMS; ++i) v[(size_t) i] = spec (i).def;
    v[GL_BPM] = paramValue (GL_BPM);
    for (const auto& preset : factoryPresets())
        if (preset.name == name)
        {
            for (auto& [pid, value] : preset.values) v[(size_t) pid] = value;
            return v;
        }
    const auto file = userPresetFolder().getChildFile (juce::File::createLegalFileName (name) + ".ghostpreset");
    if (auto xml = juce::XmlDocument::parse (file); xml != nullptr)
    {
        const auto tree = juce::ValueTree::fromXml (*xml);
        for (int i = 0; i < NUM_PARAMS; ++i)
        {
            const auto child = tree.getChildWithProperty ("id", spec (i).id);
            if (child.isValid() && i != GL_BPM) v[(size_t) i] = (float) child.getProperty ("value", v[(size_t) i]);
        }
        return v;
    }
    return {};
}

void GhostProcessor::applyConjured (const ConjureResult& r, int kind)
{
    if (! r.ok) return;
    const juce::String previousName = getPresetName();
    pushUndo (captureValues(), previousName, kind == 0 ? juce::String ("Conjure") : kind == 1 ? juce::String ("Mutate")
                                            : "Dice: " + juce::String (moduleInfo (juce::jlimit (0, MT_Count - 1, (int) std::lround (paramValue (slotTypePid (juce::jmax (0, pendingDiceSlot)))))).name));
    // A whole new sound, like a preset: through the gate. A mutation or a dice keeps the
    // corners (it is the same sound, moved a little); a new sound clears them.
    ++suppressUndo;
    {
        lowkei::SoundChangeGate::Scope change (engine.soundGate);
        for (int i = 0; i < NUM_PARAMS; ++i)
        {
            if (! isSoundParameter (i)) continue;
            if (std::abs (paramValue (i) - r.plain[(size_t) i]) > 1.0e-6f) setParamValue (i, r.plain[(size_t) i]);
        }
    }
    --suppressUndo;
    conjureLevel.store (r.levelDb);
    if (kind == 1)
        setPresetName (previousName.endsWith (" (Mutated)") ? previousName : previousName + " (Mutated)");
    else if (kind == 0)
    {
        for (int c = 0; c < 4; ++c) clearCorner (c);
        setPresetName ("Conjured " + juce::String (++conjureCount));
    }
    updateHostDisplay (ChangeDetails().withParameterInfoChanged (true));
}

void GhostProcessor::startConjure (ConjureRequest req, int kind)
{
    if (conjuring.exchange (true)) return;
    if (conjureThread.joinable()) conjureThread.join();
    conjureThread = std::thread ([this, req = std::move (req), kind]
    {
        auto result = std::make_unique<ConjureResult> (ghost::conjure (req));
        const juce::ScopedLock sl (sessionLock);
        conjureReady = std::move (result);
        pendingKind = kind;
    });
}

void GhostProcessor::conjure (bool newChain)
{
    if (conjuring.load()) return;
    startConjure (makeConjureRequest (newChain, static_cast<uint32_t> (juce::Random::getSystemRandom().nextInt()) | 1u), 0);
}

void GhostProcessor::mutate()
{
    if (conjuring.load()) return;
    startConjure (makeConjureRequest (false, static_cast<uint32_t> (juce::Random::getSystemRandom().nextInt()) | 1u, true), 1);
}

void GhostProcessor::dice (int slot)
{
    if (conjuring.load() || ! juce::isPositiveAndBelow (slot, kNumSlots) || paramValue (slotTypePid (slot)) < 0.5f) return;
    auto req = makeConjureRequest (false, static_cast<uint32_t> (juce::Random::getSystemRandom().nextInt()) | 1u);
    req.diceSlot = slot;
    pendingDiceSlot = slot;
    startConjure (std::move (req), 2);
}

void GhostProcessor::applyPendingConjure()
{
    std::unique_ptr<ConjureResult> ready;
    int kind = 0;
    {
        const juce::ScopedLock sl (sessionLock);
        ready = std::move (conjureReady);
        kind = pendingKind;
    }
    if (ready == nullptr) return;
    applyConjured (*ready, kind);
    conjuring.store (false);
}

ConjureResult GhostProcessor::conjureNow (bool newChain, uint32_t seed)
{
    const auto r = ghost::conjure (makeConjureRequest (newChain, seed));
    applyConjured (r, 0);
    return r;
}

ConjureResult GhostProcessor::mutateNow (uint32_t seed)
{
    const auto r = ghost::conjure (makeConjureRequest (false, seed, true));
    applyConjured (r, 1);
    return r;
}

ConjureResult GhostProcessor::diceNow (int slot, uint32_t seed)
{
    auto req = makeConjureRequest (false, seed);
    req.diceSlot = slot;
    const auto r = ghost::conjure (req);
    applyConjured (r, 2);
    return r;
}

// --- Undo / Redo (1.6) -------------------------------------------------------------------
void GhostProcessor::onGesture (bool starting)
{
    if (suppressUndo.load() > 0) return;
    const juce::ScopedLock sl (sessionLock);
    if (starting)
    {
        if (openGestures++ == 0 && ! txOpen)
        {
            txBefore = { captureValues(), presetName };
            txOpen = true;
            redoStack.clear();   // a new edit: what Undo took back is gone
        }
    }
    else openGestures = std::max (0, openGestures - 1);
}

void GhostProcessor::commitTransaction()
{
    const juce::ScopedLock sl (sessionLock);
    if (! txOpen) return;
    txOpen = false;
    openGestures = 0;
    const auto now = captureValues();
    bool changed = false;
    for (int i = 0; i < NUM_PARAMS && ! changed; ++i)
        changed = isSoundParameter (i) && std::abs (now[(size_t) i] - txBefore.values[(size_t) i]) > 1.0e-6f;
    if (! changed) return;
    txBefore.label = describeEdit (txBefore.values, now);   // 1.7: for the history list
    undoStack.push_back (std::move (txBefore));
    if (undoStack.size() > 64) undoStack.erase (undoStack.begin());
    redoStack.clear();
}

juce::String GhostProcessor::describeEdit (const std::vector<float>& before, const std::vector<float>& after) const
{
    // What one gesture-moment changed, in a few words: one control by name (with its module),
    // or what kind of thing several changed.
    std::vector<int> changed;
    for (int i = 0; i < NUM_PARAMS && i < (int) before.size() && i < (int) after.size(); ++i)
        if (isSoundParameter (i) && std::abs (before[(size_t) i] - after[(size_t) i]) > 1.0e-6f) changed.push_back (i);
    if (changed.empty()) return "Edit";
    const auto named = [] (int pid)
    {
        const auto& s = spec (pid);
        return s.module > MT_None ? juce::String (moduleInfo (s.module).name) + " " + s.name : juce::String (s.name);
    };
    if (changed.size() == 1) return named (changed.front());
    const auto all = [&changed] (auto&& pred) { return std::all_of (changed.begin(), changed.end(), pred); };
    if (all ([] (int p) { return juce::String (spec (p).id).startsWith ("rt_") || juce::String (spec (p).id).startsWith ("r2_"); }))
        return "Ritual pattern";
    if (all ([] (int p) { return p >= EP_B1 && p < EP_B1 + kPaintBands; })) return "Spectral Paint";
    for (int s = 0; s < kNumSlots; ++s)
        if (std::find (changed.begin(), changed.end(), slotTypePid (s)) != changed.end()) return "Slot " + juce::String (s + 1) + " module";
    return juce::String ((int) changed.size()) + " controls";
}

void GhostProcessor::pushUndo (const std::vector<float>& before, const juce::String& name, const juce::String& label)
{
    commitTransaction();
    const juce::ScopedLock sl (sessionLock);
    undoStack.push_back ({ before, name, label });
    if (undoStack.size() > 64) undoStack.erase (undoStack.begin());
    redoStack.clear();
}

void GhostProcessor::applySnapshot (const UndoEntry& e)
{
    // Through the sound-change gate when a module or a switch changes (as a preset would);
    // knobs alone are set directly (their own smoothing keeps them click-free).
    bool stepped = false;
    const auto& params = getParameters();
    for (int i = 0; i < params.size() && i < (int) e.values.size() && ! stepped; ++i)
        stepped = isSoundParameter (i) && spec (i).kind != Kind::Float && std::abs (params[i]->getValue() - e.values[(size_t) i]) > 1.0e-6f;
    ++suppressUndo;
    if (stepped)
    {
        lowkei::SoundChangeGate::Scope change (engine.soundGate);
        applyValues (e.values);
    }
    else applyValues (e.values);
    --suppressUndo;
    setPresetName (e.name);
    updateHostDisplay (ChangeDetails().withParameterInfoChanged (true));
}

bool GhostProcessor::undo()
{
    commitTransaction();
    UndoEntry previous;
    {
        const juce::ScopedLock sl (sessionLock);
        if (undoStack.empty()) return false;
        previous = std::move (undoStack.back());
        undoStack.pop_back();
        redoStack.push_back ({ captureValues(), presetName, previous.label });
    }
    applySnapshot (previous);
    return true;
}

bool GhostProcessor::redo()
{
    commitTransaction();
    UndoEntry next;
    {
        const juce::ScopedLock sl (sessionLock);
        if (redoStack.empty()) return false;
        next = std::move (redoStack.back());
        redoStack.pop_back();
        undoStack.push_back ({ captureValues(), presetName, next.label });
    }
    applySnapshot (next);
    return true;
}

// ---- 1.7: Euclidean Ritual, lane copy and paste -------------------------------------------------
std::vector<bool> euclideanPattern (int hits, int steps, int rotate)
{
    // Bjorklund's algorithm: hits spread as evenly as they can be over the steps, in the
    // usual written form (3 in 8 is x..x..x., 5 in 8 is x.xx.xx.); rotate moves it later.
    steps = juce::jlimit (1, kRitualSteps, steps);
    hits = juce::jlimit (0, steps, hits);
    std::vector<std::vector<bool>> a ((size_t) hits, std::vector<bool> { true }), b ((size_t) (steps - hits), std::vector<bool> { false });
    while (b.size() > 1 && ! a.empty())
    {
        const size_t m = std::min (a.size(), b.size());
        std::vector<std::vector<bool>> joined, rest;
        for (size_t i = 0; i < m; ++i) { auto x = a[i]; x.insert (x.end(), b[i].begin(), b[i].end()); joined.push_back (std::move (x)); }
        if (a.size() > m) rest.assign (a.begin() + (long) m, a.end());
        else rest.assign (b.begin() + (long) m, b.end());
        a = std::move (joined);
        b = std::move (rest);
    }
    std::vector<bool> flat;
    for (auto* part : { &a, &b }) for (auto& x : *part) flat.insert (flat.end(), x.begin(), x.end());
    std::vector<bool> p ((size_t) steps, false);
    for (int i = 0; i < steps; ++i) p[(size_t) (((i + rotate) % steps + steps) % steps)] = flat[(size_t) i];
    return p;
}

void GhostProcessor::applyEuclid (int lane, int view, int hits, int rotate, bool newStep)
{
    lane = juce::jlimit (0, kRitualLanes - 1, lane);
    const int steps = juce::jlimit (1, kRitualSteps, (int) std::lround (paramValue (ritualLaneStepsPid (lane))));
    const auto pattern = euclideanPattern (hits, steps, rotate);
    // One undo step for a whole Euclid session (the first change opens it).
    if (newStep) pushUndo (captureValues(), getPresetName(), "Euclid (lane " + juce::String (lane + 1) + ")");
    ++suppressUndo;
    for (int st = 0; st < steps; ++st)
    {
        const bool hit = pattern[(size_t) st];
        if (view == 2)      setParamValue (ritualLaneRatchetPid (lane, st), hit ? 2.0f : 1.0f);
        else if (view == 1) setParamValue (ritualLaneChancePid (lane, st), hit ? 1.0f : 0.0f);
        else                setParamValue (ritualLaneStepPid (lane, st), hit ? 1.0f : 0.0f);
    }
    --suppressUndo;
}

namespace
{
    /** Every parameter of one Ritual lane, in a fixed order (for copy and paste). */
    std::vector<int> lanePids (int lane)
    {
        std::vector<int> pids;
        for (int st = 0; st < kRitualSteps; ++st)
        {
            pids.push_back (ritualLaneStepPid (lane, st));
            pids.push_back (ritualLaneChancePid (lane, st));
            pids.push_back (ritualLaneRatchetPid (lane, st));
        }
        for (int pid : { ritualLaneRatePid (lane), ritualLaneStepsPid (lane), ritualLaneGlidePid (lane), ritualLaneSwingPid (lane),
                         ritualLaneSlidesPid (lane), ritualLaneSlideTimePid (lane) }) pids.push_back (pid);   // 1.9: the slides too
        return pids;
    }
}

void GhostProcessor::copyLane (int lane)
{
    std::vector<float> v;
    for (int pid : lanePids (juce::jlimit (0, kRitualLanes - 1, lane))) v.push_back (paramValue (pid));
    const juce::ScopedLock sl (sessionLock);
    laneClipboard = std::move (v);
}

bool GhostProcessor::canPasteLane() const
{
    const juce::ScopedLock sl (sessionLock);
    return ! laneClipboard.empty();
}

void GhostProcessor::pasteLane (int lane)
{
    std::vector<float> v;
    {
        const juce::ScopedLock sl (sessionLock);
        v = laneClipboard;
    }
    const auto pids = lanePids (juce::jlimit (0, kRitualLanes - 1, lane));
    if (v.size() != pids.size()) return;
    pushUndo (captureValues(), getPresetName(), "Paste into lane " + juce::String (juce::jlimit (0, kRitualLanes - 1, lane) + 1));
    ++suppressUndo;
    for (size_t i = 0; i < pids.size(); ++i) setParamValue (pids[i], v[i]);
    --suppressUndo;
}

juce::StringArray GhostProcessor::historyLabels (bool redoSide) const
{
    commitTransactionConst();
    const juce::ScopedLock sl (sessionLock);
    juce::StringArray out;
    const auto& stack = redoSide ? redoStack : undoStack;
    for (auto it = stack.rbegin(); it != stack.rend(); ++it) out.add (it->label.isNotEmpty() ? it->label : juce::String ("Edit"));
    return out;
}

int GhostProcessor::undoSteps (int count)
{
    int done = 0;
    while (done < count && undo()) ++done;
    return done;
}

int GhostProcessor::redoSteps (int count)
{
    int done = 0;
    while (done < count && redo()) ++done;
    return done;
}

bool GhostProcessor::canUndo() const
{
    const juce::ScopedLock sl (sessionLock);
    return ! undoStack.empty() || txOpen;
}

bool GhostProcessor::canRedo() const
{
    const juce::ScopedLock sl (sessionLock);
    return ! redoStack.empty();
}

// --- Scenes (1.6) ------------------------------------------------------------------------
bool GhostProcessor::sceneUsed (int k) const
{
    const juce::ScopedLock sl (sessionLock);
    return juce::isPositiveAndBelow (k, kNumScenes) && ! scenes[(size_t) k].empty();
}

juce::String GhostProcessor::sceneName (int k) const
{
    const juce::ScopedLock sl (sessionLock);
    return juce::isPositiveAndBelow (k, kNumScenes) ? sceneNames[(size_t) k] : juce::String();
}

void GhostProcessor::storeScene (int k)
{
    if (! juce::isPositiveAndBelow (k, kNumScenes)) return;
    const auto values = captureValues();
    const juce::ScopedLock sl (sessionLock);
    scenes[(size_t) k] = values;
    sceneNames[(size_t) k] = presetName;
    activeSceneIdx = k;
    ++scenesVersion;
}

void GhostProcessor::clearScene (int k)
{
    if (! juce::isPositiveAndBelow (k, kNumScenes)) return;
    {
        const juce::ScopedLock sl (sessionLock);
        scenes[(size_t) k].clear();
        sceneNames[(size_t) k] = {};
        if (activeSceneIdx.load() == k) activeSceneIdx = -1;
        ++scenesVersion;
    }
    syncMorphCorners();
}

// ---- 1.8: Scene copy and swap ----------------------------------------------------------
void GhostProcessor::copyScene (int from, int to)
{
    if (! juce::isPositiveAndBelow (from, kNumScenes) || ! juce::isPositiveAndBelow (to, kNumScenes) || from == to) return;
    {
        const juce::ScopedLock sl (sessionLock);
        if (scenes[(size_t) from].empty()) return;
        scenes[(size_t) to] = scenes[(size_t) from];
        sceneNames[(size_t) to] = sceneNames[(size_t) from];
        ++scenesVersion;
    }
    syncMorphCorners();
}

void GhostProcessor::swapScenes (int a, int b)
{
    if (! juce::isPositiveAndBelow (a, kNumScenes) || ! juce::isPositiveAndBelow (b, kNumScenes) || a == b) return;
    {
        const juce::ScopedLock sl (sessionLock);
        std::swap (scenes[(size_t) a], scenes[(size_t) b]);
        std::swap (sceneNames[(size_t) a], sceneNames[(size_t) b]);
        const int act = activeSceneIdx.load();   // the lit pad follows its Scene
        if (act == a) activeSceneIdx = b; else if (act == b) activeSceneIdx = a;
        ++scenesVersion;
    }
    syncMorphCorners();
}

// ---- 1.7: Scene Morph -------------------------------------------------------------------
void GhostProcessor::syncMorphCorners()
{
    // The engine's corners follow the corner choices and the Scenes they name.
    int corners[4];
    for (int c = 0; c < 4; ++c) corners[c] = juce::jlimit (1, kNumScenes, (int) std::lround (paramValue (smCornerPid (c)))) - 1;
    std::array<std::vector<float>, 4> norm;
    {
        const juce::ScopedLock sl (sessionLock);
        bool same = scenesVersion == stagedScenesVersion;
        for (int c = 0; c < 4; ++c) same = same && corners[c] == stagedCorners[(size_t) c];
        if (same) return;
        stagedScenesVersion = scenesVersion;
        for (int c = 0; c < 4; ++c) { stagedCorners[(size_t) c] = corners[c]; norm[(size_t) c] = scenes[(size_t) corners[c]]; }
    }
    const auto& params = getParameters();
    for (int c = 0; c < 4; ++c)
    {
        if (norm[(size_t) c].empty()) { engine.setMorphCorner (c, nullptr); continue; }
        std::vector<float> plain ((size_t) NUM_PARAMS);
        for (int i = 0; i < NUM_PARAMS; ++i)
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (params[i]))
                plain[(size_t) i] = i < (int) norm[(size_t) c].size() ? rp->convertFrom0to1 (norm[(size_t) c][(size_t) i]) : paramValue (i);
        engine.setMorphCorner (c, &plain);
    }
}

void GhostProcessor::commitMorph()
{
    // Morph was switched off: the engine holds the morphed sound until the host parameters
    // have it (then nothing changes when it lets go). One undo step.
    if (! engine.morphReleasing()) return;
    pushUndo (captureValues(), getPresetName(), "Scene Morph");
    std::vector<float> norm ((size_t) NUM_PARAMS);
    const auto& params = getParameters();
    for (int i = 0; i < NUM_PARAMS; ++i)
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (params[i]))
            norm[(size_t) i] = isSoundParameter (i) ? rp->convertTo0to1 (engine.morphValue (i)) : params[i]->getValue();
    ++suppressUndo;
    applyValues (norm);
    --suppressUndo;
    engine.releaseMorph();
    activeSceneIdx = -1;
    updateHostDisplay (ChangeDetails().withParameterInfoChanged (true));
}

bool GhostProcessor::recallScene (int k)
{
    std::vector<float> norm;
    {
        const juce::ScopedLock sl (sessionLock);
        if (! juce::isPositiveAndBelow (k, kNumScenes) || scenes[(size_t) k].empty()) return false;
        norm = scenes[(size_t) k];
    }
    pushUndo (captureValues(), getPresetName(), "Scene " + juce::String (k + 1));
    // Plain values for the engine, which takes them itself on the beat or bar.
    std::vector<float> plain ((size_t) NUM_PARAMS);
    const auto& params = getParameters();
    for (int i = 0; i < NUM_PARAMS; ++i)
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (params[i]))
            plain[(size_t) i] = isSoundParameter (i) && i < (int) norm.size() ? rp->convertFrom0to1 (norm[(size_t) i]) : paramValue (i);
    static const double kMorphBeats[] = { 0.0, 1.0, 2.0, 4.0, 8.0 };
    pendingSceneIdx = k;
    sceneRequest = engine.requestScene (plain, juce::jlimit (0, 2, ui.sceneQuant.load()), kMorphBeats[juce::jlimit (0, 4, ui.sceneMorph.load())]);
    // 1.7: a recalled Scene ends Scene Morph (the Scene takes over from the morphed sound).
    if (paramValue (SM_ON) >= 0.5f) setParamValue (SM_ON, 0.0f);
    return true;
}

void GhostProcessor::commitScene()
{
    const int taken = engine.sceneTaken();
    if (taken == 0 || taken == sceneCommitted.load() || taken != sceneRequest.load()) return;
    const int k = pendingSceneIdx.load();
    std::vector<float> norm;
    juce::String name;
    {
        const juce::ScopedLock sl (sessionLock);
        if (! juce::isPositiveAndBelow (k, kNumScenes) || scenes[(size_t) k].empty()) return;
        norm = scenes[(size_t) k];
        name = sceneNames[(size_t) k];
    }
    // The engine already plays the Scene; the host's parameters now catch up, then the
    // engine lets go of its overlay (which then changes nothing).
    ++suppressUndo;
    applyValues (norm);
    settingSceneParam = true;
    setParamValue (GL_SCENE, (float) (k + 1));
    settingSceneParam = false;
    --suppressUndo;
    engine.releaseScene (taken);
    sceneCommitted = taken;
    activeSceneIdx = k;
    setPresetName (name);
    updateHostDisplay (ChangeDetails().withParameterInfoChanged (true));
}

void GhostProcessor::writeScenes (juce::ValueTree& root) const
{
    juce::ValueTree t ("SCENES");
    t.setProperty ("active", activeSceneIdx.load(), nullptr);
    const juce::ScopedLock sl (sessionLock);
    for (int k = 0; k < kNumScenes; ++k)
    {
        if (scenes[(size_t) k].empty()) continue;
        juce::ValueTree sc ("SCENE");
        sc.setProperty ("index", k, nullptr);
        sc.setProperty ("name", sceneNames[(size_t) k], nullptr);
        for (int i = 0; i < NUM_PARAMS && i < (int) scenes[(size_t) k].size(); ++i)
            if (isSoundParameter (i)) sc.setProperty (spec (i).id, scenes[(size_t) k][(size_t) i], nullptr);
        t.appendChild (sc, nullptr);
    }
    root.appendChild (t, nullptr);
}

void GhostProcessor::readScenes (const juce::ValueTree& root)
{
    const auto t = root.getChildWithName ("SCENES");
    const auto live = captureValues();
    const juce::ScopedLock sl (sessionLock);
    for (auto& sc : scenes) sc.clear();
    for (auto& n : sceneNames) n = {};
    activeSceneIdx = -1;
    ++scenesVersion;
    if (! t.isValid()) return;
    const auto& params = getParameters();
    for (const auto& sc : t)
    {
        const int k = sc.getProperty ("index", -1);
        if (! juce::isPositiveAndBelow (k, kNumScenes)) continue;
        // A parameter a Scene does not have (a newer version's) takes its default.
        std::vector<float> v = live;
        for (int i = 0; i < NUM_PARAMS; ++i)
            if (isSoundParameter (i)) v[(size_t) i] = (float) sc.getProperty (spec (i).id, params[i]->getDefaultValue());
        scenes[(size_t) k] = std::move (v);
        sceneNames[(size_t) k] = sc.getProperty ("name").toString();
    }
    activeSceneIdx = juce::jlimit (-1, kNumScenes - 1, (int) t.getProperty ("active", -1));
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
    pushUndo (captureValues(), getPresetName(), "Preset: " + list[(size_t) index].name);   // 1.6: a preset is one undo step
    ++suppressUndo;
    {
        lowkei::SoundChangeGate::Scope change (engine.soundGate);
        applyPreset (state, list[(size_t) index]);
    }
    --suppressUndo;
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
    for (auto* tag : { "OUIJA", "UI", "MIDIMAP", "COMPARE", "SCENES" })   // 1.6: Scenes stay with the session
        tree.removeChild (tree.getChildWithName (tag), nullptr);
    // 1.8: save each value as the one a reload lands on. APVTS reloads a plain value
    // through the 0..1 range; on a skewed range a float can come back a hair different
    // (786.74292 -> 786.74323 Hz), so a save, load and save again was not byte-identical
    // (clap-validator's binary state check). Iterate to the round trip's fixed point.
    for (auto child : tree)
        if (child.hasType ("PARAM"))
            if (auto* prm = dynamic_cast<juce::RangedAudioParameter*> (state.getParameter (child.getProperty ("id").toString())))
            {
                float v = (float) child.getProperty ("value");
                for (int k = 0; k < 4; ++k)
                {
                    const float next = prm->convertFrom0to1 (prm->convertTo0to1 (v));
                    if (next == v) break;
                    v = next;
                }
                child.setProperty ("value", v, nullptr);
            }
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
    uiTree.setProperty ("sceneQuant", ui.sceneQuant.load(), nullptr);   // 1.6
    uiTree.setProperty ("sceneMorph", ui.sceneMorph.load(), nullptr);
    uiTree.setProperty ("scenesView", ui.scenesView.load(), nullptr);   // 1.7
    midiLearn.writeState (tree);
    writeCompare (tree);
    writeScenes (tree);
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
    readScenes (tree);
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
        ui.sceneQuant = juce::jlimit (0, 2, (int) uiTree.getProperty ("sceneQuant", 2));
        ui.sceneMorph = juce::jlimit (0, 4, (int) uiTree.getProperty ("sceneMorph", 0));
        ui.scenesView = juce::jlimit (0, 1, (int) uiTree.getProperty ("scenesView", 0));
        ui.rightTab = juce::jlimit (0, 4, (int) uiTree.getProperty ("tab", 0));   // 1.6: 4 is Scenes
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
    pushUndo (captureValues(), getPresetName(), "Preset: " + file.getFileNameWithoutExtension());   // 1.6
    ++suppressUndo;
    applySoundTree (juce::ValueTree::fromXml (*xml), true);
    --suppressUndo;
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

// ---- 1.9: module presets ------------------------------------------------------
juce::File GhostProcessor::modulePresetFolder (int type) const
{
    return userPresetFolder().getChildFile ("Modules").getChildFile (moduleNames()[juce::jlimit (0, (int) MT_Count - 1, type)]);
}

bool GhostProcessor::saveModulePreset (int type, const juce::String& name)
{
    const auto clean = juce::File::createLegalFileName (name.trim());
    if (clean.isEmpty() || type <= MT_None || type >= MT_Count) return false;
    auto folder = modulePresetFolder (type);
    if (! folder.createDirectory()) return false;
    juce::XmlElement xml ("GHOSTMODULE");
    xml.setAttribute ("module", juce::String (moduleNames()[type]));
    xml.setAttribute ("version", JucePlugin_VersionString);
    for (int pid : paramsForModule (type))
    {
        auto* e = xml.createNewChildElement ("PARAM");
        e->setAttribute ("id", juce::String (spec (pid).id));
        e->setAttribute ("value", (double) paramValue (pid));
    }
    return xml.writeTo (folder.getChildFile (clean + ".ghostmodule"));
}

juce::Array<juce::File> GhostProcessor::modulePresets (int type) const
{
    auto files = modulePresetFolder (type).findChildFiles (juce::File::findFiles, false, "*.ghostmodule");
    files.sort();
    return files;
}

bool GhostProcessor::loadModulePreset (int type, const juce::File& file)
{
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName ("GHOSTMODULE") || xml->getStringAttribute ("module") != juce::String (moduleNames()[type])) return false;
    // Only this module's controls, and only those the file names (a preset from an older
    // Ghost leaves the newer controls as they are).
    std::vector<std::pair<int, float>> values;
    for (int pid : paramsForModule (type))
        for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
            if (e->getStringAttribute ("id") == juce::String (spec (pid).id))
                values.push_back ({ pid, (float) e->getDoubleAttribute ("value") });
    loadModuleValues (type, file.getFileNameWithoutExtension(), values);
    return true;
}

std::vector<GhostProcessor::ModulePreset> GhostProcessor::factoryModulePresets (int type, int count)
{
    std::vector<ModulePreset> out;
    const auto ids = paramsForModule (type);
    for (const auto& preset : factoryPresets())
    {
        if ((int) out.size() >= count) break;
        bool uses = false;
        for (auto& [pid, v] : preset.values)
            for (int s = 0; s < kNumSlots; ++s) uses |= pid == slotTypePid (s) && (int) std::lround (v) == type;
        if (! uses) continue;
        ModulePreset m { preset.name, {} };
        bool changed = false;
        for (int pid : ids)
        {
            float v = spec (pid).def;
            for (auto& [q, value] : preset.values) if (q == pid) v = value;
            changed |= v != spec (pid).def;
            m.values.push_back ({ pid, v });
        }
        // A preset that keeps the module at its defaults, or repeats one already listed, adds nothing.
        bool repeat = false;
        for (auto& o : out) repeat |= o.values == m.values;
        if (changed && ! repeat) out.push_back (std::move (m));
    }
    return out;
}

void GhostProcessor::loadModuleValues (int type, const juce::String& label, const std::vector<std::pair<int, float>>& values)
{
    pushUndo (captureValues(), getPresetName(), juce::String (moduleNames()[type]) + ": " + label);
    bool stepped = false;
    for (auto& [pid, v] : values) stepped |= spec (pid).kind != Kind::Float && std::lround (v) != std::lround (paramValue (pid));
    const auto apply = [&]
    {
        for (auto& [pid, v] : values)
            if (auto* prm = state.getParameter (spec (pid).id))
            { prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 (v)); prm->endChangeGesture(); }
    };
    ++suppressUndo;
    if (stepped) { lowkei::SoundChangeGate::Scope change (engine.soundGate); apply(); }   // a mode or a switch: through the gate, like a preset
    else apply();
    --suppressUndo;
}

void GhostProcessor::resetModule (int type)
{
    if (type <= MT_None || type >= MT_Count) return;
    pushUndo (captureValues(), getPresetName(), juce::String (moduleNames()[type]) + ": defaults");
    ++suppressUndo;
    {
        lowkei::SoundChangeGate::Scope change (engine.soundGate);
        for (int pid : paramsForModule (type))
            if (auto* prm = state.getParameter (spec (pid).id))
            { prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->getDefaultValue()); prm->endChangeGesture(); }
    }
    --suppressUndo;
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
    return (index < FX_BANISH || index > FX_REWIND) && index != GL_SCENE && (index < SM_ON || index > SM_D);   // 1.6: the Scene number, 1.7: Scene Morph, are not a sound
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
