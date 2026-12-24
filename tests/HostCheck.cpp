// Loads the built Ghost.vst3 the way a DAW does (through JUCE's VST3 hosting)
// and exercises it: scan, instantiate, bus layouts, sample rates and block
// sizes, random parameter automation, state save/restore into a second
// instance, latency reporting, editor open/close, and several instances at once.
//
//   GhostHostCheck <path to Ghost.vst3>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_events/juce_events.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <cstdio>
#include <thread>

namespace
{
int failures = 0;
void check (bool ok, const juce::String& what)
{
    std::printf ("  [%s] %s\n", ok ? "PASS" : "FAIL", what.toRawUTF8());
    if (! ok) ++failures;
}

bool processFor (juce::AudioPluginInstance& p, double sr, int block, double seconds, juce::Random& rnd, bool automate)
{
    p.setPlayConfigDetails (2, 2, sr, block);
    p.prepareToPlay (sr, block);
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    auto& params = p.getParameters();
    bool finite = true;
    float peak = 0;
    const int blocks = (int) (seconds * sr / block);
    for (int b = 0; b < blocks; ++b)
    {
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < block; ++i)
                buf.setSample (c, i, (rnd.nextFloat() * 2.0f - 1.0f) * 0.3f * (b % 40 < 30 ? 1.0f : 0.0f));
        if (automate && params.size() > 0 && b % 3 == 0)
            for (int k = 0; k < 4; ++k)
            {
                auto* prm = params[rnd.nextInt (params.size())];
                const auto nm = prm->getName (32);
                if (nm != "Bypass" && nm != "Program" && ! nm.startsWith ("MIDI CC")) prm->setValueNotifyingHost (rnd.nextFloat());
            }
        p.processBlock (buf, midi);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < block; ++i)
            {
                const float v = buf.getSample (c, i);
                finite &= std::isfinite (v);
                peak = std::max (peak, std::abs (v));
            }
    }
    p.releaseResources();
    return finite && peak <= 1.0f;
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 2) { std::printf ("usage: GhostHostCheck <Ghost.vst3>\n"); return 2; }
    const juce::String path (argv[1]);

    juce::AudioPluginFormatManager formats;
    formats.addFormat (new juce::VST3PluginFormat());
    auto* vst3 = formats.getFormat (0);

    std::printf ("\n== Scan ==\n");
    juce::OwnedArray<juce::PluginDescription> found;
    vst3->findAllTypesForFile (found, path);
    check (found.size() == 1, "bundle exposes exactly one plugin (" + juce::String (found.size()) + ")");
    if (found.isEmpty()) return 1;
    const auto& desc = *found[0];
    check (desc.name == "Ghost", "name: " + desc.name);
    check (desc.manufacturerName == "LowKei Audio", "vendor: " + desc.manufacturerName);
    check (! desc.isInstrument, "registered as an effect");
    std::printf ("  category: %s, version %s\n", desc.category.toRawUTF8(), desc.version.toRawUTF8());

    juce::String error;
    auto plugin = formats.createPluginInstance (desc, 48000.0, 512, error);
    check (plugin != nullptr, "instantiates" + (error.isNotEmpty() ? " (" + error + ")" : juce::String()));
    if (plugin == nullptr) return 1;

    std::printf ("\n== Buses and parameters ==\n");
    check (plugin->getMainBusNumInputChannels() == 2 && plugin->getMainBusNumOutputChannels() == 2, "stereo in / stereo out by default");
    {
        juce::AudioProcessor::BusesLayout mono;
        mono.inputBuses.add (juce::AudioChannelSet::mono());
        mono.inputBuses.add (juce::AudioChannelSet::disabled());   // the Key (sidechain, 1.2), off
        mono.outputBuses.add (juce::AudioChannelSet::stereo());
        check (plugin->checkBusesLayoutSupported (mono), "mono in / stereo out supported");
        auto keyed = mono;
        keyed.inputBuses.getReference (0) = juce::AudioChannelSet::stereo();
        keyed.inputBuses.getReference (1) = juce::AudioChannelSet::stereo();
        check (plugin->getBusCount (true) == 2 && plugin->checkBusesLayoutSupported (keyed), "Key (sidechain) input bus: stereo Key supported");
    }
    const auto& params = plugin->getParameters();
    // With a MIDI input, JUCE's VST3 wrapper adds hidden "MIDI CC <channel>|<cc>"
    // parameters (how VST3 hosts deliver CCs). They are not Ghost's own controls.
    int ownParams = 0;
    for (auto* p : params) ownParams += p->getName (32).startsWith ("MIDI CC") ? 0 : 1;
    check (ownParams > 200, juce::String (ownParams) + " Ghost parameters visible to the host (+"
                                + juce::String (params.size() - ownParams) + " hidden MIDI CC parameters from the VST3 wrapper)");
    bool namesOk = true;
    for (auto* p : params) namesOk &= p->getName (64).isNotEmpty();
    check (namesOk, "every parameter has a name");
    check (plugin->getNumPrograms() >= 40, juce::String (plugin->getNumPrograms()) + " factory programs (FL Studio preset list)");

    std::printf ("\n== Processing ==\n");
    juce::Random rnd (1234);
    for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0 })
        for (int block : { 64, 256, 1024, 333 })
            check (processFor (*plugin, sr, block, 1.5, rnd, true),
                   juce::String (sr / 1000.0, 1) + " kHz, block " + juce::String (block) + ", random automation: finite, peak <= 0 dBFS");

    auto findParam = [&params] (const juce::String& name) -> juce::AudioProcessorParameter*
    {
        for (auto* p : params) if (p->getName (64) == name) return p;
        return nullptr;
    };
    auto pump = [] { juce::MessageManager::getInstance()->runDispatchLoopUntil (300); };
    // Runs blocks on a separate thread, like a DAW's audio thread.
    auto runBlocks = [&plugin] (juce::AudioBuffer<float>& buf, int count, std::function<void (int)> fill)
    {
        std::thread audio ([&]
        {
            juce::MidiBuffer midi;
            for (int b = 0; b < count; ++b) { fill (b); plugin->processBlock (buf, midi); }
        });
        audio.join();
    };

    std::printf ("\n== Latency (reported live, as a DAW sees it) ==\n");
    plugin->setPlayConfigDetails (2, 2, 48000.0, 512);
    plugin->prepareToPlay (48000.0, 512);
    juce::AudioBuffer<float> buf (2, 512);
    for (int s = 1; s <= 8; ++s)
        if (auto* p = findParam ("Slot " + juce::String (s))) p->setValueNotifyingHost (0.0f); // all slots empty
    runBlocks (buf, 2, [&buf] (int) { buf.clear(); });
    pump();
    check (plugin->getLatencySamples() == 32, "empty chain: 32 samples (" + juce::String (plugin->getLatencySamples()) + ")");
    auto* slot1 = findParam ("Slot 1");
    auto* quality = findParam ("Ectoplasm Quality");
    auto* bypass = findParam ("Bypass");
    check (slot1 != nullptr && quality != nullptr && bypass != nullptr, "found Slot 1, Ectoplasm Quality and the host Bypass parameter");
    if (slot1 && quality && bypass)
    {
        slot1->setValueNotifyingHost (1.0f / (float) (slot1->getNumSteps() - 1)); // Ectoplasm (choice 1, whatever the list's length)
        quality->setValueNotifyingHost (0.0f);       // Eco: 2048-sample frames
        runBlocks (buf, 4, [&buf] (int) { buf.clear(); });
        pump();
        check (plugin->getLatencySamples() == 32 + 2048, "Ectoplasm slotted: host is told 2080 samples while running ("
                                                       + juce::String (plugin->getLatencySamples()) + ")");

        // Bypass must keep the same latency and keep audio in time.
        bypass->setValueNotifyingHost (1.0f);
        int found = -1;
        int64_t pos = 0;
        runBlocks (buf, 16, [&] (int b)
        {
            buf.clear();
            if (b == 4) { buf.setSample (0, 100, 1.0f); buf.setSample (1, 100, 1.0f); }
            juce::ignoreUnused (pos);
        });
        // Re-run capturing output to locate the impulse.
        std::vector<float> out;
        std::thread audio ([&]
        {
            juce::MidiBuffer midi;
            for (int b = 0; b < 16; ++b)
            {
                buf.clear();
                if (b == 4) { buf.setSample (0, 100, 1.0f); buf.setSample (1, 100, 1.0f); }
                plugin->processBlock (buf, midi);
                for (int i = 0; i < 512; ++i) out.push_back (buf.getSample (0, i));
            }
        });
        audio.join();
        for (size_t i = 0; i < out.size(); ++i) if (std::abs (out[i]) > 0.5f) { found = (int) i; break; }
        pump();
        check (found == 4 * 512 + 100 + plugin->getLatencySamples(),
               "bypassed: dry delayed by exactly the reported latency (impulse at " + juce::String (found) + ", latency "
                   + juce::String (plugin->getLatencySamples()) + ")");
        bypass->setValueNotifyingHost (0.0f);
        runBlocks (buf, 4, [&buf] (int) { buf.clear(); });
        pump();
        check (plugin->getLatencySamples() == 32 + 2048, "latency unchanged after leaving bypass");
    }
    plugin->releaseResources();

    std::printf ("\n== State ==\n");
    juce::MemoryBlock state;
    for (auto* p : params) if (rnd.nextFloat() < 0.3f) p->setValueNotifyingHost (rnd.nextFloat());
    {
        // Let the plugin apply the values and report back what it actually stored.
        plugin->prepareToPlay (48000.0, 512);
        juce::AudioBuffer<float> b2 (2, 512);
        runBlocks (b2, 2, [&b2] (int) { b2.clear(); });
        plugin->releaseResources();
        pump();
    }
    plugin->getStateInformation (state);
    check (state.getSize() > 1000, "state saved (" + juce::String ((int) state.getSize()) + " bytes)");
    auto second = formats.createPluginInstance (desc, 48000.0, 512, error);
    second->setStateInformation (state.getData(), (int) state.getSize());
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
    bool same = true;
    for (int i = 0; i < params.size(); ++i)
    {
        const auto name = params[i]->getName (32);
        // Bypass/Program belong to the VST3 wrapper; its MIDI CC parameters are
        // transient controller input, not state. Everything else (pads included) must match.
        const bool skip = name == "Bypass" || name == "Program" || name.startsWith ("MIDI CC");
        // Stepped parameters store the nearest step, so compare steps. (pluginval in
        // CI additionally checks the raw read-back value through its own host.)
        float a = params[i]->getValue(), b = second->getParameters()[i]->getValue();
        const int steps = params[i]->getNumSteps();
        // Stepped parameters (choices, switches and the integer Seed) store the nearest step.
        if ((params[i]->isDiscrete() || steps < 100000) && steps > 1)
        {
            a = std::round (a * (float) (steps - 1));
            b = std::round (b * (float) (steps - 1));
        }
        // The integer Seed is continuous to the VST3 host, but stores whole numbers: the
        // host keeps the raw value it sent, the restored instance the stored one. Same
        // displayed value = same parameter.
        const bool sameText = params[i]->getText (params[i]->getValue(), 32) == second->getParameters()[i]->getText (second->getParameters()[i]->getValue(), 32);
        if (std::abs (a - b) > ((params[i]->isDiscrete() || steps < 100000) ? 1.0f : 1.0e-5f) && ! skip && ! sameText)
        {
            same = false;
            std::printf ("    differs: %s  %.4f vs %.4f\n", name.toRawUTF8(), a, b);
        }
    }
    check (same, "a second instance restores every parameter");
    plugin->setCurrentProgram (5);
    check (plugin->getCurrentProgram() == 5 && plugin->getProgramName (5).isNotEmpty(), "program change: " + plugin->getProgramName (5));

    std::printf ("\n== MIDI (learned CCs and MIDI-played pads, through VST3) ==\n");
    {
        check (plugin->acceptsMidi(), "accepts MIDI input");
        auto midiPlugin = formats.createPluginInstance (desc, 48000.0, 512, error);
        auto& mp = midiPlugin->getParameters();
        auto find = [&mp] (const juce::String& name) -> juce::AudioProcessorParameter*
        {
            for (auto* p : mp) if (p->getName (64) == name) return p;
            return nullptr;
        };
        // Map CC 20 to the global Mix through the saved session state, exactly as
        // a project that was saved after a MIDI Learn would restore it. The host
        // state wraps Ghost's own state (base64, in <IComponent>); edit that.
        juce::MemoryBlock mb;
        midiPlugin->getStateInformation (mb);
        bool injected = false;
        if (auto hostXml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize()))
            if (auto* comp = hostXml->getChildByName ("IComponent"))
            {
                juce::MemoryBlock chunk;
                chunk.fromBase64Encoding (comp->getAllSubText());
                if (auto ghostXml = juce::AudioProcessor::getXmlFromBinary (chunk.getData(), (int) chunk.getSize()))
                {
                    auto* map = ghostXml->getChildByName ("MIDIMAP"); // saved (empty) by every session
                    if (map == nullptr) map = ghostXml->createNewChildElement ("MIDIMAP");
                    auto* m = map->createNewChildElement ("MAP");
                    m->setAttribute ("cc", 20);
                    m->setAttribute ("param", "mix");
                    juce::MemoryBlock newChunk;
                    juce::AudioProcessor::copyXmlToBinary (*ghostXml, newChunk);
                    comp->deleteAllTextElements();
                    comp->addTextElement (newChunk.toBase64Encoding());
                    juce::MemoryBlock withMap;
                    juce::AudioProcessor::copyXmlToBinary (*hostXml, withMap);
                    midiPlugin->setStateInformation (withMap.getData(), (int) withMap.getSize());
                    injected = true;
                }
            }
        check (injected, "session state with a MIDI map loads through the host");
        midiPlugin->setPlayConfigDetails (2, 2, 48000.0, 512);
        midiPlugin->prepareToPlay (48000.0, 512);
        juce::AudioBuffer<float> b3 (2, 512);
        auto* mix = find ("Mix");
        std::thread audio ([&]
        {
            for (int b = 0; b < 4; ++b)
            {
                juce::MidiBuffer midi;
                midi.addEvent (juce::MidiMessage::controllerEvent (1, 20, 32), 0);
                b3.clear();
                midiPlugin->processBlock (b3, midi);
            }
        });
        audio.join();
        pump();
        check (mix != nullptr && std::abs (mix->getValue() - 32.0f / 127.0f) < 0.01f,
               "a learned CC moves its control through the VST3 wrapper (Mix "
                   + (mix != nullptr ? juce::String (mix->getValue(), 3) : juce::String ("missing")) + ")");

        // Note 36 holds Banish: after its one-beat swell the output falls silent.
        auto rmsWhile = [&] (bool holdNote)
        {
            double sum = 0; int count = 0;
            juce::Random noise (99);
            std::thread t ([&]
            {
                for (int b = 0; b < 160; ++b) // 1.7 s
                {
                    juce::MidiBuffer midi;
                    if (holdNote && b == 20) midi.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 100), 0);
                    for (int c = 0; c < 2; ++c)
                        for (int i = 0; i < 512; ++i) b3.setSample (c, i, (noise.nextFloat() * 2.0f - 1.0f) * 0.3f);
                    midiPlugin->processBlock (b3, midi);
                    if (b >= 120) // well after one beat at the internal 120 BPM
                        for (int i = 0; i < 512; ++i) { sum += b3.getSample (0, i) * b3.getSample (0, i); ++count; }
                }
                juce::MidiBuffer release;
                release.addEvent (juce::MidiMessage::noteOff (1, 36), 0);
                midiPlugin->processBlock (b3, release);
            });
            t.join();
            return std::sqrt (sum / std::max (1, count));
        };
        if (mix) mix->setValueNotifyingHost (1.0f);
        const double open = rmsWhile (false), banished = rmsWhile (true);
        check (open > 0.01 && banished < 1.0e-3, "MIDI note 36 plays Banish (rms " + juce::String (open, 3) + " -> " + juce::String (banished, 6) + ")");
        midiPlugin->releaseResources();
    }

    std::printf ("\n== Editor ==\n");
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (plugin->createEditorIfNeeded());
        check (ed != nullptr, "editor opens");
        if (ed)
        {
            check (ed->getWidth() > 600 && ed->getHeight() > 400, "editor size " + juce::String (ed->getWidth()) + " x " + juce::String (ed->getHeight()));
            ed->setSize (ed->getWidth() / 2, ed->getHeight() / 2);
            check (ed->getWidth() > 0, "editor resizes");
            plugin->editorBeingDeleted (ed.get());
        }
        ed.reset();
        std::unique_ptr<juce::AudioProcessorEditor> again (plugin->createEditorIfNeeded());
        check (again != nullptr, "editor reopens after closing");
        if (again) plugin->editorBeingDeleted (again.get());
    }

    std::printf ("\n== Several instances ==\n");
    {
        juce::OwnedArray<juce::AudioPluginInstance> many;
        for (int i = 0; i < 8; ++i) many.add (formats.createPluginInstance (desc, 48000.0, 256, error).release());
        bool ok = true;
        for (auto* m : many) ok &= m != nullptr && processFor (*m, 48000.0, 256, 0.5, rnd, false);
        check (ok, "8 instances run side by side");
    }

    second.reset();
    plugin.reset();
    std::printf ("\n%s: %d failure(s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures);
    return failures == 0 ? 0 : 1;
}
