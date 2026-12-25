#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include "core/Engine.h"
#include "core/Presets.h"
#include "core/Conjure.h"
#include <thread>
#include "standalone/FilePlayer.h"
#include "state/MidiLearn.h"

namespace ghost
{
/** Per-user display settings stored with the project (never in presets). The editor uses
    them on the message thread while a host may save or load on its own, so each is atomic. */
struct UiSettings
{
    std::atomic<bool> proMode { false };       // Easy (default) shows the essentials; Pro shows every control
    std::atomic<bool> reducedMotion { false };
    std::atomic<bool> gpuRenderer { false };   // Windows only: Direct2D instead of the software renderer
    std::atomic<float> scale { 1.0f };
    std::atomic<bool> scaleChosen { false };   // false until the user (or a saved project) sets a size
    std::atomic<int> selectedSlot { 0 };
    std::atomic<int> rightTab { 0 };
    std::atomic<int> conjureStyle { 0 };       // 1.4: ConjureStyle
    std::atomic<int> mutateAmount { 1 };       // 1.4: 0 Subtle, 1 Medium, 2 Wild
    std::atomic<int> ritualLane { 0 };         // 1.4: the lane the Ritual tab shows
    std::atomic<int> sceneQuant { 2 };         // 1.6: Scenes switch 0 now, 1 on the beat, 2 on the bar
    std::atomic<int> sceneMorph { 0 };         // 1.6: 0 Off, 1 1/4, 2 1/2, 3 1 Bar, 4 2 Bars
    std::atomic<int> scenesView { 0 };         // 1.7: the Scenes tab shows 0 the pads, 1 the XY morph
};

class GhostProcessor final : public juce::AudioProcessor,
                             private juce::AudioProcessorValueTreeState::Listener,
                             private juce::Timer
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
    bool acceptsMidi() const override  { return true; }   // MIDI learn + MIDI-played pads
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

    juce::String getPresetName() const { const juce::ScopedLock sl (sessionLock); return presetName; }
    void loadFactoryPreset (int index);
    bool saveUserPreset (const juce::String& name);
    bool loadUserPreset (const juce::File& file);
    juce::Array<juce::File> userPresets() const;
    // 1.9: module presets: one module's settings, saved and loaded on their own (in the user
    // preset folder, Modules/<module>/<name>.ghostmodule). Loading is one undo step.
    juce::File modulePresetFolder (int type) const;
    bool saveModulePreset (int type, const juce::String& name);
    juce::Array<juce::File> modulePresets (int type) const;
    bool loadModulePreset (int type, const juce::File& file);
    void resetModule (int type);   // its defaults, one undo step
    // 1.10: factory module presets: the module's settings from the first factory presets
    // that use it (named after them), so each module has ready-made starting points.
    struct ModulePreset { juce::String name; std::vector<std::pair<int, float>> values; };
    static std::vector<ModulePreset> factoryModulePresets (int type, int count = 3);
    void loadModuleValues (int type, const juce::String& label, const std::vector<std::pair<int, float>>& values);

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

    // ---- MIDI learn (session state, never in presets) ------------------------
    MidiLearn midiLearn; // declared after `state`: sized from the parameter list
    /** Index of a parameter in getParameters() (equals its Pid; checked by the tests). */
    int paramIndex (int pid) const;

    // ---- A/B compare and morph (message thread; session state) ---------------
    int  getActiveSlot() const noexcept { return activeSlot.load(); }
    /** Stores the live sound in the active slot, then loads `slot` (0 = A, 1 = B).
        The first visit to B starts from the current sound, so nothing is lost. */
    void selectSlot (int slot);
    /** Copies the live sound into the other slot. */
    void copyActiveToOtherSlot();
    /** Blends every sound parameter between A (0) and B (1). Choices and
        switches (including slot modules) flip at the halfway point. */
    void morph (float amount);
    float getMorph() const noexcept { return morphAmount.load(); }

    // ---- Conjure (1.3; message thread; locks and undo are session-only) -----------
    /** Draws a new, level-matched sound on a worker thread; it is applied (through the
        sound-change gate) when ready. `newChain` redraws the modules too. Ignored while
        a Conjure is already running. */
    void conjure (bool newChain);
    /** 1.4: nudges the current sound (by ui.mutateAmount) on a worker thread, level kept. */
    void mutate();
    /** Draws and applies at once on this thread (tests). Returns the result. */
    ConjureResult conjureNow (bool newChain, uint32_t seed);
    ConjureResult mutateNow (uint32_t seed);
    bool isConjuring() const noexcept { return conjuring.load(); }
    /** 1.6: Undo is for every edit now; these keep their 1.3 names. */
    bool undoConjure() { return undo(); }
    bool canUndoConjure() const { return canUndo(); }

