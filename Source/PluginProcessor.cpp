#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace ghost
{
GhostProcessor::GhostProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "GHOST", createLayout())
{
    engine.attach (state);
    for (int s = 0; s < kNumSlots; ++s)
        state.addParameterListener (spec (slotTypePid (s)).id, this);
    state.addParameterListener (spec (EC_QUALITY).id, this);
}

GhostProcessor::~GhostProcessor()
{
    for (int s = 0; s < kNumSlots; ++s)
        state.removeParameterListener (spec (slotTypePid (s)).id, this);
    state.removeParameterListener (spec (EC_QUALITY).id, this);
}

void GhostProcessor::parameterChanged (const juce::String&, float)
{
    const int latency = engine.latencyForCurrentParams();
    if (latency != getLatencySamples())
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
    wasBypassed = false;
    setLatencySamples (engine.latency());
}

void GhostProcessor::reset()
{
    engine.reset();
}

bool GhostProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    const auto in = layouts.getMainInputChannelSet();
    return in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono() || in.isDisabled();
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
    const int ins = getTotalNumInputChannels();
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

void GhostProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2 || n == 0)
        return;
    prepareInput (buffer);
    delayDry (buffer, engine.latencyForCurrentParams());

    engine.process (buffer.getWritePointer (0), buffer.getWritePointer (1), n, readTransport());

    if (wasBypassed) // coming back from bypass: fade from the delayed dry into Ghost
    {
        crossfade (buffer, false);
        wasBypassed = false;
    }
    if (engine.latency() != getLatencySamples())
        setLatencySamples (engine.latency());
}

void GhostProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2 || n == 0)
        return;
    prepareInput (buffer);
    const int latency = engine.latencyForCurrentParams();
    delayDry (buffer, latency);

    if (! wasBypassed)
    {
        // Entering bypass: run Ghost once more and fade it out into the delayed dry.
        engine.process (buffer.getWritePointer (0), buffer.getWritePointer (1), n, readTransport());
        crossfade (buffer, true);
        wasBypassed = true;
    }
    else
    {
        for (int c = 0; c < 2; ++c)
            buffer.copyFrom (c, 0, delayedDry, c, 0, n);
    }
    // Report the same latency as when active, so the host never re-aligns.
    if (latency != getLatencySamples())
        setLatencySamples (latency);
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
    applyPreset (state, list[(size_t) index]);
    for (int c = 0; c < 4; ++c) clearCorner (c);
    currentProgram = index;
    presetName = list[(size_t) index].name;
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

void GhostProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto tree = state.copyState();
    tree.removeChild (tree.getChildWithName ("OUIJA"), nullptr);
    tree.removeChild (tree.getChildWithName ("UI"), nullptr);
    tree.appendChild (cornersToTree(), nullptr);
    juce::ValueTree uiTree ("UI");
    uiTree.setProperty ("reducedMotion", ui.reducedMotion, nullptr);
    uiTree.setProperty ("gpu", ui.gpuRenderer, nullptr);
    if (ui.scaleChosen) uiTree.setProperty ("scale", ui.scale, nullptr);
    uiTree.setProperty ("slot", ui.selectedSlot, nullptr);
    uiTree.setProperty ("tab", ui.rightTab, nullptr);
    tree.appendChild (uiTree, nullptr);
    tree.setProperty ("presetName", presetName, nullptr);
    tree.setProperty ("version", JucePlugin_VersionString, nullptr);
    if (auto xml = tree.createXml())
        copyXmlToBinary (*xml, destData);
}

void GhostProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (state.state.getType()))
        return;
    auto tree = juce::ValueTree::fromXml (*xml);
    const auto corners = tree.getChildWithName ("OUIJA");
    const auto uiTree = tree.getChildWithName ("UI");
    presetName = tree.getProperty ("presetName", presetName);
    state.replaceState (tree);
    // Momentary FX are never restored as held.
    for (int pid : { FX_BANISH, FX_POSSESS, FX_GRAB, FX_SPIRIT, FX_REWIND })
        if (auto* p = state.getParameter (spec (pid).id)) p->setValueNotifyingHost (0.0f);
    cornersFromTree (corners);
    if (uiTree.isValid())
    {
        ui.reducedMotion = uiTree.getProperty ("reducedMotion", false);
        ui.gpuRenderer = uiTree.getProperty ("gpu", false);
        ui.scaleChosen = uiTree.hasProperty ("scale");
        ui.scale = juce::jlimit (0.6f, 2.0f, (float) uiTree.getProperty ("scale", 1.0f));
        ui.selectedSlot = juce::jlimit (0, kNumSlots - 1, (int) uiTree.getProperty ("slot", 0));
        ui.rightTab = juce::jlimit (0, 2, (int) uiTree.getProperty ("tab", 0));
    }
}

// ---- User presets ---------------------------------------------------------
bool GhostProcessor::saveUserPreset (const juce::String& name)
{
    const auto clean = juce::File::createLegalFileName (name.trim());
    if (clean.isEmpty()) return false;
    auto folder = userPresetFolder();
    if (! folder.createDirectory()) return false;
    juce::MemoryBlock block;
    presetName = name.trim();
    getStateInformation (block);
    auto xml = getXmlFromBinary (block.getData(), (int) block.getSize());
    return xml != nullptr && xml->writeTo (folder.getChildFile (clean + ".ghostpreset"));
}

bool GhostProcessor::loadUserPreset (const juce::File& file)
{
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr) return false;
    juce::MemoryBlock block;
    copyXmlToBinary (*xml, block);
    setStateInformation (block.getData(), (int) block.getSize());
    presetName = file.getFileNameWithoutExtension();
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
    const float ta = paramValue (slotTypePid (a)), tb = paramValue (slotTypePid (b));
    const float ba = paramValue (slotBypassPid (a)), bb = paramValue (slotBypassPid (b));
    setParamValue (slotTypePid (a), tb); setParamValue (slotTypePid (b), ta);
    setParamValue (slotBypassPid (a), bb); setParamValue (slotBypassPid (b), ba);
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
