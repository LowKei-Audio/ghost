#include "Widgets.h"

namespace ghost
{
// ---- LookAndFeel ------------------------------------------------------------
GhostLookAndFeel::GhostLookAndFeel()
{
    applyColours();
}

void GhostLookAndFeel::applyColours()
{
    using namespace theme;
    setColourScheme ({ bg, panel, panelHi, line, text, ecto, bg, panelHi, text });
    setColour (juce::PopupMenu::backgroundColourId, panelHi);
    setColour (juce::PopupMenu::textColourId, text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, ecto.withAlpha (0.18f));
    setColour (juce::PopupMenu::highlightedTextColourId, text);
    setColour (juce::PopupMenu::headerTextColourId, ecto);
    setColour (juce::ComboBox::backgroundColourId, panelHi);
    setColour (juce::ComboBox::textColourId, text);
    setColour (juce::ComboBox::outlineColourId, line);
    setColour (juce::ComboBox::arrowColourId, textDim);
    setColour (juce::TextButton::buttonColourId, panelHi);
    setColour (juce::TextButton::buttonOnColourId, ecto.withAlpha (0.22f));
    setColour (juce::TextButton::textColourOffId, textDim);
    setColour (juce::TextButton::textColourOnId, ecto);
    setColour (juce::Slider::textBoxTextColourId, text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::textColourId, text);
    setColour (juce::TextEditor::backgroundColourId, panelHi);
    setColour (juce::TextEditor::textColourId, text);
    setColour (juce::TextEditor::outlineColourId, line);
    setColour (juce::TextEditor::focusedOutlineColourId, ecto);
    setColour (juce::AlertWindow::backgroundColourId, panel);
    setColour (juce::AlertWindow::textColourId, text);
    setColour (juce::TooltipWindow::backgroundColourId, panelHi);
    setColour (juce::TooltipWindow::textColourId, text);
}

void GhostLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                         float start, float end, juce::Slider& s)
{
    using namespace theme;
    const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (6.0f);
    const float radius = std::min (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const float angle = start + pos * (end - start);
    const bool bipolar = (bool) s.getProperties().getWithDefault ("bipolar", false);
    const auto accent = juce::Colour ((juce::uint32) (juce::int64) s.getProperties().getWithDefault ("accent", (juce::int64) ecto.getARGB()));

    // Body.
    g.setColour (panelHi);
    g.fillEllipse (juce::Rectangle<float> (radius * 1.5f, radius * 1.5f).withCentre (c));
    g.setColour (line);
    g.drawEllipse (juce::Rectangle<float> (radius * 1.5f, radius * 1.5f).withCentre (c), 1.0f);

    // Track and value arcs.
    const float arcR = radius * 0.92f;
    juce::Path track;
    track.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, start, end, true);
    g.setColour (theme::isDark ? line.brighter (0.15f) : line.darker (0.25f)); // visible on both palettes
    g.strokePath (track, juce::PathStrokeType (2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    juce::Path value;
    const float from = bipolar ? (start + end) * 0.5f : start;
    value.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, std::min (from, angle), std::max (from, angle), true);
    g.setColour (s.isEnabled() ? accent : textDim);
    g.strokePath (value, juce::PathStrokeType (2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Pointer.
    const juce::Point<float> tip (c.x + std::sin (angle) * radius * 0.62f, c.y - std::cos (angle) * radius * 0.62f);
    const juce::Point<float> base (c.x + std::sin (angle) * radius * 0.2f, c.y - std::cos (angle) * radius * 0.2f);
    g.setColour (text);
    g.drawLine ({ base, tip }, 2.0f);
}

void GhostLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                         juce::Slider::SliderStyle, juce::Slider& s)
{
    using namespace theme;
    const auto r = juce::Rectangle<float> ((float) x, (float) y + (float) h * 0.5f - 2.0f, (float) w, 4.0f);
    g.setColour (line);
    g.fillRoundedRectangle (r, 2.0f);
    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
    const float zero = bipolar ? r.getCentreX() : r.getX();
    g.setColour (ecto);
    g.fillRoundedRectangle (juce::Rectangle<float> (std::min (zero, pos), r.getY(), std::abs (pos - zero), r.getHeight()), 2.0f);
    g.setColour (text);
    g.fillEllipse (juce::Rectangle<float> (10.0f, 10.0f).withCentre ({ pos, r.getCentreY() }));
}

void GhostLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    using namespace theme;
    const auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    g.setColour (box.isMouseOver (true) ? panelHi.brighter (0.06f) : panelHi);
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (line);
    g.drawRoundedRectangle (r, 5.0f, 1.0f);
    juce::Path arrow;
    const float ax = (float) w - 13.0f, ay = (float) h * 0.5f;
    arrow.addTriangle (ax - 4, ay - 2, ax + 4, ay - 2, ax, ay + 3);
    g.setColour (textDim);
    g.fillPath (arrow);
}

void GhostLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (6, 0, box.getWidth() - 24, box.getHeight());
    label.setFont (getComboBoxFont (box));
}

void GhostLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    using namespace theme;
    const auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    const auto accent = juce::Colour ((juce::uint32) (juce::int64) b.getProperties().getWithDefault ("accent", (juce::int64) ecto.getARGB()));
    g.setColour (on ? accent.withAlpha (down ? 0.32f : 0.2f) : (over ? panelHi.brighter (0.08f) : panelHi));
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (on ? accent.withAlpha (0.8f) : line);
    g.drawRoundedRectangle (r, 5.0f, 1.0f);
    b.setColour (juce::TextButton::textColourOnId, accent);
}

void GhostLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (theme::panelHi);
    g.setColour (theme::line);
    g.drawRect (0, 0, w, h, 1);
}

void GhostLookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& text, int w, int h)
{
    g.setColour (theme::panelHi);
    g.fillRoundedRectangle (0, 0, (float) w, (float) h, 6.0f);
    g.setColour (theme::ecto.withAlpha (0.5f));
    g.drawRoundedRectangle (0.5f, 0.5f, (float) w - 1, (float) h - 1, 6.0f, 1.0f);
    g.setColour (theme::text);
    g.setFont (theme::font (13.0f));
    g.drawFittedText (text, 10, 6, w - 20, h - 12, juce::Justification::centredLeft, 4);
}

juce::Rectangle<int> GhostLookAndFeel::getTooltipBounds (const juce::String& text, juce::Point<int> pos, juce::Rectangle<int> area)
{
    const int w = juce::jlimit (120, 320, juce::GlyphArrangement::getStringWidthInt (theme::font (13.0f), text) + 24);
    const int lines = juce::jmax (1, juce::GlyphArrangement::getStringWidthInt (theme::font (13.0f), text) / (w - 20) + 1);
    const int h = 12 + lines * 17;
    return juce::Rectangle<int> (pos.x + 12, pos.y + 16, w, h).constrainedWithin (area);
}

// ---- MIDI learn menu items ----------------------------------------------------
void addMidiLearnItems (juce::PopupMenu& m, GhostProcessor& proc, int pid)
{
    const int index = proc.paramIndex (pid);
    if (index < 0) return;
    auto& learn = proc.midiLearn;
    if (learn.learningParam() == index)
        m.addItem ("Cancel MIDI Learn", [&learn] { learn.cancelLearning(); });
    else
        m.addItem ("MIDI Learn (move a hardware control next)", [&learn, index] { learn.startLearning (index); });
    if (const int cc = learn.ccForParam (index); cc >= 0)
        m.addItem ("Forget MIDI CC " + juce::String (cc), [&learn, index] { learn.clearParam (index); });
}

// ---- ParamKnob ------------------------------------------------------------
ParamKnob::ParamKnob (GhostProcessor& p, int pid, const juce::String& l, bool lg)
    : proc (p), paramId (pid), large (lg), label (l.isNotEmpty() ? l : juce::String (spec (pid).name))
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setPopupDisplayEnabled (false, false, nullptr);
    slider.setMouseDragSensitivity (220);
    const auto& sp = spec (pid);
    slider.getProperties().set ("bipolar", sp.min < 0 && sp.max > 0);
    slider.getProperties().set ("accent", (juce::int64) (sp.module > 0 ? theme::familyColour (sp.module) : theme::ecto).getARGB());
    if (pid == GL_MANIFEST) slider.getProperties().set ("accent", (juce::int64) theme::manifest.getARGB());
    slider.onRightClick = [this] { showMenu(); };
    slider.onDragStart = slider.onDragEnd = slider.onValueChange = [this] { repaint(); };
    addAndMakeVisible (slider);
    attachment = std::make_unique<APVTS::SliderAttachment> (proc.state, sp.id, slider);
    if (auto* param = proc.state.getParameter (sp.id))
        slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
    setTooltip (juce::String (sp.module > 0 ? juce::String (moduleInfo (sp.module).name) + " " : juce::String()) + sp.name
                + (isModDestination (pid) ? ". Drag a mod source here, or right-click for options." : "."));
}