    // ---- Undo / Redo (1.6; message thread; session-only) ----------------------------
    // Every edit made by hand (a knob gesture, a module, a draw, a preset, a Scene, Conjure,
    // Mutate, Dice) is one step; changes in one 30 Hz tick are one step. Host automation and
    // modulation are never recorded (they make no gestures). 64 steps.
    bool undo();
    bool redo();
    // ---- 1.7: Euclidean Ritual and lane copy / paste (message thread) ----------------------
    /** Fills lane's active steps with `hits` spread evenly, rotated by `rotate`, in a view's
        terms (0 Level: 100% / 0%, 1 Chance: 100% / 0%, 2 Ratchet: 2 / 1). `newStep` opens
        the undo step (the first change of a Euclid session); later calls join it. */
    void applyEuclid (int lane, int view, int hits, int rotate, bool newStep);
    void copyLane (int lane);
    void pasteLane (int lane);
    bool canPasteLane() const;
    /** 1.7: what each step in the history did, newest first (Undo's list, or Redo's). */
    juce::StringArray historyLabels (bool redoSide) const;
    /** 1.7: several steps at once (from the history list); returns how many were taken. */
    int undoSteps (int count);
    int redoSteps (int count);
    bool canUndo() const;
    bool canRedo() const;

    // ---- Dice (1.6) -------------------------------------------------------------------
    /** Re-rolls the settings of one slot's module, level-kept (worker thread, like Conjure). */
    void dice (int slot);
    /** 1.7: the starred presets (names) the Favourites Style draws from (the GUI keeps it current). */
    void setFavourites (const juce::StringArray& names);
    /** 1.7: a factory or user preset's plain values by name (empty if there is none). */
    std::vector<float> presetPlain (const juce::String& name) const;
    ConjureResult diceNow (int slot, uint32_t seed);

    // ---- Scenes (1.6; message thread; saved with the project) ---------------------------
    bool sceneUsed (int k) const;
    juce::String sceneName (int k) const;
    /** Stores the live sound in Scene k. */
    void storeScene (int k);
    void clearScene (int k);
    /** 1.8: Solo (mode 0) or Delta (mode 1) a slot; the same again, or slot -1, stops.
        Monitoring only: not a parameter, not saved. listeningTo(): slot * 2 + mode, or -1. */
    void toggleListen (int slot, int mode)
    {
        const bool same = engine.listenSlot.load() == slot && engine.listenMode.load() == mode;
        engine.listenMode = mode;
        engine.listenSlot = (slot < 0 || same) ? -1 : slot;
    }
    int listeningTo() const { const int s = engine.listenSlot.load(); return s < 0 ? -1 : s * 2 + engine.listenMode.load(); }
    /** 1.8: copy a stored Scene over another pad; swap two pads (empty ones too). */
    void copyScene (int from, int to);
    void swapScenes (int a, int b);
    /** 1.7: Scene Morph. Hands the engine the four corners' Scenes (when they changed), and
        writes the morphed sound to the parameters when Morph is switched off. The timer
        calls both; the tests too. */
    void syncMorphCorners();
    void commitMorph();
    /** Recalls Scene k, on the beat or bar (ui.sceneQuant), morphing (ui.sceneMorph). */
    bool recallScene (int k);
    int activeScene() const noexcept { return activeSceneIdx.load(); }       // -1 = none
    int pendingScene() const noexcept { return engine.scenePending() ? pendingSceneIdx.load() : -1; }
    /** Writes a taken Scene to the host parameters (the timer does it; tests may call it). */
    void commitScene();
    void setSlotLocked (int slot, bool locked) { if (juce::isPositiveAndBelow (slot, kNumSlots)) slotLocks[(size_t) slot].store (locked); }
    bool isSlotLocked (int slot) const { return juce::isPositiveAndBelow (slot, kNumSlots) && slotLocks[(size_t) slot].load(); }
    /** The level of the last conjured sound relative to the input (dB), for the tests. */
    float lastConjureLevelDb() const noexcept { return conjureLevel.load(); }
    /** Applies a finished background Conjure (called by the timer; tests may call it). */
    void applyPendingConjure();
    /** Tests: close the open undo transaction now (the timer does it each tick). */
    void commitTransactionForTest() { commitTransaction(); }
    /** Everything except the pads, the Scene number and (1.7) Scene Morph's controls. */
    bool isSoundParameter (int index) const;

private:
    void timerCallback() override; // applies MIDI-learned CC values on the message thread
    /** Parameters, Spirit Board corners and the preset name: what a preset holds. */
    juce::ValueTree soundTree(); // non-const: APVTS::copyState locks the state
    /** `releasePads`: presets never press a pad; a project restores exactly what was saved. */
    void applySoundTree (const juce::ValueTree& tree, bool releasePads);
    void handleMidi (const juce::MidiBuffer& midi, bool playPads);
    std::vector<float> captureValues() const;
    void applyValues (const std::vector<float>& values);
    void writeCompare (juce::ValueTree& root) const;
    void readCompare (const juce::ValueTree& root);

    /** Slot and Ectoplasm Quality changes alter latency: tell the host at once,
        even while the transport is stopped. */
    void parameterChanged (const juce::String& id, float) override;

