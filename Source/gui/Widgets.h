#pragma once
// Reusable controls bound to Ghost parameters.

#include "Theme.h"
#include "../PluginProcessor.h"

namespace ghost
{
using APVTS = juce::AudioProcessorValueTreeState;

class GhostLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    GhostLookAndFeel();
    /** (Re)applies the current theme palette to JUCE's colour ids. */
    void applyColours();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float min, float max,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return theme::font (12.5f); }
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return theme::font (12.0f, true); }
    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
    juce::Font getPopupMenuFont() override { return theme::font (13.5f); }
    void drawTooltip (juce::Graphics&, const juce::String&, int w, int h) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
};

/** Adds "MIDI Learn" / "Forget MIDI CC n" items for a parameter to a menu. */
void addMidiLearnItems (juce::PopupMenu& m, GhostProcessor& proc, int pid);

/** Slider that reports right-clicks instead of handling them. */
class KnobSlider final : public juce::Slider
{
public:
    std::function<void()> onRightClick;
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) { if (onRightClick) onRightClick(); return; }
        Slider::mouseDown (e);
    }
    void mouseUp (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu()) Slider::mouseUp (e); }
    void mouseDrag (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu()) Slider::mouseDrag (e); }
};

/** Rotary knob with a name, live value, and a modulation ring showing where the
    mod matrix and the Spirit Board are moving it right now. Mod sources can be
    dragged onto it; right-click offers reset and modulation options. */
class ParamKnob final : public juce::Component,
                        public juce::DragAndDropTarget,
                        public juce::SettableTooltipClient
{
public:
    ParamKnob (GhostProcessor& p, int pid, const juce::String& label = {}, bool large = false);
    ~ParamKnob() override;
    void resized() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    /** Called by the editor's frame timer. */
    void refresh();
    int pid() const { return paramId; }

    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragEnter (const SourceDetails&) override { dropHover = true; repaint(); }
    void itemDragExit (const SourceDetails&) override  { dropHover = false; repaint(); }
    void itemDropped (const SourceDetails&) override;

private:
    void showMenu();
    GhostProcessor& proc;
    const int paramId;
    const bool large;
    juce::String label;
    KnobSlider slider;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
    float shownEff = -1.0f;
    juce::Array<int> shownRoutes;
    bool dropHover = false;
    bool shownLearning = false;
};

/** Labelled combo box for a choice parameter. */
class ParamCombo final : public juce::Component
{
public:
    /** label "-" shows the box alone, filling the component. */
    ParamCombo (GhostProcessor& p, int pid, const juce::String& label = {});
    void resized() override;
    void paint (juce::Graphics&) override;
    juce::ComboBox box;
private:
    juce::String label;
    std::unique_ptr<APVTS::ComboBoxAttachment> attachment;
};

/** Toggle button for a bool parameter. Right-click offers MIDI learn. */
class ParamToggle final : public juce::TextButton
{
public:
    ParamToggle (GhostProcessor& p, int pid, const juce::String& text = {});
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    GhostProcessor& proc;
    const int paramId;
    std::unique_ptr<APVTS::ButtonAttachment> attachment;
};

/** Momentary pad: hold to engage, release to let go. Right-click latches it.
    It also lights while its MIDI note (36-40) is held. */
class HoldPad final : public juce::Component, public juce::SettableTooltipClient
{
public:
    HoldPad (GhostProcessor& p, int pid, const juce::String& title, const juce::String& hint, juce::Colour colour);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void refresh();
private:
    void set (bool on);
    GhostProcessor& proc;
    const int paramId;
    bool isOn() const;
    juce::String title, hint;
    juce::Colour colour;
    bool latched = false, shown = false;
};

/** Draggable modulation source chip with a live value bar. */
class ModChip final : public juce::Component, public juce::SettableTooltipClient
{
public:
    ModChip (GhostProcessor& p, int source);
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { hover = false; repaint(); }
    void refresh();
    const int source;
private:
    float liveValue() const;
    GhostProcessor& proc;
    float shown = -1.0f;
    bool hover = false;
};

/** Simple level meter (0..1 linear amplitude). */
class Meter final : public juce::Component
{
public:
    void setLevel (float linear);
    void paint (juce::Graphics&) override;
private:
    float level = 0, hold = 0;
};
} // namespace ghost