ParamKnob::~ParamKnob() = default;

void ParamKnob::resized()
{
    auto r = getLocalBounds();
    r.removeFromBottom (large ? 30 : 26);
    slider.setBounds (r);
}

void ParamKnob::paint (juce::Graphics& g)
{
    auto r = getLocalBounds();
    auto text = r.removeFromBottom (large ? 30 : 26);
    const bool active = slider.isMouseButtonDown() || slider.isMouseOver();
    if (shownLearning)
    {
        // Waiting for a hardware control: move one to map it.
        g.setColour (theme::ecto);
        g.setFont (theme::font (large ? 13.0f : 11.5f, true));
        g.drawText ("Move a MIDI control", text.removeFromTop (large ? 16 : 14), juce::Justification::centred, true);
        g.setColour (theme::ecto.withAlpha (0.10f));
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);
        return;
    }
    g.setColour (active ? theme::text : theme::textDim);
    g.setFont (theme::font (large ? 13.0f : 11.5f, true));
    g.drawText (active ? formatValue (paramId, (float) slider.getValue()) : label,
                text.removeFromTop (large ? 16 : 14), juce::Justification::centred, true);
    if (dropHover)
    {
        g.setColour (theme::ecto.withAlpha (0.12f));
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);
    }
}

void ParamKnob::paintOverChildren (juce::Graphics& g)
{
    if (! isModDestination (paramId)) return;
    const auto sb = slider.getBounds().toFloat().reduced (6.0f);
    const float radius = std::min (sb.getWidth(), sb.getHeight()) * 0.5f;
    const auto c = sb.getCentre();
    const auto rp = slider.getRotaryParameters();
    auto angleFor = [&rp] (float n) { return rp.startAngleRadians + juce::jlimit (0.0f, 1.0f, n) * (rp.endAngleRadians - rp.startAngleRadians); };
    const float base = proc.state.getParameter (spec (paramId).id)->getValue();

    // Route depth bands, one ring per route, in the source colour.
    float ringR = radius + 3.5f;
    for (int r : shownRoutes)
    {
        const int src = (int) proc.paramValue (routePid (r, 0));
        const float amt = proc.paramValue (routePid (r, 2));
        const bool bi = proc.paramValue (routePid (r, 3)) >= 0.5f;
        const float lo = bi ? base - std::abs (amt) : std::min (base, base + amt);
        const float hi = bi ? base + std::abs (amt) : std::max (base, base + amt);
        juce::Path band;
        band.addCentredArc (c.x, c.y, ringR, ringR, 0.0f, angleFor (lo), angleFor (hi), true);
        g.setColour (theme::sourceColour (src).withAlpha (0.75f));
        g.strokePath (band, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        ringR += 3.0f;
    }
    // Live position: where the knob actually is right now.
    if (shownEff >= 0.0f && std::abs (shownEff - base) > 0.003f)
    {
        const float a = angleFor (shownEff);
        const juce::Point<float> p (c.x + std::sin (a) * (radius * 0.92f), c.y - std::cos (a) * (radius * 0.92f));
        g.setColour (theme::text);
        g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre (p));
    }
}

void ParamKnob::refresh()
{
    const float eff = proc.engine.feed.effNorm[(size_t) paramId].load (std::memory_order_relaxed);
    const auto routes = proc.routesFor (paramId);
    const bool learning = proc.midiLearn.learningParam() == proc.paramIndex (paramId);
    if (std::abs (eff - shownEff) > 0.002f || routes != shownRoutes || learning != shownLearning)
    {
        shownEff = eff;
        shownRoutes = routes;
        shownLearning = learning;
        repaint();
    }
}

bool ParamKnob::isInterestedInDragSource (const SourceDetails& d)
{
    return isModDestination (paramId) && d.description.toString().startsWith ("ghostsrc:");
}

void ParamKnob::itemDropped (const SourceDetails& d)
{
    dropHover = false;
    const int src = d.description.toString().fromFirstOccurrenceOf ("ghostsrc:", false, false).getIntValue();
    proc.addModRoute (src, paramId);
    repaint();
}

