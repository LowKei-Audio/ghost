#pragma once
#include <set>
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
    // 1.7: three rows of source chips.
    static constexpr int kChipRow = 24, kChipGap = 6, kWanderH = 120;
    static constexpr int kChipsTotal = 18 + 3 * (kChipRow + 3) + kChipGap;

    void showWanderer (int w);
    GhostProcessor& proc;
    juce::OwnedArray<ModChip> chips;
    juce::OwnedArray<juce::TextButton> wanderTabs;
    juce::OwnedArray<ParamKnob> wanderKnobs, sourceKnobs;
    std::unique_ptr<ParamCombo> wanderSync;   // 1.8
    ParamCombo detect;                 // 1.2: Detect From (Input / Key)
    int shownKeyState = -1, shownKeyDb = 0;
    int selected = 0;
    std::array<float, 120> history {};
    int historyPos = 0;
};

// ---- Ritual (1.3; two lanes and step Chance in 1.4): the 16-step Haunt sources -------------
class RitualPanel final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit RitualPanel (GhostProcessor& p);
    void resized() override;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void refresh();
    /** The grid's view: each step's level, its chance (1.4) or its ratchets (1.5). */
    enum View { ViewLevel = 0, ViewChance, ViewRatchet };
    void setView (int v) { view = juce::jlimit (0, 2, v); updateModeButtons(); repaint(); }
private:
    /** Draws the step under the mouse (and every step crossed since the last event). */
    void drawAt (juce::Point<float> pos);
    void setStep (int step, float value);
    int stepAt (float x) const;
    int lane() const { return juce::jlimit (0, 1, proc.ui.ritualLane.load()); }
    /** The parameter the grid draws: a step's level, or (Chance view) its chance. */
    int drawnPid (int step) const
    {
        return view == ViewChance ? ritualLaneChancePid (lane(), step) : view == ViewRatchet ? ritualLaneRatchetPid (lane(), step) : ritualLaneStepPid (lane(), step);
    }
    void showLane (int l);
    void updateModeButtons();
    GhostProcessor& proc;
    ModChip chip, chip2;
    ParamCombo rate, rate2;
    ParamKnob steps, glide, swing, steps2, glide2, swing2;
    ParamKnob slide, slide2;   // 1.9: Slide Time
    void toggleSlide (int step);   // 1.9: shift-click
    int shownSlides = -1;
    juce::TextButton random { "RANDOM" }, reset { "RESET" };
    juce::TextButton euclid { "EUCLID" }, copyLane { "COPY" }, pasteLane { "PASTE" };   // 1.7
    void showEuclid();
    juce::TextButton laneA { "LANE 1" }, laneB { "LANE 2" }, levelView { "LEVEL" }, chanceViewButton { "CHANCE" }, ratchetViewButton { "RATCHET" };
    juce::Rectangle<int> grid;
    std::array<float, kRitualSteps> shownValue {}, shownChance {}, shownRatchet {};
    int shownStep = -1, shownSteps = -1, lastDrawStep = -1, shownLane = -1;
    bool shownPlays = true;
    int view = ViewLevel;
    float lastDrawValue = 0.0f;
    std::set<int> touched;   // parameters in the current gesture
};

// ---- Scenes (1.6): eight stored sounds, recalled on the beat or bar ---------------------------
class ScenePads final : public juce::Component, public juce::SettableTooltipClient
{
public:
    /** `compact`: one row of small numbered pads (Easy view); otherwise a 4 x 2 grid with names. */
    ScenePads (GhostProcessor& p, bool compact);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void refresh();
private:
    int padAt (juce::Point<int> pos) const;
    juce::Rectangle<float> padBounds (int k) const;
    void showMenu (int k);
    GhostProcessor& proc;
    const bool compact;
    int shownActive = -2, shownPending = -2, blink = 0;
    std::array<bool, kNumScenes> shownUsed {};
};

/** 1.7: Scene Morph's XY pad. Each corner plays a Scene; drag the dot between them. */
class MorphPad final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit MorphPad (GhostProcessor& p);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void refresh();
private:
    juce::Rectangle<float> padArea() const;
    void moveTo (juce::Point<float> pos);
    GhostProcessor& proc;
    float shownX = -1.0f, shownY = -1.0f;
    int shownNearest = -2;
    bool shownOn = false, dragging = false;
};

