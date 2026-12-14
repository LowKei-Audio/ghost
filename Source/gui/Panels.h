#pragma once
// The editor's panels. Each exposes refresh(), called by the editor's single
// frame timer, so nothing animates or repaints unless something changed.

#include "Widgets.h"

namespace ghost
{
// ---- Haunt: modulation sources ------------------------------------------------
class HauntPanel final : public juce::Component
{
public:
    explicit HauntPanel (GhostProcessor& p);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh();
private:
    void showWanderer (int w);
    GhostProcessor& proc;
    juce::OwnedArray<ModChip> chips;
    juce::OwnedArray<juce::TextButton> wanderTabs;
    juce::OwnedArray<ParamKnob> wanderKnobs, sourceKnobs;
    ParamCombo detect;                 // 1.2: Detect From (Input / Key)
    int shownKeyState = -1, shownKeyDb = 0;
    int selected = 0;
    std::array<float, 120> history {};
    int historyPos = 0;
};

// ---- Mod matrix -----------------------------------------------------------------
class MatrixPanel final : public juce::Component
{
public:
    explicit MatrixPanel (GhostProcessor& p);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh();
private:
    struct Row
    {
        std::unique_ptr<juce::ComboBox> source;
        std::unique_ptr<APVTS::ComboBoxAttachment> sourceAtt;
        std::unique_ptr<juce::TextButton> target;
        std::unique_ptr<juce::Slider> depth;
        std::unique_ptr<APVTS::SliderAttachment> depthAtt;
        std::unique_ptr<ParamToggle> bipolar;
        std::unique_ptr<juce::TextButton> clear;
        int shownTarget = -1;
    };
    void chooseTarget (int route);
    GhostProcessor& proc;
    std::array<Row, kNumRoutes> rows;
};

// ---- Selected module's controls -------------------------------------------------
class ModulePanel final : public juce::Component
{
public:
    explicit ModulePanel (GhostProcessor& p);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh();
    std::function<void()> onModuleChosen;
private:
    void rebuild();
    GhostProcessor& proc;
    int shownSlot = -1, shownType = -1;
    juce::OwnedArray<juce::Component> controls;
    juce::Array<ParamKnob*> knobs;
    std::unique_ptr<ParamToggle> bypass;
    juce::OwnedArray<juce::TextButton> pickers; // empty-slot module chooser
};

// ---- Chain strip ------------------------------------------------------------------
class ChainStrip final : public juce::Component
{
public:
    explicit ChainStrip (GhostProcessor& p);
    ~ChainStrip() override;
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh();
    std::function<void()> onSelectionChanged;
    /** Easy view has no module panel, so a click on a tile opens the module menu. */
    void setEasy (bool e) { easy = e; }
    bool isEasy() const { return easy; }

    class Tile;
private:
    GhostProcessor& proc;
    juce::OwnedArray<Tile> tiles;
    juce::TextButton seance { "SEANCE" }, parallel { "PARALLEL" };
    int shownRouting = -1;
    bool easy = false;
};

// ---- Easy view: one Mix knob per slot ------------------------------------------------
class SlotMixPanel final : public juce::Component
{
public:
    explicit SlotMixPanel (GhostProcessor& p);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh();
private:
    void rebuild (int slot);
    GhostProcessor& proc;
    std::array<std::unique_ptr<ParamKnob>, kNumSlots> knobs;
    std::array<int, kNumSlots> shownType;
};

// ---- Manifest + special FX --------------------------------------------------------
class FxPanel final : public juce::Component
{
public:
    explicit FxPanel (GhostProcessor& p);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh();
private:
    GhostProcessor& proc;
    ParamKnob manifest;
    ParamCombo manifestMode;           // 1.2: Classic / Routes Only (Pro view)
    juce::OwnedArray<HoldPad> pads;
    ParamCombo rewindLen, spiritRate;
};

// ---- Output ---------------------------------------------------------------------------
class OutputPanel final : public juce::Component
{
public:
    explicit OutputPanel (GhostProcessor& p);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh();
private:
    GhostProcessor& proc;
    ParamKnob tilt, mix, output;
    Meter inMeter, outMeter;
    float shownGr = -1;
    int shownLatency = -1;
};

// ---- Top bar ----------------------------------------------------------------------------
class TopBar final : public juce::Component
{
public:
    explicit TopBar (GhostProcessor& p);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh();
    std::function<void()> onSettingsChanged;
    std::function<void()> onModeChanged;
private:
    void showPresetMenu();
    void step (int delta);
    void savePreset();
    void showSettings();
    GhostProcessor& proc;
    juce::TextButton prev { "<" }, next { ">" }, presetButton, save { "SAVE" };
    // A/B compare + morph.
    juce::TextButton slotA { "A" }, slotB { "B" }, copy { "COPY" };
    juce::Slider morph;
    ParamToggle afterlife;
    juce::TextButton reseed { "RESEED" }, settings { "SETTINGS" };
    juce::TextButton easyButton { "EASY" }, proButton { "PRO" };
    juce::String shownPreset;
    int shownSeed = -1, shownSlot = -1;
    bool shownPro = false;
};

// ---- Standalone transport ----------------------------------------------------------------
class StandaloneBar final : public juce::Component
{
public:
    explicit StandaloneBar (GhostProcessor& p);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh();
private:
    GhostProcessor& proc;
    juce::TextButton load { "LOAD AUDIO" }, play { "PLAY" }, loop { "LOOP" }, tap { "TAP" };
    juce::Slider bpm;
    std::unique_ptr<APVTS::SliderAttachment> bpmAtt;
    std::unique_ptr<juce::FileChooser> chooser;
    double shownProgress = -1;
};
} // namespace ghost
