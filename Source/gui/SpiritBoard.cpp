#include "SpiritBoard.h"

namespace ghost
{
SpiritBoard::SpiritBoard (GhostProcessor& p)
    : proc (p), onToggle (p, GL_OUIJA_ON, "BOARD ON"), spiritToggle (p, GL_OUIJA_SPIRIT, "SPIRIT MODE")
{
    addAndMakeVisible (onToggle);
    addAndMakeVisible (spiritToggle);
    addAndMakeVisible (summon);
    onToggle.setTooltip ("Turns morphing on. Uncaptured corners follow the knobs.");
    spiritToggle.setTooltip ("Wanderers 1 and 2 move the planchette by themselves. Grab it to take it back.");
    summon.setTooltip ("One click: fills all four corners with variations of the current sound and turns the board on.");
    summon.onClick = [this]
    {
        proc.summonCorners();
        proc.setParamValue (GL_OUIJA_ON, 1.0f);
        repaint();
    };
    setTooltip ("Click a corner to bind the current sound to it. Right-click a corner to clear it. Drag the planchette to morph.");
}

void SpiritBoard::resized()
{
    auto r = getLocalBounds();
    auto side = r.removeFromRight (128).reduced (8, 4);
    onToggle.setBounds (side.removeFromTop (30));
    side.removeFromTop (8);
    spiritToggle.setBounds (side.removeFromTop (30));
    side.removeFromTop (8);
    summon.setBounds (side.removeFromTop (30));
}

juce::Rectangle<float> SpiritBoard::boardArea() const
{
    auto r = getLocalBounds().withTrimmedRight (128).toFloat().reduced (6.0f);
    const float s = std::min (r.getWidth(), r.getHeight());
    return r.withSizeKeepingCentre (s, s);
}

juce::Point<float> SpiritBoard::cornerCentre (int c) const
{
    const auto b = boardArea().reduced (20.0f);
    return { (c & 1) ? b.getRight() : b.getX(), (c & 2) ? b.getBottom() : b.getY() };
}

juce::Point<float> SpiritBoard::toBoard (float x, float y) const
{
    const auto b = boardArea().reduced (20.0f);
    return { b.getX() + x * b.getWidth(), b.getY() + y * b.getHeight() };
}

void SpiritBoard::paint (juce::Graphics& g)
{
    const auto b = boardArea();
    const bool on = proc.paramValue (GL_OUIJA_ON) >= 0.5f;

    // Board.
    juce::ColourGradient wood (juce::Colour (0xff221a14), b.getCentreX(), b.getCentreY(), juce::Colour (0xff0e0b09), b.getX(), b.getY(), true);
    g.setGradientFill (wood);
    g.fillRoundedRectangle (b, 14.0f);
    g.setColour (juce::Colour (0xff8a7553).withAlpha (0.55f));
    g.drawRoundedRectangle (b.reduced (4.0f), 11.0f, 1.0f);
    g.drawRoundedRectangle (b.reduced (8.0f), 9.0f, 0.6f);

    // Decorative letters along two arcs, numbers along the bottom.
    g.setColour (juce::Colour (0xffc9b48a).withAlpha (0.16f));
    g.setFont (theme::font (11.0f, true));
    const auto c = b.getCentre();
    const juce::String row1 ("ABCDEFGHIJKLM"), row2 ("NOPQRSTUVWXYZ");
    const juce::Point<float> arcCentre (c.x, b.getY() + b.getHeight() * 0.78f);
    for (int i = 0; i < 13; ++i)
    {
        const float a = -1.05f + 2.1f * (float) i / 12.0f;
        const float r1 = b.getWidth() * 0.42f, r2 = b.getWidth() * 0.31f;
        g.drawText (row1.substring (i, i + 1), juce::Rectangle<float> (12, 12).withCentre ({ arcCentre.x + std::sin (a) * r1, arcCentre.y - std::cos (a) * r1 }), juce::Justification::centred);
        g.drawText (row2.substring (i, i + 1), juce::Rectangle<float> (12, 12).withCentre ({ arcCentre.x + std::sin (a) * r2, arcCentre.y - std::cos (a) * r2 }), juce::Justification::centred);
    }
    g.drawText ("1  2  3  4  5  6  7  8  9  0", b.withTrimmedTop (b.getHeight() * 0.72f).withHeight (16.0f), juce::Justification::centred);

    // Morph weights: lines from the planchette to each bound corner.
    auto& f = proc.engine.feed;
    const float px = f.ouijaX.load(), py = f.ouijaY.load();
    const auto pp = toBoard (px, py);
    const float w[4] = { (1 - px) * (1 - py), px * (1 - py), (1 - px) * py, px * py };
    for (int k = 0; k < 4; ++k)
    {
        const auto cc = cornerCentre (k);
        const bool valid = proc.cornerValid (k);
        if (on && valid)
        {
            g.setColour (theme::display::ecto.withAlpha (0.15f + 0.6f * w[k]));
            g.drawLine ({ pp, cc }, 1.0f + 2.0f * w[k]);
        }
        const auto circle = juce::Rectangle<float> (30.0f, 30.0f).withCentre (cc);
        g.setColour (valid ? theme::display::ecto.withAlpha (on ? 0.3f : 0.15f) : theme::display::panelHi);
        g.fillEllipse (circle);
        g.setColour (valid ? theme::display::ecto : juce::Colour (0xff8a7553));
        g.drawEllipse (circle, 1.2f);
        g.setColour (valid ? theme::display::text : theme::display::textDim);
        g.setFont (theme::font (13.0f, true));
        g.drawText (juce::String::charToString ((juce::juce_wchar) ('A' + k)), circle, juce::Justification::centred);
    }

    // Planchette (teardrop with a lens), pointing up.
    juce::Path pl;
    const float s = 26.0f;
    pl.startNewSubPath (pp.x, pp.y - s * 1.05f);
    pl.cubicTo (pp.x + s * 0.95f, pp.y - s * 0.2f, pp.x + s * 0.8f, pp.y + s * 0.85f, pp.x, pp.y + s * 0.85f);
    pl.cubicTo (pp.x - s * 0.8f, pp.y + s * 0.85f, pp.x - s * 0.95f, pp.y - s * 0.2f, pp.x, pp.y - s * 1.05f);
    pl.closeSubPath();
    g.setColour (juce::Colour (0xffd8c9a8).withAlpha (on ? 0.9f : 0.45f));
    g.fillPath (pl);
    g.setColour (juce::Colour (0xff3a2e22));
    g.strokePath (pl, juce::PathStrokeType (1.2f));
    const auto lens = juce::Rectangle<float> (13.0f, 13.0f).withCentre (pp.translated (0.0f, -2.0f));
    g.setColour (juce::Colour (0xff0e0b09));
    g.fillEllipse (lens);
    g.setColour (theme::display::ecto.withAlpha (on ? 0.8f : 0.3f));
    g.drawEllipse (lens, 1.2f);

    // Side panel text.
    auto side = getLocalBounds().removeFromRight (128).reduced (8, 4);
    side.removeFromTop (124);
    g.setColour (theme::textDim);
    g.setFont (theme::font (11.5f));
    g.drawFittedText ("Click a corner to bind the current sound. Right-click to clear. Drag the planchette to morph.",
                      side.removeFromTop (110), juce::Justification::topLeft, 8);
    if (! on)
    {
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (b, 14.0f);
        theme::drawLabel (g, "Board off", b.toNearestInt(), juce::Justification::centred, theme::display::text, 13.0f);
    }
}

void SpiritBoard::refresh()
{
    auto& f = proc.engine.feed;
    const float x = f.ouijaX.load(), y = f.ouijaY.load();
    std::array<bool, 4> valid {};
    for (int k = 0; k < 4; ++k) valid[(size_t) k] = proc.cornerValid (k);
    if (std::abs (x - shownX) > 0.002f || std::abs (y - shownY) > 0.002f || valid != shownValid)
    {
        shownX = x; shownY = y; shownValid = valid;
        repaint (boardArea().toNearestInt().expanded (4));
    }
}

void SpiritBoard::setPlanchette (juce::Point<float> local)
{
    const auto b = boardArea().reduced (20.0f);
    const float x = juce::jlimit (0.0f, 1.0f, (local.x - b.getX()) / b.getWidth());
    const float y = juce::jlimit (0.0f, 1.0f, (local.y - b.getY()) / b.getHeight());
    if (auto* p = proc.state.getParameter (spec (GL_OUIJA_X).id)) p->setValueNotifyingHost (x);
    if (auto* p = proc.state.getParameter (spec (GL_OUIJA_Y).id)) p->setValueNotifyingHost (y);
}

void SpiritBoard::mouseDown (const juce::MouseEvent& e)
{
    for (int k = 0; k < 4; ++k)
        if (e.position.getDistanceFrom (cornerCentre (k)) < 17.0f)
        {
            if (e.mods.isPopupMenu()) proc.clearCorner (k);
            else proc.captureCorner (k);
            repaint();
            return;
        }
    if (! boardArea().contains (e.position) || e.mods.isPopupMenu()) return;
    // Grabbing the planchette takes it back from the spirits.
    if (proc.paramValue (GL_OUIJA_SPIRIT) >= 0.5f) proc.setParamValue (GL_OUIJA_SPIRIT, 0.0f);
    dragging = true;
    if (auto* p = proc.state.getParameter (spec (GL_OUIJA_X).id)) p->beginChangeGesture();
    if (auto* p = proc.state.getParameter (spec (GL_OUIJA_Y).id)) p->beginChangeGesture();
    setPlanchette (e.position);
}

void SpiritBoard::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging) setPlanchette (e.position);
}

void SpiritBoard::mouseUp (const juce::MouseEvent&)
{
    if (! dragging) return;
    dragging = false;
    if (auto* p = proc.state.getParameter (spec (GL_OUIJA_X).id)) p->endChangeGesture();
    if (auto* p = proc.state.getParameter (spec (GL_OUIJA_Y).id)) p->endChangeGesture();
}
} // namespace ghost
