#pragma once
// Spirit Board: morph between four captured sounds by moving the planchette.
//   Click a corner (A-D) to bind the current sound to it; right-click to clear.
//   Drag the planchette to morph. Spirit Mode lets Wanderers 1 and 2 move it;
//   grabbing the planchette takes it back.
//   Summon fills all four corners with seeded variations of the current sound.

#include "Widgets.h"

namespace ghost
{
class SpiritBoard final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit SpiritBoard (GhostProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void refresh();

private:
    juce::Rectangle<float> boardArea() const;
    juce::Point<float> cornerCentre (int c) const;
    juce::Point<float> toBoard (float x, float y) const;
    void setPlanchette (juce::Point<float> local);

    GhostProcessor& proc;
    ParamToggle onToggle, spiritToggle;
    juce::TextButton summon { "SUMMON" };
    float shownX = -1, shownY = -1;
    bool dragging = false;
    std::array<bool, 4> shownValid {};
};
} // namespace ghost