    /** Tells the host a new latency, from any thread (see the .cpp). */
    void reportLatency (int latency);
    std::atomic<int> reportedLatency { -1 };   // what the host was last told
    juce::SpinLock latencyLock;
    TransportInfo readTransport();
    void prepareInput (juce::AudioBuffer<float>& buffer);
    /** Copies the Key (sidechain) into keyScratch; returns its channel count (0 = none routed). */
    int captureKey (const juce::AudioBuffer<float>& buffer);
    /** Writes the input into the bypass delay and returns it delayed by `latency`. */
    void delayDry (const juce::AudioBuffer<float>& in, int latency);
    void crossfade (juce::AudioBuffer<float>& buffer, bool towardsDry);

    // Bypass: the dry signal delayed by exactly the reported latency, so a
    // bypassed Ghost stays in time, plus a short crossfade on every switch.
    static constexpr int kBypassRing = 4096, kFade = 256;
    juce::AudioBuffer<float> bypassRing, delayedDry, keyScratch;
    int bypassWrite = 0;
    bool wasBypassed = false;

    juce::ValueTree cornersToTree() const;
    void cornersFromTree (const juce::ValueTree& t);

    FilePlayer player;
    // Session data the editor changes on the message thread while a host may save or load on
    // its own thread: the preset name and the A/B slots sit behind sessionLock, the rest is atomic.
    mutable juce::CriticalSection sessionLock;
    juce::String presetName { "First Haunting" };   // (sessionLock)
    void setPresetName (const juce::String& n) { const juce::ScopedLock sl (sessionLock); presetName = n; }
    int currentProgram = 0;
    juce::Array<double> tapTimes;

    std::array<std::vector<float>, 2> abSlots;   // normalised parameter values for A and B (sessionLock)
    std::array<bool, 2> abUsed { true, false };  // (sessionLock)
    std::atomic<int> activeSlot { 0 };
    std::atomic<float> morphAmount { 0.0f };

    // Conjure (1.3).
    ConjureRequest makeConjureRequest (bool newChain, uint32_t seed, bool mutate = false);
    void applyConjured (const ConjureResult& r, int kind);
    void startConjure (ConjureRequest req, int kind);
    int pendingKind = 0;                                    // (sessionLock) what conjureReady is: 0 Conjure, 1 Mutate, 2 Dice
    std::array<std::atomic<bool>, kNumSlots> slotLocks {};
    struct UndoEntry { std::vector<float> values; juce::String name; juce::String label; };   // normalised values, the preset name, what the step did (1.7)
    std::vector<UndoEntry> undoStack, redoStack;            // (sessionLock) newest last

    // Undo (1.6): a transaction opens on the first gesture and closes at the next timer tick.
    struct GestureWatcher final : juce::AudioProcessorParameter::Listener
    {
        explicit GestureWatcher (GhostProcessor& p) : owner (p) {}
        void parameterValueChanged (int, float) override {}
        void parameterGestureChanged (int, bool starting) override { owner.onGesture (starting); }
        GhostProcessor& owner;
    };
    GestureWatcher gestureWatcher { *this };
    void onGesture (bool starting);
    void commitTransaction();
    void pushUndo (const std::vector<float>& before, const juce::String& name, const juce::String& label = "Edit");
    juce::String describeEdit (const std::vector<float>& before, const std::vector<float>& after) const;
    void commitTransactionConst() const { const_cast<GhostProcessor*> (this)->commitTransaction(); }
    int pendingDiceSlot = -1;
    void applySnapshot (const UndoEntry& e);
    int openGestures = 0;                                   // (sessionLock)
    bool txOpen = false;                                    // (sessionLock)
    UndoEntry txBefore;                                     // (sessionLock)
    std::atomic<int> suppressUndo { 0 };

    // Scenes (1.6).
    std::array<std::vector<float>, kNumScenes> scenes;      // normalised values (sessionLock)
    std::array<juce::String, kNumScenes> sceneNames;        // (sessionLock)
    std::atomic<int> activeSceneIdx { -1 }, pendingSceneIdx { -1 }, sceneRequest { 0 }, sceneCommitted { 0 };
    std::atomic<int> hostSceneRequest { 0 };                // from the Scene parameter (any thread)
    std::atomic<bool> settingSceneParam { false };
    void writeScenes (juce::ValueTree& root) const;
    void readScenes (const juce::ValueTree& root);
    std::atomic<bool> conjuring { false };
    std::atomic<float> conjureLevel { 0.0f };
    std::thread conjureThread;
    std::unique_ptr<ConjureResult> conjureReady;            // (sessionLock) waiting for the timer
    int conjureCount = 0;
    juce::StringArray favouriteNames;                       // 1.7 (sessionLock)
    int scenesVersion = 0, stagedScenesVersion = -1;        // 1.7 (sessionLock)
    std::vector<float> laneClipboard;                       // 1.7: a copied Ritual lane (sessionLock)
    std::array<int, 4> stagedCorners { -1, -1, -1, -1 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GhostProcessor)
};
/** 1.7: an Euclidean rhythm: `hits` spread evenly over `steps`, rotated later by `rotate`. */
std::vector<bool> euclideanPattern (int hits, int steps, int rotate);
} // namespace ghost