void ParamKnob::showMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader (spec (paramId).name);
    m.addItem ("Reset to default", [this]
    {
        if (auto* p = proc.state.getParameter (spec (paramId).id))
        { p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture(); }
    });
    if (isModDestination (paramId))
    {
        juce::PopupMenu add;
        const auto names = modSourceNames();
        for (int s = 1; s < MS_Count; ++s)
            add.addItem (names[s], [this, s] { proc.addModRoute (s, paramId); });
        m.addSubMenu ("Modulate with", add);
        const auto routes = proc.routesFor (paramId);
        for (int r : routes)
        {
            const int src = (int) proc.paramValue (routePid (r, 0));
            m.addItem ("Remove " + modSourceNames()[src] + " (route " + juce::String (r + 1) + ")", [this, r]
            {
                proc.setParamValue (routePid (r, 0), 0); proc.setParamValue (routePid (r, 1), 0); proc.setParamValue (routePid (r, 2), 0);
            });
        }
        if (routes.size() > 1)
            m.addItem ("Remove all modulation", [this] { proc.removeModRoutesFor (paramId); });
    }
    m.addSeparator();
    addMidiLearnItems (m, proc, paramId);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
}

// ---- ParamCombo -------------------------------------------------------------
ParamCombo::ParamCombo (GhostProcessor& p, int pid, const juce::String& l)
    : label (l.isNotEmpty() ? l : juce::String (spec (pid).name))
{
    box.addItemList (choicesFor (pid), 1);
    addAndMakeVisible (box);
    attachment = std::make_unique<APVTS::ComboBoxAttachment> (p.state, spec (pid).id, box);
}

void ParamCombo::resized()
{
    auto r = getLocalBounds();
    if (label == "-") { box.setBounds (r); return; }   // box only: the panel draws its own caption
    r.removeFromTop (15);
    box.setBounds (r.removeFromTop (std::min (26, std::max (18, r.getHeight()))));
}

void ParamCombo::paint (juce::Graphics& g)
{
    if (label == "-") return;
    theme::drawLabel (g, label, getLocalBounds().removeFromTop (14));
}

// ---- ParamToggle ------------------------------------------------------------
ParamToggle::ParamToggle (GhostProcessor& p, int pid, const juce::String& t)
    : juce::TextButton (t.isNotEmpty() ? t : juce::String (spec (pid).name).toUpperCase()), proc (p), paramId (pid)
{
    setClickingTogglesState (true);
    attachment = std::make_unique<APVTS::ButtonAttachment> (p.state, spec (pid).id, *this);
}

void ParamToggle::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        // Right-click: MIDI learn instead of toggling.
        juce::PopupMenu m;
        m.addSectionHeader (spec (paramId).name);
        addMidiLearnItems (m, proc, paramId);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
        return;
    }
    TextButton::mouseDown (e);
}

void ParamToggle::mouseUp (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu()) TextButton::mouseUp (e);
}

// ---- HoldPad ----------------------------------------------------------------
HoldPad::HoldPad (GhostProcessor& p, int pid, const juce::String& t, const juce::String& h, juce::Colour c)
    : proc (p), paramId (pid), title (t), hint (h), colour (c)
{
    setTooltip (title + ": " + hint + " Right-click to latch. MIDI note " + juce::String (36 + pid - FX_BANISH)
                + " (" + juce::MidiMessage::getMidiNoteName (36 + pid - FX_BANISH, true, true, 3) + ") plays it too.");
}

void HoldPad::set (bool on)
{
    if (auto* param = proc.state.getParameter (spec (paramId).id))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost (on ? 1.0f : 0.0f);
        param->endChangeGesture();
    }
}

void HoldPad::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { latched = ! latched; set (latched); return; }
    latched = false;
    set (true);
}

void HoldPad::mouseUp (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu() && ! latched) set (false);
}

bool HoldPad::isOn() const
{
    // FX_BANISH..FX_REWIND are in the same order as the engine's MIDI pads.
    const int pad = paramId - FX_BANISH;
    const bool midi = juce::isPositiveAndBelow (pad, (int) Engine::kNumMidiPads)
                   && proc.engine.midiPads[(size_t) pad].load (std::memory_order_relaxed);
    return midi || proc.paramValue (paramId) >= 0.5f;
}

void HoldPad::refresh()
{
    const bool on = isOn();
    if (on != shown) { shown = on; repaint(); }
}