class ScenesPanel final : public juce::Component
{
public:
    explicit ScenesPanel (GhostProcessor& p);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh();
private:
    void showView (int v);
    void fillCornerMenus();
    GhostProcessor& proc;
    ScenePads pads;
    juce::ComboBox quant, morph;
    // 1.7: the XY morph view.
    juce::TextButton padsView { "PADS" }, morphView { "XY MORPH" };
    MorphPad morphPad;
    ParamToggle morphOn;
    std::array<juce::ComboBox, 4> corners;
    juce::StringArray shownNames;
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

// ---- Spectral Paint (1.5): paint Ectoplasm's bands over the live spectrum ------------------
class SpectralPaintView final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit SpectralPaintView (GhostProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void refresh();
private:
    int bandAt (float x) const;
    void setBand (int b, float v);
    void paintAt (juce::Point<float> pos);
    GhostProcessor& proc;
    juce::TextButton reset { "RESET" }, invert { "INVERT" };
    juce::Rectangle<int> area;
    std::array<float, kPaintBands> shownLevel {}, shownPaint {};
    std::set<int> touched;
    int lastBand = -1;
    float lastValue = 0.0f;
};

// ---- Band Feed crossovers (1.5): shown in the module header when Feed is a band ------------
class BandSplitBox final : public juce::Component
{
public:
    explicit BandSplitBox (GhostProcessor& p);
    void resized() override;
    void paint (juce::Graphics&) override;
private:
    /** A compact value box: drag left/right to change it, double-click for the default. */
    struct ValueBox final : juce::Slider
    {
        void paint (juce::Graphics&) override;
    };
    ValueBox low, high;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> lowAtt, highAtt;
};

/** 1.6: favourite presets, per user (every project, every instance): stored by name. */
juce::StringArray favouritePresets();
bool isFavouritePreset (const juce::String& name);
void setFavouritePreset (const juce::String& name, bool favourite);

/** 1.5: the preset search browser (the top bar opens it in a call-out; tests render it). */
std::unique_ptr<juce::Component> makePresetBrowser (GhostProcessor& p, const juce::String& query = {});

// ---- Selected module's controls -------------------------------------------------
class ModulePanel final : public juce::Component
{
public:
    explicit ModulePanel (GhostProcessor& p);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh();
    std::function<void()> onModuleChosen;
    /** 1.5: Ectoplasm's Spectral Paint view (tests and screenshots; the PAINT button in use). */
    void setPainting (bool on) { painting = on; rebuild(); }
private:
    void rebuild();
    GhostProcessor& proc;
    int shownSlot = -1, shownType = -1;
    int shownCasketGr = -1, shownCasketKey = -1;   // 1.4: Casket's live status line
    juce::String statusLine() const;
    void layoutHeader (juce::Rectangle<int>& head);
    bool feedIsBand() const;
    std::unique_ptr<BandSplitBox> split;            // 1.5
    std::unique_ptr<SpectralPaintView> paintView;    // 1.5 (Ectoplasm)
    juce::TextButton paintButton { "PAINT" };
    juce::TextButton diceButton { "DICE" };          // 1.6: re-roll this module
    juce::TextButton presetButton { "PRESET" };      // 1.9: this module's own presets
    void showModulePresets();
    juce::TextButton soloButton { "SOLO" }, deltaButton { "DELTA" };   // 1.8: listen to this slot
    int shownListen = -2;
    bool painting = false, shownSplit = false;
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
    /** Conjure (1.3): a click draws a new chain; a right-click offers Keep chain and Undo. */
    struct ConjureButton final : juce::TextButton
    {
        using juce::TextButton::TextButton;
        std::function<void()> onMenu;
        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu() && onMenu) { onMenu(); return; }
            juce::TextButton::mouseDown (e);
        }
    };
    ConjureButton conjure { "CONJURE" };
    ConjureButton mutate { "MUTATE" };          // 1.4: a click nudges the sound; a right-click picks how far
    juce::ComboBox style;                       // 1.4: what Conjure leans towards
    ConjureButton undo { "UNDO" }, redo { "REDO" };      // 1.6: every edit; 1.7: right-click for the history
    juce::TextButton listenBanner;                       // 1.8: "LISTENING: SLOT 2 SOLO" (click to stop)
    int shownListening = -2;
    void showHistory (bool redoSide);
    void showConjureMenu();
    void showMutateMenu();
    int shownRouting = -1;
    bool shownConjuring = false, shownCanUndo = true, shownCanRedo = true;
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
    struct RightClick final : juce::MouseListener
    {
        std::function<void()> onRightClick;
        void mouseDown (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu() && onRightClick) onRightClick(); }
    } presetRightClick;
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
