#pragma once
// Ghost editor. All controls live in one fixed-size content component that is
// scaled as a whole, so the layout is identical at every window size and on
// high-DPI screens. A single frame timer drives every visual update.
//
// Two views on the same canvas, like the other LowKei Audio plugins:
//   Easy - the Room (larger), Manifest and the special FX, one Mix knob per
//          slot, the chain and the output. The default for a new instance.
//   Pro  - every control: the selected module's panel, the Spirit Board,
//          Haunt, Ritual (1.3) and the mod matrix around a smaller Room.
// Both use the same components; switching only re-lays them out.

#include "PluginProcessor.h"
#include "gui/RoomView.h"
#include "gui/SpiritBoard.h"
#include "gui/Panels.h"

namespace ghost
{
class GhostContent final : public juce::Component, public juce::DragAndDropContainer
{
public:
    static constexpr int kWidth = 1180, kHeight = 760, kStandaloneBar = 44;

    explicit GhostContent (GhostProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void tick (float dt);
    void showTab (int tab);
    /** Applies proc.ui.proMode: shows and lays out the Easy or Pro view. */
    void applyMode();

    std::function<void()> onSettingsChanged;

#if GHOST_TEST_BUILD
    /** What the tests check: which view's components are showing. */
    bool showsProControls() const  { return modulePanel.isVisible() && tabBoard.isVisible() && ! slotMix.isVisible(); }
    bool showsEasyControls() const { return slotMix.isVisible() && ! modulePanel.isVisible() && ! board.isVisible()
                                            && ! haunt.isVisible() && ! matrix.isVisible(); }
    juce::Rectangle<int> roomBoundsForTest() const { return room.getBounds(); }
    void ritualViewForTest (int view) { ritual.setView (view); }
    void paintForTest (bool on) { modulePanel.setPainting (on); }
#endif

private:
    GhostProcessor& proc;
    TopBar topBar;
    RoomView room;
    juce::TextButton tabBoard { "SPIRIT BOARD" }, tabHaunt { "HAUNT" }, tabMatrix { "MATRIX" }, tabRitual { "RITUAL" }, tabScenes { "SCENES" };
    SpiritBoard board;
    HauntPanel haunt;
    RitualPanel ritual;            // 1.3
    ScenesPanel scenes;            // 1.6
    ScenePads easyScenes;          // 1.6: the Easy view's row of eight
    MatrixPanel matrix;
    ModulePanel modulePanel;
    FxPanel fx;
    SlotMixPanel slotMix;
    ChainStrip chain;
    OutputPanel output;
    std::unique_ptr<StandaloneBar> standaloneBar;
    juce::Rectangle<int> roomArea, rightArea, moduleArea, fxArea, mixArea, chainArea, outputArea;
    void layoutPro (juce::Rectangle<int> r);
    void layoutEasy (juce::Rectangle<int> r);
};

class GhostEditor final : public juce::AudioProcessorEditor,
                          private juce::Timer,
                          private juce::DarkModeSettingListener
{
public:
    explicit GhostEditor (GhostProcessor& p);
    ~GhostEditor() override;
    void paint (juce::Graphics&) override {}
    void resized() override;
    void parentHierarchyChanged() override { applyRenderer(); }
    /** 1.6: Ctrl+Z undoes, Ctrl+Shift+Z and Ctrl+Y redo (when the host passes the keys on). */
    bool keyPressed (const juce::KeyPress& key) override
    {
        const auto mods = key.getModifiers();
        if (! mods.isCommandDown()) return false;
        const int c = key.getKeyCode();
        if ((c == 'Z' || c == 'z') && ! mods.isShiftDown()) { proc.undo(); return true; }
        if (((c == 'Z' || c == 'z') && mods.isShiftDown()) || c == 'Y' || c == 'y') { proc.redo(); return true; }
        return false;
    }
#if GHOST_TEST_BUILD
    void tickForTest (float dt) { content->tick (dt); }
    void showTabForTest (int tab) { content->showTab (tab); }
    void setModeForTest (bool pro) { proc.ui.proMode = pro; content->applyMode(); }
    /** Runs one frame of the editor timer (theme changes rebuild on a frame). */
    void frameForTest() { timerCallback(); }
    GhostContent& contentForTest() { return *content; }
#endif

private:
    void timerCallback() override;
    void darkModeSettingChanged() override;
    /** Creates (or re-creates, after a theme change) every control. */
    void buildContent();
    void applySettings();
    void applyRenderer();
    int baseHeight() const;

    GhostProcessor& proc;
    GhostLookAndFeel lnf;
    std::unique_ptr<GhostContent> content;
    std::unique_ptr<juce::TooltipWindow> tooltips;
    double lastTick = 0;
    int shownThemeGeneration = -1;
};
} // namespace ghost