void HoldPad::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (2.0f);
    const bool on = isOn();
    if (on)
    {
        g.setColour (colour.withAlpha (0.18f));
        g.fillRoundedRectangle (r.expanded (2.0f), 9.0f);
    }
    g.setColour (on ? colour.withAlpha (0.28f) : theme::panelHi);
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (on ? colour : theme::line);
    g.drawRoundedRectangle (r, 8.0f, on ? 1.5f : 1.0f);
    g.setColour (on ? colour : theme::text);
    g.setFont (theme::font (12.5f, true));
    g.drawFittedText (title.toUpperCase(), r.removeFromTop (r.getHeight() * 0.58f).toNearestInt().reduced (4, 0),
                      juce::Justification::centredBottom, 1, 0.75f);
    g.setColour (theme::textDim);
    g.setFont (theme::font (10.5f));
    g.drawText (latched ? "LATCHED" : "HOLD", r.toNearestInt(), juce::Justification::centredTop);
}

// ---- ModChip ------------------------------------------------------------------
ModChip::ModChip (GhostProcessor& p, int s) : source (s), proc (p)
{
    setTooltip (modSourceNames()[s] + ". Drag onto any knob to modulate it.");
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
}

float ModChip::liveValue() const
{
    auto& f = proc.engine.feed;
    switch (source)
    {
        case MS_W1: case MS_W2: case MS_W3: case MS_W4: return f.wander[(size_t) (source - MS_W1)].load();
        case MS_EVP: return f.evp.load();
        case MS_EVPInv: return 1.0f - f.evp.load();
        case MS_Spectral: return f.spectral.load();
        case MS_Silence: return f.silence.load();
        case MS_Transient: return f.transientPulse.load();
        case MS_Manifest: return f.manifest.load();
        case MS_OuijaX: return f.ouijaX.load();
        case MS_OuijaY: return f.ouijaY.load();
        case MS_Ritual: return f.ritual.load();
        case MS_Ritual2: return f.ritual2.load();
        case MS_Lows: case MS_Mids: case MS_Highs: return f.bandSources[(size_t) (source - MS_Lows)].load();
        case MS_Note: case MS_Velocity: case MS_ModWheel: case MS_PitchBend: return f.midiSources[(size_t) (source - MS_Note)].load();
        default:
            if (source >= MS_Slot1 && source <= MS_Slot8) return f.slotLevel[(size_t) (source - MS_Slot1)].load();
            return 0.0f;
    }
}

void ModChip::refresh()
{
    const float v = liveValue();
    if (std::abs (v - shown) > 0.004f) { shown = v; repaint(); }
}

void ModChip::paint (juce::Graphics& g)
{
    const auto c = theme::sourceColour (source);
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (hover ? theme::panelHi.brighter (0.08f) : theme::panelHi);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (c.withAlpha (0.25f));
    g.fillRoundedRectangle (r.withWidth (r.getWidth() * juce::jlimit (0.0f, 1.0f, shown)), 6.0f);
    g.setColour (c.withAlpha (hover ? 1.0f : 0.7f));
    g.drawRoundedRectangle (r, 6.0f, 1.0f);
    g.setColour (theme::text);
    g.setFont (theme::font (11.5f, true));
    g.drawText (modSourceShortName (source), r.toNearestInt(), juce::Justification::centred);
}

void ModChip::mouseDrag (const juce::MouseEvent& e)
{
    if (e.getDistanceFromDragStart() < 4) return;
    if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor (this))
        if (! container->isDragAndDropActive())
        {
            juce::Image img (juce::Image::ARGB, getWidth(), getHeight(), true);
            juce::Graphics g (img);
            paint (g);
            container->startDragging ("ghostsrc:" + juce::String (source), this, juce::ScaledImage (img));
        }
}

// ---- Meter --------------------------------------------------------------------
void Meter::setLevel (float linear)
{
    const float v = std::pow (juce::jlimit (0.0f, 1.0f, linear), 0.5f); // sqrt: a rough dB-like feel
    hold = std::max (v, hold * 0.95f);
    if (std::abs (v - level) > 0.005f || hold > 0.001f) { level = v; repaint(); }
}

void Meter::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (theme::panelHi);
    g.fillRoundedRectangle (r, 2.0f);
    const float h = r.getHeight() * level;
    g.setColour (level > 0.95f ? theme::danger : theme::ecto.withAlpha (0.85f));
    g.fillRoundedRectangle (r.withTop (r.getBottom() - h), 2.0f);
    g.setColour (theme::text.withAlpha (0.6f));
    g.fillRect (r.withTop (r.getBottom() - r.getHeight() * hold).withHeight (1.0f));
}
} // namespace ghost
