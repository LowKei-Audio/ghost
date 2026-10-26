#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "core/Engine.h"
#include "core/Presets.h"
#include "standalone/FilePlayer.h"

namespace ghost
{
/** Per-user display settings stored with the project. */
struct UiSettings
{
    bool reducedMotion = false;
    bool gpuRenderer = false; // Windows only: Direct2D instead of the software renderer
    float scale = 1.0f;
    bool scaleChosen = false; // false until the user (or a saved project) sets a size
    int selectedSlot = 0;
    int rightTab = 0;
};

class GhostProcessor final : public juce::AudioProcessor,
                             private juce::AudioProcessorValueTreeState::Listener
{
public:
    GhostProcessor();
    ~GhostProcessor() override;

    // AudioProcessor
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    using AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Ghost"; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 12.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ---- API used by the editor (message thread) ----------------------------
    juce::AudioProcessorValueTreeState state;
    Engine engine;
    UiSettings ui;

    bool isStandalone() const { return wrapperType == wrapperType_Standalone; }
    FilePlayer& filePlayer() { return player; }

    juce::String getPresetName() const { return presetName; }
    void loadFactoryPreset (int index);
    bool saveUserPreset (const juce::String& name);
    bool loadUserPreset (const juce::File& file);
    juce::Array<juce::File> userPresets() const;

    /** Ouija corners: A=0 top-left, B=1 top-right, C=2 bottom-left, D=3 bottom-right. */
    void captureCorner (int corner);
    void clearCorner (int corner);
    bool cornerValid (int corner) const { return engine.corners.valid[(size_t) corner].load(); }
    /** Fills all four corners with seeded variations of the current sound. */
    void summonCorners();

    /** Adds a mod route from a source to a parameter. Returns the route index or -1. */
    int addModRoute (int source, int pid, float amount = 0.35f);
    void removeModRoutesFor (int pid);
    /** Mod routes targeting a parameter (route indices). */
    juce::Array<int> routesFor (int pid) const;

    void swapSlots (int a, int b);
    void setParamValue (int pid, float plain) { setParam (state, pid, plain); }
    float paramValue (int pid) const { return state.getRawParameterValue (spec (pid).id)->load(); }

    void setTapTempo();

private:
    /** Slot and Ectoplasm Quality changes alter latency: tell the host at once,
        even while the transport is stopped. */
    void parameterChanged (const juce::String& id, float) override;
    TransportInfo readTransport();
    void prepareInput (juce::AudioBuffer<float>& buffer);
    /** Writes the input into the bypass delay and returns it delayed by `latency`. */
    void delayDry (const juce::AudioBuffer<float>& in, int latency);
    void crossfade (juce::AudioBuffer<float>& buffer, bool towardsDry);

    // Bypass: the dry signal delayed by exactly the reported latency, so a
    // bypassed Ghost stays in time, plus a short crossfade on every switch.
    static constexpr int kBypassRing = 4096, kFade = 256;
    juce::AudioBuffer<float> bypassRing, delayedDry;
    int bypassWrite = 0;
    bool wasBypassed = false;

    juce::ValueTree cornersToTree() const;
    void cornersFromTree (const juce::ValueTree& t);

    FilePlayer player;
    juce::String presetName { "First Haunting" };
    int currentProgram = 0;
    juce::Array<double> tapTimes;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GhostProcessor)
};
} // namespace ghost
