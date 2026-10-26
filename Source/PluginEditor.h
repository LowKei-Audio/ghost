#pragma once
// Ghost editor. All controls live in one fixed-size content component that is
// scaled as a whole, so the layout is identical at every window size and on
// high-DPI screens. A single frame timer drives every visual update.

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

    std::function<void()> onSettingsChanged;

private:
    GhostProcessor& proc;
    TopBar topBar;
    RoomView room;
    juce::TextButton tabBoard { "SPIRIT BOARD" }, tabHaunt { "HAUNT" }, tabMatrix { "MATRIX" };
    SpiritBoard board;
    HauntPanel haunt;
    MatrixPanel matrix;
    ModulePanel modulePanel;
    FxPanel fx;
    ChainStrip chain;
    OutputPanel output;
    std::unique_ptr<StandaloneBar> standaloneBar;
    juce::Rectangle<int> roomArea, rightArea, moduleArea, fxArea, chainArea, outputArea;
};

class GhostEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit GhostEditor (GhostProcessor& p);
    ~GhostEditor() override;
    void paint (juce::Graphics&) override {}
    void resized() override;
    void parentHierarchyChanged() override { applyRenderer(); }
#if GHOST_TEST_BUILD
    void tickForTest (float dt) { content.tick (dt); }
    void showTabForTest (int tab) { content.showTab (tab); }
#endif

private:
    void timerCallback() override;
    void applySettings();
    void applyRenderer();
    int baseHeight() const;

    GhostProcessor& proc;
    GhostLookAndFeel lnf;
    GhostContent content;
    std::unique_ptr<juce::TooltipWindow> tooltips;
    double lastTick = 0;
};
} // namespace ghost
