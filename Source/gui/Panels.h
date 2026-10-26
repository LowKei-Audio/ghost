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

    class Tile;
private:
    GhostProcessor& proc;
    juce::OwnedArray<Tile> tiles;
    int shownRouting = -1;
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
private:
    void showPresetMenu();
    void step (int delta);
    void savePreset();
    void showSettings();
    GhostProcessor& proc;
    juce::TextButton prev { "<" }, next { ">" }, presetButton, save { "SAVE" };
    juce::TextButton seance { "SEANCE" }, parallel { "PARALLEL" };
    ParamToggle afterlife;
    juce::TextButton reseed { "RESEED" }, settings { "SETTINGS" };
    juce::String shownPreset;
    int shownSeed = -1, shownRouting = -1;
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
