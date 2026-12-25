#include "Panels.h"

namespace ghost
{
// =============================================================================
// HauntPanel
// =============================================================================
HauntPanel::HauntPanel (GhostProcessor& p) : proc (p), detect (p, GL_DETECT, "-")
{
    detect.box.setTooltip ("Detect from: Input (this track) or Key (the sidechain input). With Key, Silence, EVP, "
                           "the spectral trigger and Hit follow another track, and so do Afterlife, Haunt Silence and Revenant. "
                           "Route a track into Ghost's Key input in your DAW.");
    addAndMakeVisible (detect);
    for (int s : { MS_W1, MS_W2, MS_W3, MS_W4, MS_EVP, MS_EVPInv, MS_Spectral,
                   MS_Silence, MS_Transient, MS_Manifest, MS_Lows, MS_Mids, MS_Highs,   // 1.6: the bands
                   MS_Note, MS_Velocity, MS_ModWheel, MS_PitchBend })                   // 1.7: MIDI in
        addAndMakeVisible (chips.add (new ModChip (p, s)));
    for (int w = 0; w < kNumWanderers; ++w)
    {
        auto* b = wanderTabs.add (new juce::TextButton ("W" + juce::String (w + 1)));
        b->setRadioGroupId (0x5A17);
        b->setClickingTogglesState (true);
        b->getProperties().set ("accent", (juce::int64) theme::sourceColour (MS_W1 + w).getARGB());
        b->onClick = [this, w] { showWanderer (w); };
        addAndMakeVisible (b);
    }
    const std::pair<int, const char*> src[] = { { HA_EVP_ATTACK, "Attack" }, { HA_EVP_RELEASE, "Release" },
                                                { HA_SPEC_LOW, "Low" }, { HA_SPEC_HIGH, "High" },
                                                { HA_PRES_THRESH, "Threshold" }, { HA_PRES_RELEASE, "Hold" } };
    for (auto& [pid, name] : src)
        addAndMakeVisible (sourceKnobs.add (new ParamKnob (p, pid, name)));
    wanderTabs[0]->setToggleState (true, juce::dontSendNotification);
    showWanderer (0);
}

void HauntPanel::showWanderer (int w)
{
    selected = w;
    wanderKnobs.clear();
    const char* names[] = { "Speed", "Min", "Max", "Nerve" };
    for (int f = 0; f < 4; ++f)
        addAndMakeVisible (wanderKnobs.add (new ParamKnob (proc, wandererPid (w, f), names[f])));
    // 1.8: Sync: Off (Speed in Hz) or a beat division (one new place each).
    wanderSync = std::make_unique<ParamCombo> (proc, wandererSyncPid (w), "-");
    wanderSync->box.setTooltip ("Sync: Off follows Speed (Hz). A note value moves the Wanderer to a new place on every one, "
                                "in time with your project (Speed is then ignored).");
    addAndMakeVisible (*wanderSync);
    history.fill (0.0f);
    resized();
    repaint();
}

void HauntPanel::resized()
{
    auto r = getLocalBounds().reduced (10, 6);
    r.removeFromTop (18);
    // Three rows: seven, six (1.6: the bands) and four (1.7: MIDI in).
    for (int row = 0, first = 0; row < 3; ++row)
    {
        const int count = row == 0 ? 7 : (row == 1 ? 6 : chips.size() - 13);
        auto line = r.removeFromTop (kChipRow);
        if (row == 2) line = line.withSizeKeepingCentre (line.getWidth() * 4 / 7, line.getHeight());   // chip-sized, centred
        for (int i = 0; i < count; ++i)
            chips[first + i]->setBounds (line.removeFromLeft (line.getWidth() / (count - i)).reduced (3, 1));
        first += count;
        r.removeFromTop (3);
    }
    r.removeFromTop (kChipGap);
    auto wander = r.removeFromTop (kWanderH);
    auto tabs = wander.removeFromTop (24);
    detect.setBounds (tabs.removeFromRight (92).reduced (0, 1));
    tabs.removeFromRight (52);   // "DETECT" caption (painted)
    tabs.removeFromLeft (90);
    for (auto* b : wanderTabs) b->setBounds (tabs.removeFromLeft (44).reduced (2, 0));
    {
        auto scopeCol = wander.removeFromLeft (156);   // the scope (painted), and Sync under it (1.8)
        if (wanderSync != nullptr) wanderSync->setBounds (scopeCol.removeFromBottom (26).reduced (2, 1));
    }
    const int ww = wander.getWidth() / 4;
    for (auto* k : wanderKnobs) k->setBounds (wander.removeFromLeft (ww));
    r.removeFromTop (16);
    auto bottom = r.removeFromTop (92);
    const int kw = bottom.getWidth() / std::max (1, sourceKnobs.size());
    for (auto* k : sourceKnobs) k->setBounds (bottom.removeFromLeft (kw));
}

void HauntPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().reduced (10, 6);
    theme::drawLabel (g, "Sources: drag one onto any knob", r.removeFromTop (16));
    r.removeFromTop (kChipsTotal - 16);
    auto w = r.removeFromTop (kWanderH);
    theme::drawLabel (g, "Wanderers", w.removeFromTop (24));
    // Scope of the selected Wanderer's recent motion.
    auto scope = w.removeFromLeft (150).withTrimmedBottom (26).reduced (2, 4).toFloat();   // 1.8: Sync sits below
    g.setColour (theme::panelHi);
    g.fillRoundedRectangle (scope, 5.0f);
    juce::Path path;
    for (int i = 0; i < (int) history.size(); ++i)
    {
        const float v = history[(size_t) ((historyPos + i) % (int) history.size())];
        const juce::Point<float> pt (scope.getX() + scope.getWidth() * (float) i / (float) (history.size() - 1),
                                     scope.getBottom() - 4.0f - v * (scope.getHeight() - 8.0f));
        if (i == 0) path.startNewSubPath (pt); else path.lineTo (pt);
    }
    g.setColour (theme::sourceColour (MS_W1 + selected));
    g.strokePath (path, juce::PathStrokeType (1.5f));
    r.removeFromTop (2);
    auto labels = r.removeFromTop (14);
    const int third = labels.getWidth() / 3;
    theme::drawLabel (g, "EVP follower", labels.removeFromLeft (third), juce::Justification::centred);
    theme::drawLabel (g, "Spectral trigger", labels.removeFromLeft (third), juce::Justification::centred);
    theme::drawLabel (g, "Silence", labels, juce::Justification::centred);

    // 1.2: what the detectors listen to.
    {
        auto c = getLocalBounds().reduced (10, 6).withTrimmedTop (kChipsTotal).removeFromTop (24);   // the Wanderer tabs row (see resized)
        c = c.withTrimmedRight (92 + 6).removeFromRight (46);
        theme::drawLabel (g, "Detect", c, juce::Justification::centredRight);
        juce::String text;
        juce::Colour colour = theme::textDim;
        switch (shownKeyState)
        {
            case 1:  text = shownKeyDb > -60 ? "Detecting from the Key: " + juce::String (shownKeyDb) + " dB" : juce::String ("Detecting from the Key: silent");
                     colour = theme::sourceColour (MS_Silence); break;
            case 2:  text = "No Key routed: detecting from the input"; colour = theme::manifest; break;
            default: text = "Detecting from the input"; break;
        }
        g.setColour (colour);
        g.setFont (theme::font (11.0f));
        g.drawText (text, getLocalBounds().reduced (10, 6).removeFromBottom (16), juce::Justification::centred);
    }
}

void HauntPanel::refresh()
{
    for (auto* c : chips) c->refresh();
    for (auto* k : wanderKnobs) k->refresh();
    for (auto* k : sourceKnobs) k->refresh();
    const int ks = proc.engine.feed.keyState.load();
    const int kdb = (int) std::lround (dsp::gainToDb (proc.engine.feed.keyLevel.load()) / 3.0) * 3;   // 3 dB steps: no flicker
    if (ks != shownKeyState || (ks == 1 && kdb != shownKeyDb))
    {
        shownKeyState = ks; shownKeyDb = kdb;
        repaint (getLocalBounds().reduced (10, 6).removeFromBottom (16));
    }
    history[(size_t) historyPos] = proc.engine.feed.wander[(size_t) selected].load();
    historyPos = (historyPos + 1) % (int) history.size();
    repaint (getLocalBounds().reduced (10, 6).withTrimmedTop (16 + 72 + 24).withHeight (100).withWidth (150));
}

// =============================================================================
// MatrixPanel
// =============================================================================
MatrixPanel::MatrixPanel (GhostProcessor& p) : proc (p)
{
    for (int r = 0; r < kNumRoutes; ++r)
    {
        auto& row = rows[(size_t) r];
        row.source = std::make_unique<juce::ComboBox>();
        row.source->addItemList (modSourceNames(), 1);
        addAndMakeVisible (*row.source);
        row.sourceAtt = std::make_unique<APVTS::ComboBoxAttachment> (p.state, spec (routePid (r, 0)).id, *row.source);
        row.target = std::make_unique<juce::TextButton>();
        row.target->onClick = [this, r] { chooseTarget (r); };
        addAndMakeVisible (*row.target);
        row.depth = std::make_unique<juce::Slider> (juce::Slider::LinearHorizontal, juce::Slider::NoTextBox);
        row.depth->setDoubleClickReturnValue (true, 0.0);
        addAndMakeVisible (*row.depth);
        row.depthAtt = std::make_unique<APVTS::SliderAttachment> (p.state, spec (routePid (r, 2)).id, *row.depth);
        row.bipolar = std::make_unique<ParamToggle> (p, routePid (r, 3), "BI");
        row.bipolar->setTooltip ("Bipolar: the source swings the target both ways around its knob value.");
        addAndMakeVisible (*row.bipolar);
        row.clear = std::make_unique<juce::TextButton> ("X");
        row.clear->setTooltip ("Clear this route");
        row.clear->onClick = [this, r]
        {
            proc.setParamValue (routePid (r, 0), 0); proc.setParamValue (routePid (r, 1), 0);
            proc.setParamValue (routePid (r, 2), 0); proc.setParamValue (routePid (r, 3), 0);
        };
        addAndMakeVisible (*row.clear);
    }
}

void MatrixPanel::chooseTarget (int route)
{
    // Grouped menu: global, haunt, then one submenu per module.
    juce::PopupMenu m;
    const auto& dests = modDestinations();
    const auto names = choicesFor (M1_DST);
    m.addItem ("None", [this, route] { proc.setParamValue (routePid (route, 1), 0.0f); });
    juce::PopupMenu global, haunt;
    std::array<juce::PopupMenu, MT_Count> perModule;
    for (size_t i = 1; i < dests.size(); ++i)
    {
        const int pid = dests[i];
        const int m2 = spec (pid).module;
        auto action = [this, route, i] { proc.setParamValue (routePid (route, 1), (float) i); };
        if (m2 > 0) perModule[(size_t) m2].addItem (spec (pid).name, action);
        else if (pid >= W1_RATE && pid <= W4_NERVE) haunt.addItem (spec (pid).name, action);
        else global.addItem (spec (pid).name, action);
    }
    m.addSubMenu ("Global", global);
    m.addSubMenu ("Wanderers", haunt);
    m.addSeparator();
    m.addSectionHeader ("Spirit");
    for (int t : moduleMenuOrder())
    {
        if (t == MT_Shroud) m.addSectionHeader ("Body");
        m.addSubMenu (moduleInfo (t).name, perModule[(size_t) t]);
    }
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (rows[(size_t) route].target.get()));
}

void MatrixPanel::resized()
{
    auto r = getLocalBounds().reduced (10, 6);
    r.removeFromTop (22);
    for (auto& row : rows)
    {
        auto line = r.removeFromTop (38).reduced (0, 5);
        line.removeFromLeft (18);
        row.source->setBounds (line.removeFromLeft (96));
        line.removeFromLeft (6);
        row.target->setBounds (line.removeFromLeft (124));
        line.removeFromLeft (8);
        row.clear->setBounds (line.removeFromRight (24));
        line.removeFromRight (4);
        row.bipolar->setBounds (line.removeFromRight (30));
        line.removeFromRight (6);
        row.depth->setBounds (line);
    }
}

void MatrixPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().reduced (10, 6);
    auto head = r.removeFromTop (22);
    head.removeFromLeft (18);
    theme::drawLabel (g, "Source", head.removeFromLeft (102));
    theme::drawLabel (g, "Target", head.removeFromLeft (132));
    theme::drawLabel (g, "Depth", head);
    for (int i = 0; i < kNumRoutes; ++i)
    {
        auto line = r.removeFromTop (38);
        const int src = (int) proc.paramValue (routePid (i, 0));
        g.setColour (src > 0 ? theme::sourceColour (src) : theme::textDim);
        g.setFont (theme::font (12.0f, true));
        g.drawText (juce::String (i + 1), line.removeFromLeft (16), juce::Justification::centred);
    }
}

void MatrixPanel::refresh()
{
    const auto names = choicesFor (M1_DST);
    for (int r = 0; r < kNumRoutes; ++r)
    {
        auto& row = rows[(size_t) r];
        const int idx = (int) proc.paramValue (routePid (r, 1));
        if (idx != row.shownTarget)
        {
            row.shownTarget = idx;
            row.target->setButtonText (idx > 0 ? names[idx] : juce::String ("Choose target"));
            repaint();
        }
    }
}

// =============================================================================
// SpectralPaintView (1.5)
// =============================================================================
SpectralPaintView::SpectralPaintView (GhostProcessor& p) : proc (p)
{
    setTooltip ("Spectral Paint: drag across the bands to choose where Ectoplasm freezes and smears (top: fully, bottom: not at all). "
                "The live input shows behind. Double-click a band to reset it.");
    reset.setTooltip ("Paint every band back to 100% (Ectoplasm everywhere).");
    invert.setTooltip ("Swap painted and unpainted bands.");
    reset.onClick = [this] { for (int b = 0; b < kPaintBands; ++b) proc.setParamValue (paintBandPid (b), 1.0f); repaint(); };
    invert.onClick = [this] { for (int b = 0; b < kPaintBands; ++b) proc.setParamValue (paintBandPid (b), 1.0f - proc.paramValue (paintBandPid (b))); repaint(); };
    addAndMakeVisible (reset);
    addAndMakeVisible (invert);
}

void SpectralPaintView::resized()
{
    auto r = getLocalBounds();
    auto buttons = r.removeFromRight (78);
    reset.setBounds (buttons.removeFromTop (buttons.getHeight() / 2).reduced (4, 6));
    invert.setBounds (buttons.reduced (4, 6));
    area = r.reduced (2, 2).withTrimmedBottom (14);
}

int SpectralPaintView::bandAt (float x) const
{
    const float w = (float) area.getWidth() / (float) kPaintBands;
    return juce::jlimit (0, kPaintBands - 1, (int) ((x - (float) area.getX()) / w));
}

void SpectralPaintView::setBand (int b, float v)
{
    if (auto* prm = proc.state.getParameter (spec (paintBandPid (b)).id))
    {
        if (touched.insert (b).second) prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 (juce::jlimit (0.0f, 1.0f, v)));
    }
}

void SpectralPaintView::paintAt (juce::Point<float> pos)
{
    const int b = bandAt (pos.x);
    const float v = std::round ((1.0f - (pos.y - (float) area.getY()) / (float) std::max (1, area.getHeight())) * 20.0f) / 20.0f;
    if (lastBand >= 0 && std::abs (b - lastBand) > 1)
    {
        const int dir = b > lastBand ? 1 : -1;
        for (int k = lastBand + dir; k != b; k += dir)
            setBand (k, juce::jmap ((float) (k - lastBand), 0.0f, (float) (b - lastBand), lastValue, v));
    }
    setBand (b, v);
    lastBand = b; lastValue = v;
    repaint (area);
}

void SpectralPaintView::mouseDown (const juce::MouseEvent& e) { if (area.contains (e.getPosition())) { lastBand = -1; paintAt (e.position); } }
void SpectralPaintView::mouseDrag (const juce::MouseEvent& e)
{
    if (lastBand < 0 && ! area.contains (e.getMouseDownPosition())) return;
    paintAt (e.position.withY (juce::jlimit ((float) area.getY(), (float) area.getBottom(), e.position.y)));
}
void SpectralPaintView::mouseUp (const juce::MouseEvent&)
{
    for (int b : touched) if (auto* prm = proc.state.getParameter (spec (paintBandPid (b)).id)) prm->endChangeGesture();
    touched.clear();
    lastBand = -1;
}
void SpectralPaintView::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! area.contains (e.getPosition())) return;
    const int b = bandAt (e.position.x);
    if (auto* prm = proc.state.getParameter (spec (paintBandPid (b)).id)) { prm->beginChangeGesture(); prm->setValueNotifyingHost (1.0f); prm->endChangeGesture(); }
    repaint (area);
}

void SpectralPaintView::paint (juce::Graphics& g)
{
    g.setColour (theme::panelHi);
    g.fillRoundedRectangle (area.toFloat(), 5.0f);
    const auto colour = theme::familyColour (MT_Ectoplasm);
    const float w = (float) area.getWidth() / (float) kPaintBands;
    for (int b = 0; b < kPaintBands; ++b)
    {
        auto bar = juce::Rectangle<float> ((float) area.getX() + w * (float) b, (float) area.getY(), w, (float) area.getHeight()).reduced (1.5f, 3.0f);
        // The live input level behind (dim), the paint over it.
        const float lvl = proc.engine.feed.ectoBands[(size_t) b].load();
        g.setColour (theme::text.withAlpha (0.16f));
        g.fillRoundedRectangle (bar.withTop (bar.getBottom() - bar.getHeight() * lvl), 2.0f);
        const float v = proc.paramValue (paintBandPid (b));
        g.setColour (colour.withAlpha (0.75f));
        g.fillRoundedRectangle (bar.withTop (bar.getBottom() - bar.getHeight() * v).reduced (bar.getWidth() * 0.18f, 0.0f), 2.0f);
    }
    // Frequency labels under the bands.
    g.setColour (theme::textDim);
    g.setFont (theme::font (9.5f));
    for (float hz : { 50.0f, 200.0f, 1000.0f, 5000.0f, 15000.0f })
    {
        const float pos = std::log (hz / 20.0f) / std::log (1000.0f) * (float) kPaintBands;
        const int x = area.getX() + (int) (pos * w);
        g.drawText (hz >= 1000.0f ? juce::String (hz / 1000.0f, 0) + "k" : juce::String ((int) hz), x - 20, area.getBottom() + 1, 40, 12, juce::Justification::centred);
    }
}

void SpectralPaintView::refresh()
{
    bool changed = false;
    for (int b = 0; b < kPaintBands; ++b)
    {
        const float l = proc.engine.feed.ectoBands[(size_t) b].load(), v = proc.paramValue (paintBandPid (b));
        changed |= std::abs (l - shownLevel[(size_t) b]) > 0.01f || std::abs (v - shownPaint[(size_t) b]) > 1.0e-4f;
        shownLevel[(size_t) b] = l; shownPaint[(size_t) b] = v;
    }
    if (changed) repaint (area.expanded (0, 14));
}

// =============================================================================
// BandSplitBox (1.5)
// =============================================================================
BandSplitBox::BandSplitBox (GhostProcessor& p)
{
    for (auto [slider, pid] : { std::pair<juce::Slider*, int> { &low, GL_XOVER_LOW }, { &high, GL_XOVER_HIGH } })
    {
        slider->setSliderStyle (juce::Slider::LinearHorizontal);
        slider->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider->setDoubleClickReturnValue (true, (double) spec (pid).def);
        slider->setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
        slider->textFromValueFunction = [pid] (double v) { return formatValue (pid, (float) v); };
        slider->valueFromTextFunction = [pid] (const juce::String& t) { return (double) parseValue (pid, t); };
        slider->setTooltip (pid == GL_XOVER_LOW ? "Band Feed: where the Lows end and the Mids begin (every slot on a band uses it). Drag left or right; double-click for 250 Hz."
                                                : "Band Feed: where the Mids end and the Highs begin (every slot on a band uses it). Drag left or right; double-click for 2.5 kHz.");
        addAndMakeVisible (*slider);
    }
    lowAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.state, spec (GL_XOVER_LOW).id, low);
    highAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.state, spec (GL_XOVER_HIGH).id, high);
}

void BandSplitBox::resized()
{
    auto r = getLocalBounds();
    r.removeFromLeft (44);
    low.setBounds (r.removeFromLeft (r.getWidth() / 2).reduced (2, 3));
    high.setBounds (r.reduced (2, 3));
}

void BandSplitBox::ValueBox::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (theme::panelHi);
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (isMouseOverOrDragging() ? theme::ecto : theme::line);
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
    g.setColour (theme::text);
    g.setFont (theme::font (12.0f, true));
    g.drawText (getTextFromValue (getValue()), getLocalBounds(), juce::Justification::centred);
}

void BandSplitBox::paint (juce::Graphics& g)
{
    theme::drawLabel (g, "Bands", getLocalBounds().removeFromLeft (44), juce::Justification::centredLeft);
}

// =============================================================================
// ModulePanel
// =============================================================================
ModulePanel::ModulePanel (GhostProcessor& p) : proc (p)
{
    paintButton.setClickingTogglesState (true);
    paintButton.setTooltip ("Spectral Paint: choose which frequencies Ectoplasm freezes and smears.");
    paintButton.getProperties().set ("accent", (juce::int64) theme::familyColour (MT_Ectoplasm).getARGB());
    paintButton.onClick = [this] { painting = paintButton.getToggleState(); rebuild(); };
    addChildComponent (paintButton);
    diceButton.setTooltip ("Dice: new settings for this module only, level-kept, in the Conjure Style. Undo steps back.");
    diceButton.onClick = [this] { proc.setFavourites (favouritePresets()); proc.dice (shownSlot); };
    addChildComponent (diceButton);
    // 1.9: module presets: save this module's settings, or load ones saved before.
    presetButton.setTooltip ("Module presets: save this module's settings on their own, load ones you saved (for any slot), "
                             "or go back to its defaults. Loading is one undo step.");
    presetButton.onClick = [this] { showModulePresets(); };
    addChildComponent (presetButton);
    // 1.8: Solo and Delta. One slot at a time; click again to stop. Monitoring only: never
    // saved with a preset or project.
    soloButton.setTooltip ("Solo: hear only what comes out of this slot (in Seance, the chain up to and including it; "
                           "in Parallel, this branch alone). Click again to stop. Not saved.");
    deltaButton.setTooltip ("Delta: hear only what this module adds (what comes out minus what went in). Click again to stop. Not saved.");
    for (auto* b : { &soloButton, &deltaButton })
    {
        b->getProperties().set ("accent", (juce::int64) theme::ecto.getARGB());
        addChildComponent (b);
    }
    soloButton.onClick = [this] { proc.toggleListen (shownSlot, 0); refresh(); };
    deltaButton.onClick = [this] { proc.toggleListen (shownSlot, 1); refresh(); };
}

void ModulePanel::showModulePresets()
{
    const int type = shownType;
    if (type <= MT_None) return;
    juce::PopupMenu m;
    const auto files = proc.modulePresets (type);
    const auto factory = GhostProcessor::factoryModulePresets (type);   // 1.10
    m.addSectionHeader ("Factory");
    for (int i = 0; i < (int) factory.size(); ++i) m.addItem (1000 + i, factory[(size_t) i].name);
    m.addSectionHeader ("Yours");
    for (int i = 0; i < files.size(); ++i) m.addItem (100 + i, files[i].getFileNameWithoutExtension());
    if (files.isEmpty()) m.addItem (-1, "(none saved yet)", false);
    m.addSeparator();
    m.addItem (1, "Save as...");
    m.addItem (2, "Defaults");
    m.addItem (3, "Open folder");
    juce::Component::SafePointer<ModulePanel> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetButton), [safe, files, factory, type] (int id)
    {
        if (safe == nullptr || id == 0) return;
        auto& p = safe->proc;
        if (id >= 1000 && id - 1000 < (int) factory.size())
        { const auto& f = factory[(size_t) (id - 1000)]; p.loadModuleValues (type, f.name, f.values); safe->refresh(); return; }
        if (id >= 100 && id - 100 < files.size()) { p.loadModulePreset (type, files[id - 100]); safe->refresh(); return; }
        if (id == 2) { p.resetModule (type); safe->refresh(); return; }
        if (id == 3) { auto f = p.modulePresetFolder (type); f.createDirectory(); f.startAsProcess(); return; }
        if (id == 1)
        {
            auto* w = new juce::AlertWindow ("Save " + juce::String (moduleInfo (type).name) + " preset", "Name this module's settings:", juce::MessageBoxIconType::NoIcon);
            w->addTextEditor ("name", juce::String (moduleInfo (type).name) + " " + juce::String (p.modulePresets (type).size() + 1));
            w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
            w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w, type] (int r)
            {
                if (r == 1 && safe != nullptr) safe->proc.saveModulePreset (type, w->getTextEditorContents ("name"));
            }), true);
        }
    });
}

bool ModulePanel::feedIsBand() const
{
    if (shownType <= MT_None) return false;
    for (int pid : paramsForModule (shownType))
        if (juce::String (spec (pid).id).endsWith ("_feed")) return (int) proc.paramValue (pid) >= FM_Lows;
    return false;
}

void ModulePanel::rebuild()
{
    controls.clear();
    knobs.clear();
    pickers.clear();
    bypass.reset();
    split.reset();
    paintView.reset();
    paintButton.setVisible (false);
    diceButton.setVisible (false);
    presetButton.setVisible (false);
    soloButton.setVisible (false);
    deltaButton.setVisible (false);
    shownListen = -2;
    shownSlot = proc.ui.selectedSlot;
    shownType = (int) proc.paramValue (slotTypePid (shownSlot));

    if (shownType <= MT_None)
    {
        // One-click module chooser for an empty slot.
        for (int t : moduleMenuOrder())
        {
            auto* b = pickers.add (new juce::TextButton (moduleInfo (t).name));
            b->setTooltip (moduleInfo (t).tagline);
            b->getProperties().set ("accent", (juce::int64) theme::familyColour (t).getARGB());
            b->onClick = [this, t]
            {
                // A module lives in one slot: move it here if it is used elsewhere.
                for (int s = 0; s < kNumSlots; ++s)
                    if (s != shownSlot && (int) proc.paramValue (slotTypePid (s)) == t) proc.setParamValue (slotTypePid (s), 0.0f);
                proc.setParamValue (slotTypePid (shownSlot), (float) t);
                if (onModuleChosen) onModuleChosen();
            };
            addAndMakeVisible (b);
        }
    }
    else
    {
        bypass = std::make_unique<ParamToggle> (proc, slotBypassPid (shownSlot), "BYPASS");
        bypass->getProperties().set ("accent", (juce::int64) theme::danger.getARGB());
        addAndMakeVisible (*bypass);
        split = std::make_unique<BandSplitBox> (proc);
        addChildComponent (*split);
        shownSplit = feedIsBand();
        split->setVisible (shownSplit);
        paintButton.setVisible (shownType == MT_Ectoplasm);
        diceButton.setVisible (true);
        presetButton.setVisible (true);
        soloButton.setVisible (true);
        deltaButton.setVisible (true);
        if (shownType != MT_Ectoplasm) painting = false;
        paintButton.setToggleState (painting, juce::dontSendNotification);
        if (painting)
        {
            paintView = std::make_unique<SpectralPaintView> (proc);
            addAndMakeVisible (*paintView);
            resized();
            repaint();
            return;
        }
        paintView.reset();
        for (int pid : paramsForModule (shownType))
        {
            const auto& sp = spec (pid);
            if (juce::String (sp.id).endsWith ("_feed"))
            {
                auto* c = new ParamCombo (proc, pid, "Feed");
                c->box.setTooltip ("Full: the whole signal. Transients: only the hits. Sustain: everything except the hits. "
                                   "Lows, Mids, Highs: one band (the split is set beside the module name).");
                c->setComponentID ("feed");
                addAndMakeVisible (controls.add (c));
            }
            else if (sp.kind == Kind::Choice)
                addAndMakeVisible (controls.add (new ParamCombo (proc, pid)));
            else if (sp.kind == Kind::Bool)
            {
                auto* t = new ParamToggle (proc, pid);
                t->setComponentID ("toggle");
                addAndMakeVisible (controls.add (t));
            }
            else
            {
                auto* k = new ParamKnob (proc, pid);
                k->setComponentID ("knob");
                knobs.add (k);
                addAndMakeVisible (controls.add (k));
            }
        }
    }
    resized();
    repaint();
}

void ModulePanel::resized()
{
    auto r = getLocalBounds().reduced (12, 8);
    auto head = r.removeFromTop (30);
    if (shownType <= MT_None)
    {
        r.removeFromTop (6);
        auto spiritRow = r.removeFromTop (34), bodyRow = r.removeFromTop (40).withTrimmedTop (6);
        // Pickers are in menu order (Spirit first); each row is sized for its family.
        int spiritCount = 0;
        for (int t : moduleMenuOrder()) spiritCount += moduleInfo (t).spirit ? 1 : 0;
        const int bodyCount = (int) moduleMenuOrder().size() - spiritCount;
        int i = 0;
        for (auto* b : pickers)
        {
            const bool isSpirit = moduleInfo (moduleMenuOrder()[(size_t) i]).spirit;
            auto& row = isSpirit ? spiritRow : bodyRow;
            const int count = isSpirit ? spiritCount : bodyCount;
            b->setBounds (row.removeFromLeft (std::min (130, (r.getWidth()) / count)).reduced (3, 0));
            ++i;
        }
        return;
    }
    if (bypass) bypass->setBounds (head.removeFromRight (78).reduced (0, 2));
    layoutHeader (head);
    if (paintView != nullptr) { paintView->setBounds (r.withTrimmedTop (4)); return; }

    // Left column(s): Feed, choices and toggles. Right: knobs (one or two rows).
    juce::Array<juce::Component*> side;
    for (auto* c : controls)
        if (c->getComponentID() == "feed") side.add (c);
    for (auto* c : controls)
        if (c->getComponentID() != "feed" && c->getComponentID() != "knob") side.add (c);
    const int columns = side.size() > 3 ? 2 : (side.isEmpty() ? 0 : 1);
    auto left = r.removeFromLeft (columns * 128);
    r.removeFromLeft (columns > 0 ? 8 : 0);
    for (int i = 0; i < side.size(); ++i)
    {
        const int col = columns == 2 ? i % 2 : 0, row = columns == 2 ? i / 2 : i;
        auto* c = side[i];
        const int h = c->getComponentID() == "toggle" ? 28 : 42;
        c->setBounds (left.getX() + col * 128, left.getY() + row * 45 + (h == 28 ? 14 : 0), 122, h);
    }
    const int n = knobs.size();
    if (n == 0) return;
    int perRow = n, rowsN = 1;
    if ((float) r.getWidth() / (float) n < 66.0f) { rowsN = 2; perRow = (n + 1) / 2; }
    const int kw = std::min (84, r.getWidth() / perRow), kh = r.getHeight() / rowsN;
    for (int i = 0; i < n; ++i)
        knobs[i]->setBounds (r.getX() + (i % perRow) * kw, r.getY() + (i / perRow) * kh, kw, kh);
}

void ModulePanel::layoutHeader (juce::Rectangle<int>& head)
{
    if (deltaButton.isVisible()) { head.removeFromRight (4); deltaButton.setBounds (head.removeFromRight (56).reduced (0, 2)); }
    if (soloButton.isVisible()) { head.removeFromRight (4); soloButton.setBounds (head.removeFromRight (50).reduced (0, 2)); }
    if (diceButton.isVisible()) { head.removeFromRight (4); diceButton.setBounds (head.removeFromRight (56).reduced (0, 2)); }
    if (presetButton.isVisible()) { head.removeFromRight (4); presetButton.setBounds (head.removeFromRight (66).reduced (0, 2)); }
    if (paintButton.isVisible()) { head.removeFromRight (4); paintButton.setBounds (head.removeFromRight (70).reduced (0, 2)); }
    if (split != nullptr && split->isVisible()) { head.removeFromRight (6); split->setBounds (head.removeFromRight (210)); }
}

void ModulePanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().reduced (12, 8);
    auto head = r.removeFromTop (30);
    const int t = shownType;
    g.setColour (t > 0 ? theme::familyColour (t) : theme::text);
    g.setFont (theme::font (17.0f, true));
    const juce::String title = t > 0 ? juce::String (moduleInfo (t).name) : "Slot " + juce::String (shownSlot + 1) + " is empty";
    g.drawText (title, head.removeFromLeft (150), juce::Justification::centredLeft);
    g.setColour (theme::textDim);
    g.setFont (theme::font (12.5f));
    const auto status = statusLine();
    g.drawText (t > 0 ? (status.isNotEmpty() ? status : juce::String (moduleInfo (t).tagline))
                      : juce::String ("Choose a module. Spirit modules haunt; Body modules are everyday tools."),
                head.withTrimmedRight (t > 0 ? 90 + (diceButton.isVisible() ? 60 : 0) + (presetButton.isVisible() ? 70 : 0) + (soloButton.isVisible() ? 114 : 0) + (paintButton.isVisible() ? 74 : 0) + (split != nullptr && split->isVisible() ? 216 : 0) : 0),
                juce::Justification::centredLeft, true);
    if (t <= 0)
    {
        r.removeFromTop (6);
        theme::drawLabel (g, "Spirit", r.removeFromTop (12).withX (r.getRight() - 60), juce::Justification::centredRight, theme::spirit);
    }
}

/** 1.4: Casket shows what it is doing (its gain reduction, and what it listens to) in place of its tagline. */
juce::String ModulePanel::statusLine() const
{
    if (shownType != MT_Casket) return {};
    const auto& f = proc.engine.feed;
    const int key = f.casketKey.load();
    const juce::String detect = key == 0 ? "Detect: Self"
                              : key == 1 ? "Detect: Key (ducking to the sidechain)"
                                         : "Detect: Key, but no Key is routed, so it listens to its own input";
    return "Gain reduction " + juce::String (GuiFeed::get (f.casketGr), 1) + " dB   |   " + detect;
}

void ModulePanel::refresh()
{
    if (proc.ui.selectedSlot != shownSlot || (int) proc.paramValue (slotTypePid (proc.ui.selectedSlot)) != shownType)
        rebuild();
    for (auto* k : knobs) k->refresh();
    if (paintView != nullptr) paintView->refresh();
    if (const int l = proc.listeningTo(); l != shownListen)   // 1.8
    {
        shownListen = l;
        soloButton.setToggleState (l == shownSlot * 2, juce::dontSendNotification);
        deltaButton.setToggleState (l == shownSlot * 2 + 1, juce::dontSendNotification);
    }
    if (split != nullptr && feedIsBand() != shownSplit)
    {
        shownSplit = feedIsBand();
        split->setVisible (shownSplit);
        resized();
        repaint();
    }
    if (shownType == MT_Casket)
    {
        const int gr = (int) std::lround (GuiFeed::get (proc.engine.feed.casketGr) * 10.0f), key = proc.engine.feed.casketKey.load();
        if (gr != shownCasketGr || key != shownCasketKey) { shownCasketGr = gr; shownCasketKey = key; repaint (0, 0, getWidth(), 40); }
    }
}

// =============================================================================
// ChainStrip
// =============================================================================
class ChainStrip::Tile final : public juce::Component, public juce::DragAndDropTarget, public juce::SettableTooltipClient
{
public:
    Tile (GhostProcessor& p, ChainStrip& o, int s) : proc (p), owner (o), slot (s)
    {
        setTooltip ("Click to edit. Click the name again (or right-click) to change the module. Drag onto another slot to reorder. The dot bypasses.");
    }

    void paint (juce::Graphics& g) override
    {
        const int type = (int) proc.paramValue (slotTypePid (slot));
        const bool selected = proc.ui.selectedSlot == slot;
        const bool bypassed = proc.paramValue (slotBypassPid (slot)) >= 0.5f;
        auto r = getLocalBounds().toFloat().reduced (2.0f);
        const auto fam = theme::familyColour (type);
        g.setColour (selected ? theme::panelHi.brighter (0.06f) : theme::panelHi);
        g.fillRoundedRectangle (r, 8.0f);
        if (type > 0 && ! bypassed && level > 0.02f)
        {
            g.setColour (fam.withAlpha (0.08f + 0.25f * level));
            g.fillRoundedRectangle (r.withTop (r.getBottom() - r.getHeight() * level), 8.0f);
        }
        g.setColour (dropHover ? theme::ecto : (selected ? fam : theme::line));
        g.drawRoundedRectangle (r, 8.0f, selected || dropHover ? 1.6f : 1.0f);

        auto inner = r.reduced (8.0f, 6.0f);
        auto top = inner.removeFromTop (14.0f);
        g.setColour (theme::textDim);
        g.setFont (theme::font (11.0f, true));
        g.drawText (juce::String (slot + 1), top, juce::Justification::centredLeft);
        if (proc.isSlotLocked (slot))
        {
            // A padlock: Conjure leaves this slot alone (1.3).
            auto lock = top.withTrimmedLeft (14.0f).removeFromLeft (10.0f).withSizeKeepingCentre (8.0f, 10.0f);
            g.setColour (theme::text);
            juce::Path shackle;
            shackle.addCentredArc (lock.getCentreX(), lock.getY() + 3.5f, 2.6f, 2.6f, 0.0f, -juce::MathConstants<float>::halfPi,
                                   juce::MathConstants<float>::halfPi, true);
            g.strokePath (shackle, juce::PathStrokeType (1.2f));
            g.fillRoundedRectangle (lock.withTrimmedTop (4.0f), 1.2f);
        }
        if (type > 0)
        {
            power = top.removeFromRight (14.0f);
            g.setColour (bypassed ? theme::danger : theme::ecto);
            if (bypassed) g.drawEllipse (power.reduced (2.0f), 1.5f);
            else g.fillEllipse (power.reduced (3.0f));
        }
        g.setColour (type > 0 ? (bypassed ? theme::textDim : fam) : theme::textDim);
        g.setFont (theme::font (type > 0 ? 13.5f : 12.0f, type > 0));
        g.drawText (type > 0 ? juce::String (moduleInfo (type).name) : juce::String ("+ Add"), inner.removeFromTop (30.0f),
                    juce::Justification::centred);
        if (type > 0)
        {
            g.setFont (theme::font (10.5f));
            g.setColour (theme::textDim);
            g.drawText (bypassed ? "BYPASSED" : (moduleInfo (type).spirit ? "SPIRIT" : "BODY"), inner, juce::Justification::centredTop);
        }
        // 1.5: Casket's gain reduction, a bar in the top row between the slot number and the
        // power dot, filling from the right (0 to 18 dB).
        if (type == MT_Casket && ! bypassed)
        {
            const float x0 = proc.isSlotLocked (slot) ? 42.0f : 24.0f;   // clear of the padlock
            auto meter = juce::Rectangle<float> (r.getX() + x0, r.getY() + 10.0f, r.getWidth() - x0 - 24.0f, 4.0f);
            g.setColour (theme::line.withAlpha (0.8f));
            g.fillRoundedRectangle (meter, 2.0f);
            const float frac = juce::jlimit (0.0f, 1.0f, gr / 18.0f);
            if (frac > 0.005f)
            {
                g.setColour (fam);
                g.fillRoundedRectangle (meter.withTrimmedLeft (meter.getWidth() * (1.0f - frac)), 2.0f);
            }
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int type = (int) proc.paramValue (slotTypePid (slot));
        if (type > 0 && power.expanded (4.0f).contains (e.position) && ! e.mods.isPopupMenu())
        {
            proc.setParamValue (slotBypassPid (slot), proc.paramValue (slotBypassPid (slot)) >= 0.5f ? 0.0f : 1.0f);
            return;
        }
        const bool wasSelected = proc.ui.selectedSlot == slot;
        proc.ui.selectedSlot = slot;
        owner.repaint();
        for (auto* t : owner.tiles) t->repaint();
        if (owner.onSelectionChanged) owner.onSelectionChanged();
        // Pro: a second click (or right-click) changes the module. Easy has no
        // module panel, so every click opens the module menu.
        if (e.mods.isPopupMenu() || owner.isEasy() || (wasSelected && type > 0)) showMenu();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.getDistanceFromDragStart() < 6) return;
        if (auto* c = juce::DragAndDropContainer::findParentDragContainerFor (this))
            if (! c->isDragAndDropActive())
            {
                juce::Image img (juce::Image::ARGB, getWidth(), getHeight(), true);
                { juce::Graphics g (img); paint (g); }
                c->startDragging ("ghostslot:" + juce::String (slot), this, juce::ScaledImage (img));
            }
    }

    bool isInterestedInDragSource (const SourceDetails& d) override { return d.description.toString().startsWith ("ghostslot:"); }
    void itemDragEnter (const SourceDetails&) override { dropHover = true; repaint(); }
    void itemDragExit (const SourceDetails&) override  { dropHover = false; repaint(); }
    void itemDropped (const SourceDetails& d) override
    {
        dropHover = false;
        const int from = d.description.toString().fromFirstOccurrenceOf (":", false, false).getIntValue();
        proc.swapSlots (from, slot);
        if (proc.ui.selectedSlot == from) proc.ui.selectedSlot = slot;
        if (owner.onSelectionChanged) owner.onSelectionChanged();
        owner.repaint();
    }

    void showMenu()
    {
        juce::PopupMenu m;
        const int current = (int) proc.paramValue (slotTypePid (slot));
        const bool locked = proc.isSlotLocked (slot);
        m.addItem ("Lock for Conjure", true, locked, [this, locked] { proc.setSlotLocked (slot, ! locked); repaint(); });
        m.addSeparator();
        m.addItem ("Empty", current != 0, false, [this] { proc.setParamValue (slotTypePid (slot), 0.0f); });
        m.addSectionHeader ("Spirit");
        for (int t : moduleMenuOrder())
        {
            if (t == MT_Shroud) m.addSectionHeader ("Body");
            int usedIn = -1;
            for (int s = 0; s < kNumSlots; ++s)
                if (s != slot && (int) proc.paramValue (slotTypePid (s)) == t) usedIn = s;
            const juce::String label = juce::String (moduleInfo (t).name) + (usedIn >= 0 ? "  (move from slot " + juce::String (usedIn + 1) + ")" : juce::String());
            m.addItem (label, true, t == current, [this, t, usedIn]
            {
                if (usedIn >= 0) proc.swapSlots (usedIn, slot);
                else proc.setParamValue (slotTypePid (slot), (float) t);
                if (owner.onSelectionChanged) owner.onSelectionChanged();
            });
        }
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
    }

    void refresh()
    {
        const float l = proc.engine.feed.slotLevel[(size_t) slot].load();
        const int type = (int) proc.paramValue (slotTypePid (slot));
        const bool byp = proc.paramValue (slotBypassPid (slot)) >= 0.5f;
        const float g = type == MT_Casket ? GuiFeed::get (proc.engine.feed.casketGr) : 0.0f;
        if (std::abs (l - level) > 0.02f || type != shownType || byp != shownBypass || std::abs (g - gr) > 0.25f)
        {
            level = l; shownType = type; shownBypass = byp; gr = g;
            repaint();
        }
    }

private:
    GhostProcessor& proc;
    ChainStrip& owner;
    const int slot;
    juce::Rectangle<float> power;
    float level = 0, gr = 0;
    int shownType = -1;
    bool shownBypass = false, dropHover = false;
};

ChainStrip::ChainStrip (GhostProcessor& p) : proc (p)
{
    for (int s = 0; s < kNumSlots; ++s)
        addAndMakeVisible (tiles.add (new Tile (p, *this, s)));
    // Routing lives with the chain it describes.
    seance.setTooltip ("Seance: modules run in series, left to right.");
    parallel.setTooltip ("Parallel: every slot hears the same input and their effects are summed. Combine with slot-level mod sources for Cross-Haunt.");
    seance.onClick = [this] { proc.setParamValue (GL_ROUTING, 0.0f); };
    parallel.onClick = [this] { proc.setParamValue (GL_ROUTING, 1.0f); };
    addAndMakeVisible (seance);
    addAndMakeVisible (parallel);

    // Conjure (1.3): one click, a new sound for the whole chain.
    conjure.setTooltip ("Conjure: one click, a new sound. Draws a new chain and settings, level-matched to your input. "
                        "Right-click: keep the chain and draw new settings, or undo. Right-click a slot to lock it.");
    conjure.getProperties().set ("accent", (juce::int64) theme::ecto.getARGB());
    conjure.onClick = [this] { proc.setFavourites (favouritePresets()); proc.conjure (true); refresh(); };
    conjure.onMenu = [this] { showConjureMenu(); };
    undo.setTooltip ("Undo the last edit: a knob, a module, a draw, a preset, a Scene, Conjure or Mutate (64 steps). Ctrl+Z. "
                     "Right-click for the list of steps: pick one to go back that far.");
    undo.onClick = [this] { proc.undo(); refresh(); };
    redo.setTooltip ("Redo what Undo took back. Ctrl+Shift+Z or Ctrl+Y. Right-click for the list.");
    redo.onClick = [this] { proc.redo(); refresh(); };
    undo.onMenu = [this] { showHistory (false); };   // 1.7: jump back (or forward) several steps
    redo.onMenu = [this] { showHistory (true); };
    addAndMakeVisible (redo);
    listenBanner.setTooltip ("You are listening to one slot (Solo or Delta). Click to hear the whole of Ghost again.");
    listenBanner.getProperties().set ("accent", (juce::int64) theme::ecto.getARGB());
    listenBanner.setClickingTogglesState (false);
    listenBanner.setToggleState (true, juce::dontSendNotification);
    listenBanner.onClick = [this] { proc.toggleListen (-1, 0); refresh(); };
    addChildComponent (listenBanner);
    // 1.4: Style steers Conjure; Mutate nudges the sound you have.
    for (int k = 0; k < conjureStyleNames().size(); ++k) style.addItem ("Style: " + conjureStyleNames()[k], k + 1);
    style.setSelectedItemIndex (juce::jlimit (0, (int) CS_Count - 1, proc.ui.conjureStyle.load()), juce::dontSendNotification);
    style.setTooltip ("Conjure style: what a new sound leans towards. Any, Haunted, Lo-Fi, Ambient, Rhythmic or Vocal. "
                      "Favourites starts from one of your starred presets and mutates it (Dice copies a module from one).");
    style.onChange = [this] { proc.ui.conjureStyle = juce::jmax (0, style.getSelectedItemIndex()); };
    mutate.setTooltip ("Mutate: nudge this sound a little, level-matched. Click again for more. "
                       "Right-click: how far (Subtle, Medium, Wild). Locked slots stay as they are.");
    mutate.onClick = [this] { proc.mutate(); refresh(); };
    mutate.onMenu = [this] { showMutateMenu(); };
    addAndMakeVisible (style);
    addAndMakeVisible (conjure);
    addAndMakeVisible (mutate);
    addAndMakeVisible (undo);
}

void ChainStrip::showMutateMenu()
{
    juce::PopupMenu m;
    const auto names = mutateAmountNames();
    const int cur = proc.ui.mutateAmount.load();
    for (int k = 0; k < names.size(); ++k)
        m.addItem ("Mutate: " + names[k], true, cur == k, [this, k] { proc.ui.mutateAmount = k; });
    m.addSeparator();
    m.addItem ("Mutate now", ! proc.isConjuring(), false, [this] { proc.mutate(); refresh(); });
    m.addItem ("Undo", proc.canUndo(), false, [this] { proc.undo(); refresh(); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&mutate));
}

void ChainStrip::showHistory (bool redoSide)
{
    // 1.7: the history, newest step first. Picking a step undoes (or redoes) it and every step after it.
    const auto labels = proc.historyLabels (redoSide);
    juce::PopupMenu m;
    m.addSectionHeader (redoSide ? "Redo up to" : "Undo back to");
    if (labels.isEmpty()) m.addItem ("Nothing to " + juce::String (redoSide ? "redo" : "undo"), false, false, [] {});
    for (int i = 0; i < juce::jmin (24, labels.size()); ++i)
        m.addItem (labels[i] + (i > 0 ? "  (" + juce::String (i + 1) + " steps)" : juce::String()), true, false, [this, redoSide, i]
        {
            if (redoSide) proc.redoSteps (i + 1); else proc.undoSteps (i + 1);
            refresh();
        });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (redoSide ? (juce::Component*) &redo : (juce::Component*) &undo));
}

void ChainStrip::showConjureMenu()
{
    juce::PopupMenu m;
    m.addItem ("Conjure a new chain", ! proc.isConjuring(), false, [this] { proc.setFavourites (favouritePresets()); proc.conjure (true); refresh(); });
    m.addItem ("Conjure new settings (keep the chain)", ! proc.isConjuring(), false, [this] { proc.setFavourites (favouritePresets()); proc.conjure (false); refresh(); });
    m.addSeparator();
    m.addItem ("Mutate this sound", ! proc.isConjuring(), false, [this] { proc.mutate(); refresh(); });
    m.addSeparator();
    juce::PopupMenu styles;
    const auto names = conjureStyleNames();
    for (int k = 0; k < names.size(); ++k)
        styles.addItem (names[k], true, proc.ui.conjureStyle.load() == k, [this, k] { proc.ui.conjureStyle = k; style.setSelectedItemIndex (k, juce::dontSendNotification); });
    m.addSubMenu ("Style", styles);
    m.addItem ("Undo", proc.canUndo(), false, [this] { proc.undo(); refresh(); });
    m.addItem ("Redo", proc.canRedo(), false, [this] { proc.redo(); refresh(); });
    m.addSeparator();
    m.addItem ("Unlock all slots", true, false, [this] { for (int s = 0; s < kNumSlots; ++s) proc.setSlotLocked (s, false); repaint(); for (auto* t : tiles) t->repaint(); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&conjure));
}

ChainStrip::~ChainStrip() = default;

void ChainStrip::resized()
{
    auto r = getLocalBounds().reduced (10, 6);
    auto head = r.removeFromTop (20);
    parallel.setBounds (head.removeFromRight (78).withTrimmedBottom (2));
    head.removeFromRight (4);
    seance.setBounds (head.removeFromRight (70).withTrimmedBottom (2));
    head.removeFromRight (14);
    redo.setBounds (head.removeFromRight (50).withTrimmedBottom (2));
    head.removeFromRight (4);
    undo.setBounds (head.removeFromRight (50).withTrimmedBottom (2));
    head.removeFromRight (4);
    mutate.setBounds (head.removeFromRight (70).withTrimmedBottom (2));
    head.removeFromRight (4);
    conjure.setBounds (head.removeFromRight (84).withTrimmedBottom (2));
    head.removeFromRight (4);
    style.setBounds (head.removeFromRight (124).withTrimmedBottom (2));
    head.removeFromRight (8);
    listenBanner.setBounds (head.withTrimmedBottom (2));   // over the Chain label while listening
    r.removeFromTop (4);
    const int gap = 12;
    const int w = (r.getWidth() - gap * (kNumSlots - 1)) / kNumSlots;
    for (int s = 0; s < kNumSlots; ++s)
        tiles[s]->setBounds (r.getX() + s * (w + gap), r.getY(), w, r.getHeight());
}

void ChainStrip::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().reduced (10, 6);
    const bool parallel = proc.paramValue (GL_ROUTING) >= 0.5f;
    if (! listenBanner.isVisible())
        theme::drawLabel (g, parallel ? "Chain: parallel" : "Chain: seance (series)", r.removeFromTop (18).withTrimmedRight (576));
    // Connectors between tiles.
    g.setColour (theme::textDim.withAlpha (0.7f));
    for (int s = 0; s + 1 < kNumSlots; ++s)
    {
        const auto a = tiles[s]->getBounds(), b = tiles[s + 1]->getBounds();
        const float x0 = (float) a.getRight(), x1 = (float) b.getX(), y = (float) a.getCentreY();
        if (parallel)
        {
            g.drawLine (x0 + 2, (float) a.getY() + 8, x1 - 2, (float) a.getY() + 8, 1.0f);
            g.drawLine (x0 + 2, (float) a.getBottom() - 8, x1 - 2, (float) a.getBottom() - 8, 1.0f);
        }
        else
        {
            juce::Path arrow;
            arrow.addArrow ({ x0 + 1, y, x1 - 1, y }, 1.2f, 6.0f, 4.0f);
            g.fillPath (arrow);
        }
    }
}

void ChainStrip::refresh()
{
    for (auto* t : tiles) t->refresh();
    // 1.8: the listening banner.
    const int listening = proc.listeningTo();
    if (listening != shownListening)
    {
        shownListening = listening;
        listenBanner.setVisible (listening >= 0);
        if (listening >= 0)
            listenBanner.setButtonText ("LISTENING: SLOT " + juce::String (listening / 2 + 1) + (listening % 2 == 1 ? " DELTA" : " SOLO") + "  (CLICK TO STOP)");
        repaint();
    }
    if (style.getSelectedItemIndex() != proc.ui.conjureStyle.load())   // a project loaded
        style.setSelectedItemIndex (juce::jlimit (0, (int) CS_Count - 1, proc.ui.conjureStyle.load()), juce::dontSendNotification);
    const int routing = (int) proc.paramValue (GL_ROUTING);
    if (routing != shownRouting)
    {
        shownRouting = routing;
        seance.setToggleState (routing == 0, juce::dontSendNotification);
        parallel.setToggleState (routing == 1, juce::dontSendNotification);
        repaint();
    }
    const bool busy = proc.isConjuring(), canUndo = proc.canUndo(), canRedo = proc.canRedo();
    if (busy != shownConjuring || canUndo != shownCanUndo || canRedo != shownCanRedo)
    {
        shownConjuring = busy;
        shownCanUndo = canUndo;
        shownCanRedo = canRedo;
        redo.setEnabled (canRedo && ! busy);
        conjure.setButtonText (busy ? "CONJURING" : "CONJURE");
        conjure.setEnabled (! busy);
        mutate.setEnabled (! busy);
        undo.setEnabled (canUndo && ! busy);
    }
}

// =============================================================================
// RitualPanel (1.3; 1.4: two lanes, step Chance)
// =============================================================================
RitualPanel::RitualPanel (GhostProcessor& p)
    : proc (p), chip (p, MS_Ritual), chip2 (p, MS_Ritual2),
      rate (p, RT_RATE, "Rate"), rate2 (p, R2_RATE, "Rate"),
      steps (p, RT_STEPS, "Steps"), glide (p, RT_GLIDE, "Glide"), swing (p, RT_SWING, "Swing"),
      steps2 (p, R2_STEPS, "Steps"), glide2 (p, R2_GLIDE, "Glide"), swing2 (p, R2_SWING, "Swing"),
      slide (p, RT_SLIDE, "Slide"), slide2 (p, R2_SLIDE, "Slide")
{
    chip.setTooltip ("Ritual: drag onto any knob to move it with the pattern, step by step, locked to the beat.");
    chip2.setTooltip ("Ritual 2: a second pattern with its own rate and length. Give it 12 steps against Ritual's 16 for a polyrhythm.");
    for (auto* c : std::initializer_list<juce::Component*> { &chip, &chip2, &rate, &rate2, &steps, &glide, &swing, &steps2, &glide2, &swing2, &slide, &slide2,
                                                             &random, &reset, &laneA, &laneB, &levelView, &chanceViewButton, &ratchetViewButton,
                                                             &euclid, &copyLane, &pasteLane })
        addAndMakeVisible (c);
    // 1.7: Euclid, and lane copy / paste.
    euclid.setTooltip ("Euclid: spread a number of hits as evenly as they go over this lane's steps (3 in 8, 5 in 16...), "
                       "and rotate them. In the Chance view the hits always play and the rests never do; in the Ratchet view the hits roll.");
    euclid.onClick = [this] { showEuclid(); };
    copyLane.setTooltip ("Copy this lane: its steps, chances, ratchets, slides, rate, length, glide and swing.");
    slide.setTooltip ("Slide Time: how much of a sliding step (shift-click a step) is spent moving to the next one.");
    slide2.setTooltip (slide.getTooltip());
    pasteLane.setTooltip ("Paste the copied lane over this one (one undo step).");
    copyLane.onClick = [this] { proc.copyLane (lane()); pasteLane.setEnabled (true); };
    pasteLane.onClick = [this] { proc.pasteLane (lane()); repaint(); };
    pasteLane.setEnabled (proc.canPasteLane());
    laneA.setTooltip ("Show and draw Ritual (lane 1).");
    laneB.setTooltip ("Show and draw Ritual 2 (lane 2).");
    ratchetViewButton.setTooltip ("Draw each step's ratchets: 1 to 4 pulses within the step, for rolls and stutters (higher is more).");
    ratchetViewButton.onClick = [this] { setView (ViewRatchet); };
    levelView.setTooltip ("Draw each step's value.");
    chanceViewButton.setTooltip ("Draw each step's chance: at 100% it always plays; lower, it is sometimes skipped and the last value holds. "
                                 "The same steps are skipped on every pass (they follow the Seed), so a bounce matches playback.");
    laneA.onClick = [this] { showLane (0); };
    laneB.onClick = [this] { showLane (1); };
    levelView.onClick = [this] { setView (ViewLevel); };
    chanceViewButton.onClick = [this] { setView (ViewChance); };
    random.setTooltip ("Draw a new pattern for this lane (in the Chance view: new chances; in the Ratchet view: a few rolls).");
    reset.setTooltip ("Back to this lane's default pattern (in the Chance view: every step at 100%; in the Ratchet view: no ratchets).");
    random.onClick = [this]
    {
        juce::Random r;
        for (int s = 0; s < kRitualSteps; ++s)
            proc.setParamValue (drawnPid (s), view == ViewChance ? (r.nextFloat() < 0.5f ? 1.0f : 0.4f + 0.6f * r.nextFloat())
                                            : view == ViewRatchet ? (r.nextFloat() < 0.75f ? 1.0f : (float) (2 + r.nextInt (3)))
                                                                  : r.nextFloat());
        repaint();
    };
    reset.onClick = [this]
    {
        for (int s = 0; s < kRitualSteps; ++s) proc.setParamValue (drawnPid (s), spec (drawnPid (s)).def);
        repaint();
    };
    setTooltip ("Draw the pattern: click or drag across the steps, then drag the chip onto a knob. Double-click a step to reset it. "
                "Shift-click a step to make it slide into the next one.");
    showLane (lane());
    updateModeButtons();
}

void RitualPanel::showLane (int l)
{
    proc.ui.ritualLane = juce::jlimit (0, 1, l);
    const bool b = lane() == 1;
    chip.setVisible (! b); rate.setVisible (! b); steps.setVisible (! b); glide.setVisible (! b); swing.setVisible (! b); slide.setVisible (! b);
    chip2.setVisible (b);  rate2.setVisible (b);  steps2.setVisible (b);  glide2.setVisible (b);  swing2.setVisible (b);  slide2.setVisible (b);
    laneA.setToggleState (! b, juce::dontSendNotification);
    laneB.setToggleState (b, juce::dontSendNotification);
    repaint();
}

void RitualPanel::updateModeButtons()
{
    levelView.setToggleState (view == ViewLevel, juce::dontSendNotification);
    chanceViewButton.setToggleState (view == ViewChance, juce::dontSendNotification);
    ratchetViewButton.setToggleState (view == ViewRatchet, juce::dontSendNotification);
}

void RitualPanel::resized()
{
    auto r = getLocalBounds().reduced (10, 6);
    auto head = r.removeFromTop (28);
    const auto chipBox = head.removeFromRight (96).reduced (3, 2);
    chip.setBounds (chipBox);
    chip2.setBounds (chipBox);
    laneA.setBounds (head.removeFromLeft (58).reduced (0, 3));
    head.removeFromLeft (3);
    laneB.setBounds (head.removeFromLeft (58).reduced (0, 3));
    head.removeFromLeft (10);
    levelView.setBounds (head.removeFromLeft (52).reduced (0, 3));
    head.removeFromLeft (3);
    chanceViewButton.setBounds (head.removeFromLeft (60).reduced (0, 3));
    head.removeFromLeft (3);
    ratchetViewButton.setBounds (head.removeFromLeft (head.getWidth() - 4).reduced (0, 3));
    r.removeFromTop (6);
    auto controls = r.removeFromBottom (92);
    auto rateCol = controls.removeFromLeft (96);
    const auto rateBox = rateCol.withHeight (48).translated (0, 8);   // 1.7: COPY | PASTE below it
    rate.setBounds (rateBox);
    rate2.setBounds (rateBox);
    controls.removeFromLeft (4);
    auto buttons = controls.removeFromRight (78);
    {
        // 1.7: three rows (EUCLID, RANDOM, RESET), and COPY | PASTE under the Rate.
        const int h = buttons.getHeight() / 3;
        euclid.setBounds (buttons.removeFromTop (h).reduced (2, 3));
        random.setBounds (buttons.removeFromTop (h).reduced (2, 3));
        reset.setBounds (buttons.reduced (2, 3));
        auto lanes = juce::Rectangle<int> (rateCol.getX(), rateBox.getBottom() + 8, rateCol.getWidth(), 22);
        copyLane.setBounds (lanes.removeFromLeft (lanes.getWidth() / 2).reduced (1, 0));
        pasteLane.setBounds (lanes.reduced (1, 0));
    }
    const int kw = controls.getWidth() / 4;   // 1.9: Steps, Glide, Swing, Slide
    for (int k = 0; k < 4; ++k)
    {
        const auto box = k == 3 ? controls : controls.removeFromLeft (kw);
        (k == 0 ? steps : k == 1 ? glide : k == 2 ? swing : slide).setBounds (box);
        (k == 0 ? steps2 : k == 1 ? glide2 : k == 2 ? swing2 : slide2).setBounds (box);
    }
    r.removeFromBottom (8);
    grid = r;
}

namespace
{
    /** 1.7: the Euclid box. Hits and Rotate apply as you move them (one undo step for the box). */
    class EuclidBox final : public juce::Component
    {
    public:
        EuclidBox (GhostProcessor& p, int laneIn, int viewIn) : proc (p), lane (laneIn), view (viewIn)
        {
            steps = juce::jlimit (1, kRitualSteps, (int) std::lround (proc.paramValue (ritualLaneStepsPid (lane))));
            for (auto* sl : { &hits, &rotate })
            {
                sl->setSliderStyle (juce::Slider::LinearHorizontal);
                sl->setTextBoxStyle (juce::Slider::TextBoxRight, false, 40, 20);
                addAndMakeVisible (sl);
            }
            hits.setRange (0, steps, 1);
            rotate.setRange (0, juce::jmax (1, steps - 1), 1);
            hits.setValue (juce::jmax (1, steps / 4 + 1), juce::dontSendNotification);
            rotate.setValue (0, juce::dontSendNotification);
            hits.onValueChange = rotate.onValueChange = [this] { apply(); };
            setSize (300, 132);
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced (10, 8);
            r.removeFromTop (22);
            auto row = r.removeFromTop (28); row.removeFromLeft (60); hits.setBounds (row);
            row = r.removeFromTop (28); row.removeFromLeft (60); rotate.setBounds (row);
        }
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().reduced (10, 8);
            theme::drawLabel (g, "Euclid: lane " + juce::String (lane + 1) + ", " + juce::String (steps) + " steps", r.removeFromTop (18));
            r.removeFromTop (4);
            theme::drawLabel (g, "Hits", r.removeFromTop (28).withWidth (56));
            theme::drawLabel (g, "Rotate", r.removeFromTop (28).withWidth (56));
            // The pattern it makes.
            const auto pat = euclideanPattern ((int) hits.getValue(), steps, (int) rotate.getValue());
            auto cells = r.reduced (0, 4).toFloat();
            const float w = cells.getWidth() / (float) kRitualSteps;
            for (int i = 0; i < steps; ++i)
            {
                const auto c = juce::Rectangle<float> (cells.getX() + w * (float) i, cells.getY(), w, cells.getHeight()).reduced (1.5f, 0.0f);
                g.setColour (pat[(size_t) i] ? theme::sourceColour (ritualLaneSource (lane)) : theme::panelHi);
                g.fillRoundedRectangle (c, 2.0f);
            }
        }
    private:
        void apply()
        {
            proc.applyEuclid (lane, view, (int) hits.getValue(), (int) rotate.getValue(), ! opened);
            opened = true;
            repaint();
        }
        GhostProcessor& proc;
        const int lane, view;
        int steps = 16;
        bool opened = false;
        juce::Slider hits, rotate;
    };
}

void RitualPanel::showEuclid()
{
    auto box = std::make_unique<EuclidBox> (proc, lane(), view);
    auto* top = getTopLevelComponent();
    juce::CallOutBox::launchAsynchronously (std::move (box), top->getLocalArea (&euclid, euclid.getLocalBounds()), top);
}

int RitualPanel::stepAt (float x) const
{
    const float w = (float) grid.getWidth() / (float) kRitualSteps;
    return juce::jlimit (0, kRitualSteps - 1, (int) ((x - (float) grid.getX()) / w));
}

void RitualPanel::setStep (int step, float value)
{
    const int pid = drawnPid (step);
    if (auto* prm = proc.state.getParameter (spec (pid).id))
    {
        if (touched.insert (pid).second) prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 (view == ViewRatchet ? juce::jlimit (1.0f, 4.0f, value) : juce::jlimit (0.0f, 1.0f, value)));
    }
}

void RitualPanel::drawAt (juce::Point<float> pos)
{
    const int s = stepAt (pos.x);
    float v = 1.0f - (pos.y - (float) grid.getY()) / (float) std::max (1, grid.getHeight());
    if (view == ViewChance) v = std::round (v * 20.0f) / 20.0f;   // chances in 5% steps: 100% is easy to hit
    if (view == ViewRatchet) v = 1.0f + std::round (juce::jlimit (0.0f, 1.0f, v) * 3.0f);   // 1 to 4
    // Fill the steps crossed between two mouse events, so a fast drag leaves no gaps.
    if (lastDrawStep >= 0 && std::abs (s - lastDrawStep) > 1)
    {
        const int dir = s > lastDrawStep ? 1 : -1;
        for (int k = lastDrawStep + dir; k != s; k += dir)
            setStep (k, juce::jmap ((float) (k - lastDrawStep), 0.0f, (float) (s - lastDrawStep), lastDrawValue, v));
    }
    setStep (s, v);
    lastDrawStep = s;
    lastDrawValue = v;
    repaint (grid);
}

void RitualPanel::toggleSlide (int step)
{
    const int pid = ritualLaneSlidesPid (lane());
    const int bits = (int) std::lround (proc.paramValue (pid)) ^ (1 << step);
    if (auto* prm = proc.state.getParameter (spec (pid).id))
    { prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 ((float) bits)); prm->endChangeGesture(); }
    repaint (grid.expanded (0, 14));
}

void RitualPanel::mouseDown (const juce::MouseEvent& e)
{
    if (! grid.contains (e.getPosition())) return;
    if (e.mods.isShiftDown()) { toggleSlide (stepAt (e.position.x)); lastDrawStep = -2; return; }   // 1.9: a slide, not a draw
    lastDrawStep = -1;
    drawAt (e.position);
}

void RitualPanel::mouseDrag (const juce::MouseEvent& e)
{
    if (lastDrawStep == -2) return;   // 1.9: a shift-click does not draw
    if (lastDrawStep < 0 && ! grid.contains (e.getMouseDownPosition())) return;
    drawAt (e.position.withY (juce::jlimit ((float) grid.getY(), (float) grid.getBottom(), e.position.y)));
}

void RitualPanel::mouseUp (const juce::MouseEvent&)
{
    for (int pid : touched)
        if (auto* prm = proc.state.getParameter (spec (pid).id)) prm->endChangeGesture();
    touched.clear();
    lastDrawStep = -1;
}

void RitualPanel::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! grid.contains (e.getPosition())) return;
    const int s = stepAt (e.position.x);
    if (auto* prm = proc.state.getParameter (spec (drawnPid (s)).id))
    { prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->getDefaultValue()); prm->endChangeGesture(); }
    repaint (grid);
}

void RitualPanel::paint (juce::Graphics& g)
{
    // The lane and view switches and the chip sit in the top row (see resized).
    const int ln = lane();
    // The grid: one bar per step; steps past the pattern length are dimmed; the playing step
    // glows (outlined only while its Chance skipped it).
    const int count = (int) proc.paramValue (ritualLaneStepsPid (ln));
    const int slides = (int) std::lround (proc.paramValue (ritualLaneSlidesPid (ln)));
    const auto colour = theme::sourceColour (ritualLaneSource (ln));
    const auto chanceColour = theme::text;
    g.setColour (theme::panelHi);
    g.fillRoundedRectangle (grid.toFloat(), 6.0f);
    const float w = (float) grid.getWidth() / (float) kRitualSteps;
    for (int s = 0; s < kRitualSteps; ++s)
    {
        auto bar = juce::Rectangle<float> ((float) grid.getX() + w * (float) s, (float) grid.getY(), w, (float) grid.getHeight()).reduced (2.0f, 4.0f);
        const float v = proc.paramValue (ritualLaneStepPid (ln, s)), ch = proc.paramValue (ritualLaneChancePid (ln, s));
        const int rat = (int) proc.paramValue (ritualLaneRatchetPid (ln, s));
        const bool active = s < count, playing = active && s == shownStep;
        g.setColour (theme::line.withAlpha (active ? 0.9f : 0.35f));
        g.drawRoundedRectangle (bar, 3.0f, 1.0f);
        if (view == ViewRatchet)
        {
            // The level faintly behind; the ratchets as stacked blocks (1 to 4).
            g.setColour (colour.withAlpha (active ? 0.22f : 0.08f));
            g.fillRoundedRectangle (bar.withTop (bar.getBottom() - bar.getHeight() * v), 3.0f);
            const float bh = bar.getHeight() / 4.0f;
            g.setColour (theme::text.withAlpha (! active ? 0.15f : (playing ? 0.95f : 0.6f)));
            for (int k = 0; k < rat; ++k)
                g.fillRoundedRectangle (juce::Rectangle<float> (bar.getX(), bar.getBottom() - bh * (float) (k + 1), bar.getWidth(), bh).reduced (bar.getWidth() * 0.2f, 2.0f), 2.0f);
        }
        else if (view == ViewChance)
        {
            // The level stays faintly behind; the chance is drawn over it.
            g.setColour (colour.withAlpha (active ? 0.22f : 0.08f));
            g.fillRoundedRectangle (bar.withTop (bar.getBottom() - bar.getHeight() * v), 3.0f);
            g.setColour (chanceColour.withAlpha (! active ? 0.15f : (playing ? 0.95f : 0.55f)));
            g.fillRoundedRectangle (bar.withTop (bar.getBottom() - bar.getHeight() * ch).reduced (bar.getWidth() * 0.22f, 0.0f), 2.0f);
            if (active)
            {
                g.setFont (theme::font (9.0f));
                g.setColour (theme::textDim);
                g.drawText (juce::String ((int) std::lround (ch * 100.0f)), bar.removeFromBottom (14.0f).toNearestInt(), juce::Justification::centred);
            }
        }
        else
        {
            const bool skipped = playing && ! shownPlays;
            g.setColour (colour.withAlpha (! active ? 0.18f : (playing && ! skipped ? 1.0f : 0.6f)));
            g.fillRoundedRectangle (bar.withTop (bar.getBottom() - bar.getHeight() * v), 3.0f);
            if (skipped) { g.setColour (theme::text.withAlpha (0.8f)); g.drawRoundedRectangle (bar.reduced (1.0f), 3.0f, 1.5f); }
            // A ratcheted step: small ticks at the bottom, one per pulse.
            if (active && rat > 1)
            {
                g.setColour (theme::text.withAlpha (0.75f));
                const float tw = bar.getWidth() / (float) (rat * 2 + 1);
                for (int k = 0; k < rat; ++k)
                    g.fillRect (juce::Rectangle<float> (bar.getX() + tw * (float) (2 * k + 1), bar.getBottom() - 6.0f, tw, 3.0f));
            }
            // A step that can be skipped: a small ring at the top, fuller the likelier it plays.
            if (active && ch < 0.995f)
            {
                const auto dot = juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ bar.getCentreX(), bar.getY() + 8.0f });
                g.setColour (theme::text.withAlpha (0.7f));
                g.drawEllipse (dot, 1.0f);
                g.fillEllipse (dot.reduced (3.5f * (1.0f - ch)));
            }
        }
        // 1.9: a sliding step: an arrow from its top towards the next step's.
        if (((slides >> s) & 1) != 0)
        {
            const int nx = (s + 1) % std::max (1, count);
            const float v2 = proc.paramValue (ritualLaneStepPid (ln, nx));
            const float yTop = bar.getBottom() - bar.getHeight() * (view == ViewLevel ? v : 1.0f);
            const float yNext = bar.getBottom() - bar.getHeight() * (view == ViewLevel ? v2 : 1.0f);
            juce::Path arrow;
            arrow.startNewSubPath (bar.getX() + bar.getWidth() * 0.3f, yTop);
            arrow.lineTo (bar.getRight() + 3.0f, yNext);
            g.setColour (theme::text.withAlpha (active ? 0.9f : 0.3f));
            g.strokePath (arrow, juce::PathStrokeType (1.6f));
            g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre ({ bar.getRight() + 3.0f, yNext }));
        }
        if (s % 4 == 0)
        {
            g.setColour (theme::textDim);
            g.setFont (theme::font (9.5f));
            g.drawText (juce::String (s + 1), bar.withHeight (12.0f).translated (0.0f, -13.0f).toNearestInt(), juce::Justification::centredLeft);
        }
    }
    // The live source value (with Glide) as a line across the grid.
    if (view == ViewLevel)
    {
        const float live = ln == 0 ? proc.engine.feed.ritual.load() : proc.engine.feed.ritual2.load();
        g.setColour (theme::text.withAlpha (0.55f));
        const float y = (float) grid.getBottom() - 4.0f - live * ((float) grid.getHeight() - 8.0f);
        g.drawHorizontalLine ((int) y, (float) grid.getX() + 2.0f, (float) grid.getRight() - 2.0f);
    }
}

void RitualPanel::refresh()
{
    const int ln = lane();
    if (ln != shownLane) { showLane (ln); shownLane = ln; }
    (ln == 0 ? chip : chip2).refresh();
    ParamKnob* knobs[2][4] { { &steps, &glide, &swing, &slide }, { &steps2, &glide2, &swing2, &slide2 } };
    for (auto* k : knobs[ln]) k->refresh();
    const int step = ln == 0 ? proc.engine.feed.ritualStep.load() : proc.engine.feed.ritual2Step.load();
    const int count = (int) proc.paramValue (ritualLaneStepsPid (ln));
    const bool plays = proc.engine.feed.ritualPlays[(size_t) ln].load();
    bool changed = step != shownStep || count != shownSteps || plays != shownPlays;
    for (int s = 0; s < kRitualSteps; ++s)
    {
        const float v = proc.paramValue (ritualLaneStepPid (ln, s)), c = proc.paramValue (ritualLaneChancePid (ln, s));
        const float rt = proc.paramValue (ritualLaneRatchetPid (ln, s));
        changed |= std::abs (v - shownValue[(size_t) s]) > 1.0e-4f || std::abs (c - shownChance[(size_t) s]) > 1.0e-4f
                   || std::abs (rt - shownRatchet[(size_t) s]) > 1.0e-4f;
        shownValue[(size_t) s] = v;
        shownChance[(size_t) s] = c;
        shownRatchet[(size_t) s] = rt;
    }
    const int sl = (int) std::lround (proc.paramValue (ritualLaneSlidesPid (ln)));
    changed |= sl != shownSlides;
    shownSlides = sl;
    shownStep = step; shownSteps = count; shownPlays = plays;
    const float live = ln == 0 ? proc.engine.feed.ritual.load() : proc.engine.feed.ritual2.load();
    if (changed || live > 0.0f) repaint (grid.expanded (0, 14));
}

// =============================================================================
// ScenePads and ScenesPanel (1.6)
// =============================================================================
ScenePads::ScenePads (GhostProcessor& p, bool c) : proc (p), compact (c)
{
    setTooltip ("Scenes: click an empty pad to store the sound you hear; click a stored pad to switch to it "
                "(on the next beat or bar, as set in the Scenes tab). Right-click a pad to store over it or clear it.");
}

juce::Rectangle<float> ScenePads::padBounds (int k) const
{
    auto r = getLocalBounds().toFloat();
    if (compact)
    {
        r.removeFromLeft (62.0f);   // the "Scenes" caption
        const float w = r.getWidth() / (float) kNumScenes;
        return { r.getX() + w * (float) k, r.getY(), w, r.getHeight() };
    }
    const float w = r.getWidth() / 4.0f, h = r.getHeight() / 2.0f;
    return { r.getX() + w * (float) (k % 4), r.getY() + h * (float) (k / 4), w, h };
}

int ScenePads::padAt (juce::Point<int> pos) const
{
    for (int k = 0; k < kNumScenes; ++k) if (padBounds (k).contains (pos.toFloat())) return k;
    return -1;
}

void ScenePads::paint (juce::Graphics& g)
{
    const int active = proc.activeScene(), pending = proc.pendingScene();
    if (compact) theme::drawLabel (g, "Scenes", getLocalBounds().removeFromLeft (60), juce::Justification::centredRight);
    for (int k = 0; k < kNumScenes; ++k)
    {
        auto b = padBounds (k).reduced (compact ? 2.0f : 4.0f);
        const bool used = proc.sceneUsed (k);
        g.setColour (k == active ? theme::panelHi.brighter (0.08f) : theme::panelHi);
        g.fillRoundedRectangle (b, 6.0f);
        const bool lit = k == pending && (blink / 4) % 2 == 0;
        g.setColour (k == active ? theme::ecto : (lit ? theme::ecto.withAlpha (0.8f) : theme::line));
        g.drawRoundedRectangle (b, 6.0f, k == active || lit ? 1.8f : 1.0f);
        g.setColour (used ? theme::text : theme::textDim);
        g.setFont (theme::font (compact ? 12.0f : 18.0f, true));
        if (compact) { g.drawText (juce::String (k + 1), b, juce::Justification::centred); continue; }
        auto inner = b.reduced (10.0f, 8.0f);
        g.drawText (juce::String (k + 1), inner.removeFromTop (22.0f), juce::Justification::centredLeft);
        g.setFont (theme::font (11.5f));
        g.setColour (theme::textDim);
        g.drawFittedText (used ? proc.sceneName (k) : juce::String ("Empty: click to store"), inner.toNearestInt(), juce::Justification::topLeft, 2);
    }
}

void ScenePads::showMenu (int k)
{
    juce::PopupMenu m;
    m.addItem ("Store the current sound in Scene " + juce::String (k + 1), [this, k] { proc.storeScene (k); repaint(); });
    m.addItem ("Switch to Scene " + juce::String (k + 1), proc.sceneUsed (k), false, [this, k] { proc.recallScene (k); repaint(); });
    m.addItem ("Clear Scene " + juce::String (k + 1), proc.sceneUsed (k), false, [this, k] { proc.clearScene (k); repaint(); });
    // 1.8: copy to another pad, or swap with one.
    juce::PopupMenu copyTo, swapWith;
    for (int j = 0; j < kNumScenes; ++j)
    {
        if (j == k) continue;
        const juce::String label = "Scene " + juce::String (j + 1) + (proc.sceneUsed (j) ? "  (" + proc.sceneName (j) + ")" : juce::String ("  (empty)"));
        copyTo.addItem (label, [this, k, j] { proc.copyScene (k, j); repaint(); });
        swapWith.addItem (label, [this, k, j] { proc.swapScenes (k, j); repaint(); });
    }
    m.addSeparator();
    m.addSubMenu ("Copy Scene " + juce::String (k + 1) + " to", copyTo, proc.sceneUsed (k));
    m.addSubMenu ("Swap Scene " + juce::String (k + 1) + " with", swapWith);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
}

void ScenePads::mouseDown (const juce::MouseEvent& e)
{
    const int k = padAt (e.getPosition());
    if (k < 0) return;
    if (e.mods.isPopupMenu()) { showMenu (k); return; }
    if (proc.sceneUsed (k)) proc.recallScene (k);   // one click: switch
    else proc.storeScene (k);                      // one click: store
    repaint();
}

void ScenePads::refresh()
{
    const int a = proc.activeScene(), pend = proc.pendingScene();
    bool changed = a != shownActive || pend != shownPending;
    for (int k = 0; k < kNumScenes; ++k) { const bool u = proc.sceneUsed (k); changed |= u != shownUsed[(size_t) k]; shownUsed[(size_t) k] = u; }
    if (pend >= 0) { ++blink; changed = true; }
    shownActive = a; shownPending = pend;
    if (changed) repaint();
}

ScenesPanel::ScenesPanel (GhostProcessor& p) : proc (p), pads (p, false), morphPad (p), morphOn (p, SM_ON, "MORPH ON")
{
    addAndMakeVisible (pads);
    quant.addItemList ({ "Switch now", "On the next beat", "On the next bar" }, 1);
    quant.setSelectedItemIndex (juce::jlimit (0, 2, proc.ui.sceneQuant.load()), juce::dontSendNotification);
    quant.onChange = [this] { proc.ui.sceneQuant = juce::jmax (0, quant.getSelectedItemIndex()); };
    quant.setTooltip ("When a Scene switch happens: at once, or exactly on the next beat or bar of your project.");
    morph.addItemList ({ "Morph: off", "Morph: 1/4", "Morph: 1/2", "Morph: 1 bar", "Morph: 2 bars" }, 1);
    morph.setSelectedItemIndex (juce::jlimit (0, 4, proc.ui.sceneMorph.load()), juce::dontSendNotification);
    morph.onChange = [this] { proc.ui.sceneMorph = juce::jmax (0, morph.getSelectedItemIndex()); };
    morph.setTooltip ("Morph: the knobs glide to the new Scene over this time. Modules and switches change at the start, "
                      "through a short fade, so nothing clicks.");
    addAndMakeVisible (quant);
    addAndMakeVisible (morph);

    // 1.7: PADS | XY MORPH.
    for (auto* b : { &padsView, &morphView })
    {
        b->setClickingTogglesState (false);
        addAndMakeVisible (b);
    }
    padsView.setTooltip ("The eight Scene pads.");
    morphView.setTooltip ("Scene Morph: an XY pad that blends four Scenes, one in each corner.");
    padsView.onClick = [this] { showView (0); };
    morphView.onClick = [this] { showView (1); };
    addChildComponent (morphPad);
    addChildComponent (morphOn);
    morphOn.setTooltip ("Scene Morph on: the sound follows the dot between the four corners' Scenes. Off writes the morphed sound "
                        "to the controls (one undo step). Recalling a Scene switches it off.");
    static const char* kCorner[] = { "Top left", "Top right", "Bottom left", "Bottom right" };
    for (int c = 0; c < 4; ++c)
    {
        auto& box = corners[(size_t) c];
        box.setTooltip (juce::String ("The Scene in the ") + juce::String (kCorner[c]).toLowerCase() + " corner.");
        box.onChange = [this, c]
        {
            const int k = corners[(size_t) c].getSelectedItemIndex();
            if (k >= 0) proc.setParamValue (smCornerPid (c), (float) (k + 1));
        };
        addChildComponent (box);
    }
    fillCornerMenus();
    showView (proc.ui.scenesView.load());
}

void ScenesPanel::fillCornerMenus()
{
    juce::StringArray names;
    for (int k = 0; k < kNumScenes; ++k)
        names.add (juce::String (k + 1) + ": " + (proc.sceneUsed (k) ? (proc.sceneName (k).isNotEmpty() ? proc.sceneName (k) : juce::String ("Stored")) : juce::String ("empty")));
    if (names != shownNames)
    {
        shownNames = names;
        for (auto& box : corners) { box.clear (juce::dontSendNotification); box.addItemList (names, 1); }
    }
    for (int c = 0; c < 4; ++c)
    {
        const int k = juce::jlimit (1, kNumScenes, (int) std::lround (proc.paramValue (smCornerPid (c)))) - 1;
        if (corners[(size_t) c].getSelectedItemIndex() != k) corners[(size_t) c].setSelectedItemIndex (k, juce::dontSendNotification);
    }
}

void ScenesPanel::showView (int v)
{
    proc.ui.scenesView = juce::jlimit (0, 1, v);
    const bool xy = proc.ui.scenesView.load() == 1;
    padsView.setToggleState (! xy, juce::dontSendNotification);
    morphView.setToggleState (xy, juce::dontSendNotification);
    pads.setVisible (! xy);
    quant.setVisible (! xy);
    morph.setVisible (! xy);
    morphPad.setVisible (xy);
    morphOn.setVisible (xy);
    for (auto& box : corners) box.setVisible (xy);
    repaint();
}

void ScenesPanel::resized()
{
    auto r = getLocalBounds().reduced (10, 6);
    auto head = r.removeFromTop (22);
    morphView.setBounds (head.removeFromRight (84).reduced (0, 1));
    head.removeFromRight (4);
    padsView.setBounds (head.removeFromRight (56).reduced (0, 1));
    auto controls = r.removeFromBottom (34);
    quant.setBounds (controls.removeFromLeft (controls.getWidth() / 2).reduced (4, 4));
    morph.setBounds (controls.reduced (4, 4));
    // The XY view: the pad on the left, MORPH ON and the corner choices on the right.
    auto xy = getLocalBounds().reduced (10, 6).withTrimmedTop (28).withTrimmedBottom (22);
    auto side = xy.removeFromRight (150);
    xy.removeFromRight (8);
    morphPad.setBounds (xy);
    morphOn.setBounds (side.removeFromTop (30).reduced (0, 2));
    side.removeFromTop (12);
    for (auto& box : corners)
    {
        side.removeFromTop (16);   // its caption (painted)
        box.setBounds (side.removeFromTop (26).reduced (0, 1));
        side.removeFromTop (4);
    }
    r.removeFromBottom (24);
    pads.setBounds (r);
}

void ScenesPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().reduced (10, 6);
    const bool xy = proc.ui.scenesView.load() == 1;
    theme::drawLabel (g, xy ? "Scene Morph: blend four Scenes" : "Scenes: click an empty pad to store, a stored one to switch",
                      r.removeFromTop (18).withTrimmedRight (150));
    if (! xy)
    {
        auto hint = getLocalBounds().reduced (10, 6).removeFromBottom (58).removeFromTop (22);
        theme::drawLabel (g, "Right-click a pad to store over it or clear it", hint);
        return;
    }
    static const char* kCorner[] = { "Top left", "Top right", "Bottom left", "Bottom right" };
    for (int c = 0; c < 4; ++c)
        theme::drawLabel (g, kCorner[c], corners[(size_t) c].getBounds().translated (0, -16).withHeight (16));
    theme::drawLabel (g, "Knobs blend; modules follow the nearest corner",
                      getLocalBounds().reduced (10, 6).removeFromBottom (18));
}

void ScenesPanel::refresh()
{
    pads.refresh();
    if (quant.getSelectedItemIndex() != proc.ui.sceneQuant.load()) quant.setSelectedItemIndex (proc.ui.sceneQuant.load(), juce::dontSendNotification);
    if (morph.getSelectedItemIndex() != proc.ui.sceneMorph.load()) morph.setSelectedItemIndex (proc.ui.sceneMorph.load(), juce::dontSendNotification);
    if (proc.ui.scenesView.load() == 1)
    {
        fillCornerMenus();
        morphPad.refresh();
    }
}

// ---- MorphPad (1.7) ---------------------------------------------------------------------
MorphPad::MorphPad (GhostProcessor& p) : proc (p)
{
    setTooltip ("Drag between the four Scenes. Your DAW can automate Scene Morph X and Y, and a mod route "
                "(a Wanderer, Ritual, the mod wheel) can move them too.");
}

juce::Rectangle<float> MorphPad::padArea() const { return getLocalBounds().toFloat().reduced (2.0f); }

void MorphPad::paint (juce::Graphics& g)
{
    const auto area = padArea();
    const bool on = proc.paramValue (SM_ON) >= 0.5f;
    g.setColour (theme::panelHi);
    g.fillRoundedRectangle (area, 8.0f);
    g.setColour (theme::line);
    g.drawRoundedRectangle (area, 8.0f, 1.0f);
    const auto inner = area.reduced (14.0f);
    for (int k = 1; k < 4; ++k)
    {
        const float fx = inner.getX() + inner.getWidth() * (float) k / 4.0f, fy = inner.getY() + inner.getHeight() * (float) k / 4.0f;
        g.drawLine (fx, inner.getY(), fx, inner.getBottom(), k == 2 ? 1.0f : 0.5f);
        g.drawLine (inner.getX(), fy, inner.getRight(), fy, k == 2 ? 1.0f : 0.5f);
    }
    // The corners: their Scene, and which one the modules come from now.
    const int nearest = proc.engine.morphNearest();
    const juce::Point<float> cp[4] = { inner.getTopLeft(), inner.getTopRight(), inner.getBottomLeft(), inner.getBottomRight() };
    for (int c = 0; c < 4; ++c)
    {
        const int k = juce::jlimit (1, kNumScenes, (int) std::lround (proc.paramValue (smCornerPid (c)))) - 1;
        const bool used = proc.sceneUsed (k);
        const bool lit = on && c == nearest;
        g.setColour (lit ? theme::ecto : (used ? theme::textDim : theme::line));
        g.fillEllipse (juce::Rectangle<float> (18.0f, 18.0f).withCentre (cp[c]));
        g.setColour (lit ? theme::bg : theme::panel);
        g.setFont (theme::font (11.0f, true));
        g.drawText (juce::String (k + 1), juce::Rectangle<float> (18.0f, 18.0f).withCentre (cp[c]), juce::Justification::centred);
        const auto label = used ? proc.sceneName (k) : juce::String ("empty");
        g.setColour (used ? theme::text : theme::textDim);
        g.setFont (theme::font (11.0f));
        const bool left = c % 2 == 0, top = c < 2;
        auto box = juce::Rectangle<float> (inner.getWidth() * 0.45f, 16.0f)
                       .withPosition (left ? cp[c].x + 12.0f : cp[c].x - 12.0f - inner.getWidth() * 0.45f, top ? cp[c].y + 10.0f : cp[c].y - 26.0f);
        g.drawFittedText (label, box.toNearestInt(), left ? juce::Justification::centredLeft : juce::Justification::centredRight, 1);
    }
    // The dot: where the sound is (with its modulation); a ring where you put it.
    const auto& f = proc.engine.feed;
    const float ex = f.effNorm[SM_X].load(), ey = f.effNorm[SM_Y].load();
    const float bx = proc.paramValue (SM_X), by = proc.paramValue (SM_Y);
    const auto at = [&inner] (float x, float y) { return juce::Point<float> (inner.getX() + x * inner.getWidth(), inner.getY() + y * inner.getHeight()); };
    g.setColour (theme::ecto.withAlpha (on ? 0.5f : 0.25f));
    g.drawEllipse (juce::Rectangle<float> (22.0f, 22.0f).withCentre (at (bx, by)), 1.5f);
    g.setColour (on ? theme::ecto : theme::textDim);
    g.fillEllipse (juce::Rectangle<float> (14.0f, 14.0f).withCentre (at (ex, ey)));
    if (! on)
    {
        g.setColour (theme::textDim);
        g.setFont (theme::font (12.0f, true));
        g.drawText ("Switch MORPH ON to play the four Scenes", inner.toNearestInt(), juce::Justification::centred);
    }
}

void MorphPad::moveTo (juce::Point<float> pos)
{
    const auto inner = padArea().reduced (14.0f);
    const float x = juce::jlimit (0.0f, 1.0f, (pos.x - inner.getX()) / inner.getWidth());
    const float y = juce::jlimit (0.0f, 1.0f, (pos.y - inner.getY()) / inner.getHeight());
    for (auto [pid, v] : { std::pair<int, float> { SM_X, x }, { SM_Y, y } })
        if (auto* prm = proc.state.getParameter (spec (pid).id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v));
    repaint();
}

void MorphPad::mouseDown (const juce::MouseEvent& e)
{
    for (int pid : { SM_X, SM_Y }) if (auto* prm = proc.state.getParameter (spec (pid).id)) prm->beginChangeGesture();
    dragging = true;
    moveTo (e.position);
}

void MorphPad::mouseDrag (const juce::MouseEvent& e) { if (dragging) moveTo (e.position); }

void MorphPad::mouseUp (const juce::MouseEvent&)
{
    if (! dragging) return;
    dragging = false;
    for (int pid : { SM_X, SM_Y }) if (auto* prm = proc.state.getParameter (spec (pid).id)) prm->endChangeGesture();
}

void MorphPad::mouseDoubleClick (const juce::MouseEvent&)
{
    for (int pid : { SM_X, SM_Y }) proc.setParamValue (pid, 0.5f);
    repaint();
}

void MorphPad::refresh()
{
    const auto& f = proc.engine.feed;
    const float x = f.effNorm[SM_X].load(), y = f.effNorm[SM_Y].load();
    const int n = proc.engine.morphNearest();
    const bool on = proc.paramValue (SM_ON) >= 0.5f;
    if (std::abs (x - shownX) > 1.0e-3f || std::abs (y - shownY) > 1.0e-3f || n != shownNearest || on != shownOn)
    {
        shownX = x; shownY = y; shownNearest = n; shownOn = on;
        repaint();
    }
}

// =============================================================================
// SlotMixPanel (Easy view)
// =============================================================================
namespace
{
    /** The Mix parameter of a module type (every module has one), or -1. */
    int mixPidFor (int type)
    {
        if (type <= MT_None) return -1;
        for (int pid : paramsForModule (type))
            if (juce::String (spec (pid).id).endsWith ("_mix")) return pid;
        return -1;
    }
}

SlotMixPanel::SlotMixPanel (GhostProcessor& p) : proc (p)
{
    shownType.fill (-1);
}

void SlotMixPanel::rebuild (int slot)
{
    const int type = (int) proc.paramValue (slotTypePid (slot));
    shownType[(size_t) slot] = type;
    knobs[(size_t) slot].reset();
    if (const int pid = mixPidFor (type); pid >= 0)
    {
        knobs[(size_t) slot] = std::make_unique<ParamKnob> (proc, pid, juce::String (moduleInfo (type).name));
        addAndMakeVisible (*knobs[(size_t) slot]);
    }
    resized();
    repaint();
}

void SlotMixPanel::resized()
{
    auto r = getLocalBounds().reduced (12, 8);
    r.removeFromTop (18);
    const int w = r.getWidth() / kNumSlots;
    for (int s = 0; s < kNumSlots; ++s)
        if (knobs[(size_t) s] != nullptr)
            knobs[(size_t) s]->setBounds (r.getX() + s * w + (w - std::min (w, 104)) / 2, r.getY(), std::min (w, 104), r.getHeight());
}

void SlotMixPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().reduced (12, 8);
    theme::drawLabel (g, "Slot mix: how much of each effect you hear", r.removeFromTop (16));
    const int w = r.getWidth() / kNumSlots;
    for (int s = 0; s < kNumSlots; ++s)
    {
        auto cell = juce::Rectangle<int> (r.getX() + s * w, r.getY(), w, r.getHeight());
        g.setColour (theme::textDim);
        g.setFont (theme::font (11.0f, true));
        g.drawText (juce::String (s + 1), cell.removeFromTop (14).withTrimmedLeft (6), juce::Justification::centredLeft);
        if (knobs[(size_t) s] == nullptr)
            theme::drawLabel (g, "Empty", cell, juce::Justification::centred);
        if (s > 0)
        {
            g.setColour (theme::line);
            g.drawVerticalLine (cell.getX(), (float) cell.getY() + 10.0f, (float) cell.getBottom() - 10.0f);
        }
    }
}

void SlotMixPanel::refresh()
{
    for (int s = 0; s < kNumSlots; ++s)
    {
        if ((int) proc.paramValue (slotTypePid (s)) != shownType[(size_t) s]) rebuild (s);
        if (knobs[(size_t) s] != nullptr) knobs[(size_t) s]->refresh();
    }
}

// =============================================================================
// FxPanel
// =============================================================================
FxPanel::FxPanel (GhostProcessor& p)
    : proc (p), manifest (p, GL_MANIFEST, "Manifest", true), manifestMode (p, GL_MANIFEST_MODE, "-"),
      rewindLen (p, FX_REWIND_LEN, "Rewind"), spiritRate (p, FX_SPIRIT_RATE, "Spirit Box")
{
    manifest.setTooltip ("Manifest: one knob that possesses everything. Feedback climbs, the shadow drops an octave, "
                         "the stereo field opens to 200% and the spectral tail hangs forever. Drag a mod source onto it for build-ups.");
    addAndMakeVisible (manifest);
    manifestMode.box.setTooltip ("Manifest Mode. Classic: Manifest drives its fixed targets (feedback, octave, width, endless tails). "
                                 "Routes Only: Manifest does only what you route it to in the Matrix (drag the MANIFEST chip onto any knob).");
    addAndMakeVisible (manifestMode);
    struct Def { int pid; const char* title; const char* hint; juce::Colour c; };
    const Def defs[] = {
        { FX_BANISH, "Banish", "Sucks the tail out with a reverse swell over one beat, then silence. A drop transition.", theme::danger },
        { FX_POSSESS, "Possess", "Throws Manifest to 100% while held, then snaps back.", theme::manifest },
        { FX_GRAB, "Grave Grab", "Freezes the current moment while held, then lets it decay.", theme::mist },
        { FX_SPIRIT, "Spirit Box", "Radio-scan through the sound in beat-synced steps, with static.", theme::sourceColour (MS_Spectral) },
        { FX_REWIND, "Rewind", "Replays the last beat (or 1/2 or 2) backwards while held.", theme::spirit },
    };
    for (auto& d : defs)
        addAndMakeVisible (pads.add (new HoldPad (p, d.pid, d.title, d.hint, d.c)));
    addAndMakeVisible (rewindLen);
    addAndMakeVisible (spiritRate);
}

void FxPanel::resized()
{
    auto r = getLocalBounds().reduced (12, 8);
    r.removeFromTop (16);
    if (getHeight() > 250)
    {
        // Tall (Easy view): a big Manifest on top, the pads two by two underneath.
        manifestMode.setVisible (false);   // a Pro control
        manifest.setBounds (r.removeFromTop (150).withSizeKeepingCentre (150, 150));
        r.removeFromTop (22);
        const int rowH = r.getHeight() / 3, colW = r.getWidth() / 2;
        for (int i = 0; i < 5; ++i)
            pads[i]->setBounds (r.getX() + (i % 2) * colW, r.getY() + (i / 2) * rowH, colW, rowH - 6);
        auto combos = juce::Rectangle<int> (r.getX() + colW, r.getY() + 2 * rowH, colW, rowH - 6).reduced (3, 0);
        rewindLen.setBounds (combos.removeFromTop (combos.getHeight() / 2));
        spiritRate.setBounds (combos);
        for (int i = 0; i < 5; ++i) pads[i]->setBounds (pads[i]->getBounds().reduced (3, 0));
        return;
    }
    {
        auto col = r.removeFromLeft (118);
        manifestMode.setVisible (true);
        manifestMode.setBounds (col.removeFromBottom (22).reduced (4, 0));
        col.removeFromBottom (2);
        manifest.setBounds (col);
    }
    r.removeFromLeft (10);
    // Three pads on top; two pads plus the two option boxes underneath.
    const int padW = r.getWidth() / 3;
    auto top = r.removeFromTop (r.getHeight() * 2 / 5), bottom = r.withTrimmedTop (6);
    for (int i = 0; i < 3; ++i) pads[i]->setBounds (top.removeFromLeft (padW).reduced (3, 0));
    pads[3]->setBounds (bottom.removeFromLeft (padW).reduced (3, 0));
    pads[4]->setBounds (bottom.removeFromLeft (padW).reduced (3, 0));
    auto combos = bottom.reduced (3, 0);
    rewindLen.setBounds (combos.removeFromTop (combos.getHeight() / 2));
    spiritRate.setBounds (combos);
}

void FxPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().reduced (12, 8);
    auto head = r.removeFromTop (14);
    if (getHeight() > 250)
    {
        theme::drawLabel (g, "Manifest", head, juce::Justification::centredLeft, theme::manifest);
        theme::drawLabel (g, "Special FX (hold; right-click latches)", r.withTrimmedTop (152).removeFromTop (16));
        return;
    }
    theme::drawLabel (g, "Manifest", head.removeFromLeft (118), juce::Justification::centredLeft, theme::manifest);
    head.removeFromLeft (10);
    theme::drawLabel (g, "Special FX (hold; right-click latches)", head);
}

void FxPanel::refresh()
{
    manifest.refresh();
    for (auto* p : pads) p->refresh();
}

// =============================================================================
// OutputPanel
// =============================================================================
OutputPanel::OutputPanel (GhostProcessor& p)
    : proc (p), tilt (p, GL_TILT), mix (p, GL_MIX, "Mix"), output (p, GL_OUTPUT, "Output")
{
    mix.setTooltip ("Global dry/wet. With Afterlife on, the wet only comes through in the silence.");
    addAndMakeVisible (tilt);
    addAndMakeVisible (mix);
    addAndMakeVisible (output);
    addAndMakeVisible (inMeter);
    addAndMakeVisible (outMeter);
}

void OutputPanel::resized()
{
    auto r = getLocalBounds().reduced (12, 6);
    r.removeFromTop (18);
    auto meters = r.removeFromRight (48);
    r.removeFromBottom (14);
    inMeter.setBounds (meters.removeFromLeft (14).withTrimmedBottom (16).translated (4, 0));
    meters.removeFromLeft (12);
    outMeter.setBounds (meters.removeFromLeft (14).withTrimmedBottom (16).translated (4, 0));
    for (auto* k : { &tilt, &mix, &output })
        k->setBounds (r.removeFromLeft (r.getWidth() / (k == &tilt ? 3 : (k == &mix ? 2 : 1))));
}

void OutputPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().reduced (12, 6);
    theme::drawLabel (g, "Output", r.removeFromTop (16));
    auto meters = r.removeFromRight (48);
    auto ml = meters.removeFromBottom (14);
    g.setColour (theme::textDim);
    g.setFont (theme::font (10.0f, true));
    g.drawText ("IN", ml.removeFromLeft (22), juce::Justification::centred);
    g.drawText ("OUT", ml, juce::Justification::centred);
    auto info = r.removeFromBottom (14);
    const int lat = proc.engine.feed.latency.load();
    const double ms = proc.getSampleRate() > 0 ? lat / proc.getSampleRate() * 1000.0 : 0.0;
    g.setFont (theme::font (11.0f));
    g.drawText ("Latency " + juce::String (ms, 1) + " ms", info, juce::Justification::centredLeft);
    if (shownGr > 0.01f)
    {
        g.setColour (theme::danger);
        g.drawText ("Limiting " + juce::String (-20.0f * std::log10 (1.0f - shownGr), 1) + " dB", info, juce::Justification::centredRight);
    }
}

void OutputPanel::refresh()
{
    for (auto* k : { &tilt, &mix, &output }) k->refresh();
    auto& f = proc.engine.feed;
    inMeter.setLevel (f.inLevel.load());
    outMeter.setLevel (f.outLevel.load());
    const float gr = f.gainReduction.load();
    const int lat = f.latency.load();
    if (std::abs (gr - shownGr) > 0.01f || lat != shownLatency)
    {
        shownGr = gr; shownLatency = lat;
        repaint (getLocalBounds().removeFromBottom (24));
    }
}

// =============================================================================
// TopBar
// =============================================================================
// =============================================================================
// Favourites (1.6)
// =============================================================================
juce::StringArray favouritePresets()
{
    juce::PropertiesFile f (theme::settingsOptions());
    return juce::StringArray::fromLines (f.getValue ("favouritePresets"));
}

bool isFavouritePreset (const juce::String& name) { return favouritePresets().contains (name); }

void setFavouritePreset (const juce::String& name, bool favourite)
{
    auto list = favouritePresets();
    list.removeEmptyStrings();
    if (favourite) list.addIfNotAlreadyThere (name);
    else list.removeString (name);
    juce::PropertiesFile f (theme::settingsOptions());
    f.setValue ("favouritePresets", list.joinIntoString ("\n"));
    f.saveIfNeeded();
}

// =============================================================================
// PresetBrowser (1.5): type to filter every preset by name and category
// =============================================================================
namespace
{
class PresetBrowser final : public juce::Component, private juce::ListBoxModel, private juce::TextEditor::Listener
{
public:
    explicit PresetBrowser (GhostProcessor& p, const juce::String& query = {}) : proc (p)
    {
        search.setText (query, false);
        const auto& list = factoryPresets();
        for (int i = 0; i < (int) list.size(); ++i) all.push_back ({ list[(size_t) i].name, list[(size_t) i].category, i, {}, presetTags (list[(size_t) i]) });
        for (auto& f : proc.userPresets()) all.push_back ({ f.getFileNameWithoutExtension(), "User", -1, f, presetTagsFor (proc.presetPlain (f.getFileNameWithoutExtension())) });
        // 1.8: tag chips. Chosen chips must all match (and the search text, and FAVOURITES).
        for (auto& t : allPresetTags())
        {
            auto* chip = tagChips.add (new juce::TextButton (t.toUpperCase()));
            chip->setClickingTogglesState (true);
            chip->setTooltip ("Show presets tagged " + t + " (with every other chip you pick). Tags come from what each preset does.");
            chip->getProperties().set ("tag", t);
            chip->onClick = [this] { filter(); };
            addAndMakeVisible (chip);
        }
        search.setTextToShowWhenEmpty ("Search presets (name or category)", theme::textDim);
        search.setColour (juce::TextEditor::backgroundColourId, theme::panelHi);
        search.setColour (juce::TextEditor::textColourId, theme::text);
        search.setColour (juce::TextEditor::outlineColourId, theme::line);
        search.setColour (juce::TextEditor::focusedOutlineColourId, theme::ecto);
        search.addListener (this);
        list_.setModel (this);
        list_.setRowHeight (24);
        list_.setColour (juce::ListBox::backgroundColourId, theme::panel);
        favs.setClickingTogglesState (true);
        favs.setTooltip ("Show only your favourites. Click the star beside a preset to add or remove it.");
        favs.onClick = [this] { filter(); };
        favourites = favouritePresets();
        addAndMakeVisible (favs);
        folder.setTooltip ("Open the folder where your own presets are saved.");
        folder.onClick = [] { userPresetFolder().createDirectory(); userPresetFolder().startAsProcess(); };
        for (auto* c : std::initializer_list<juce::Component*> { &search, &list_, &folder }) addAndMakeVisible (c);
        filter();
        setSize (420, 500);
    }

    void visibilityChanged() override
    {
        if (isShowing()) juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<juce::TextEditor> (&search)] { if (safe) safe->grabKeyboardFocus(); });
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8);
        auto top = r.removeFromTop (28);
        favs.setBounds (top.removeFromRight (104).reduced (0, 1));
        top.removeFromRight (6);
        search.setBounds (top);
        r.removeFromTop (6);
        // 1.8: the tag chips, in two rows.
        for (int row = 0, first = 0; row < 2; ++row)
        {
            const int count = row == 0 ? 6 : tagChips.size() - 6;
            auto line = r.removeFromTop (22);
            for (int i = 0; i < count; ++i)
                tagChips[first + i]->setBounds (line.removeFromLeft (line.getWidth() / (count - i)).reduced (2, 0));
            first += count;
            r.removeFromTop (4);
        }
        r.removeFromTop (2);
        folder.setBounds (r.removeFromBottom (26).removeFromRight (190));
        r.removeFromBottom (6);
        list_.setBounds (r);
    }

    void paint (juce::Graphics& g) override { g.fillAll (theme::panel); }

private:
    struct Entry { juce::String name, category; int factory; juce::File file; juce::StringArray tags; };

    void filter()
    {
        shown.clear();
        const auto words = juce::StringArray::fromTokens (search.getText().trim(), " ", "");
        for (int i = 0; i < (int) all.size(); ++i)
        {
            bool ok = true;
            const auto& e = all[(size_t) i];
            for (auto& w : words)
                ok &= e.name.containsIgnoreCase (w) || e.category.containsIgnoreCase (w) || e.tags.contains (w, true);   // 1.8: a tag typed works too
            if (favs.getToggleState()) ok &= favourites.contains (e.name);
            for (auto* chip : tagChips)
                if (chip->getToggleState()) ok &= e.tags.contains (chip->getProperties()["tag"].toString());
            if (ok) shown.push_back (i);
        }
        list_.updateContent();
        list_.repaint();
        const auto current = proc.getPresetName();
        for (int r = 0; r < (int) shown.size(); ++r)
            if (all[(size_t) shown[(size_t) r]].name == current) { list_.selectRow (r, false, true); return; }
        if (! shown.empty() && words.size() > 0) list_.selectRow (0, false, true);
    }

    void load (int row, bool close)
    {
        if (! juce::isPositiveAndBelow (row, (int) shown.size())) return;
        const auto& e = all[(size_t) shown[(size_t) row]];
        if (e.factory >= 0) proc.loadFactoryPreset (e.factory);
        else proc.loadUserPreset (e.file);
        list_.repaint();
        if (close)
            if (auto* box = findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
    }

    // ListBoxModel
    int getNumRows() override { return (int) shown.size(); }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        if (! juce::isPositiveAndBelow (row, (int) shown.size())) return;
        const auto& e = all[(size_t) shown[(size_t) row]];
        if (selected) { g.setColour (theme::panelHi); g.fillRect (0, 0, w, h); }
        const bool current = e.name == proc.getPresetName();
        // The star: filled for a favourite.
        juce::Path star;
        star.addStar ({ 13.0f, (float) h * 0.5f }, 5, 3.0f, 7.0f, 0.0f);
        if (favourites.contains (e.name)) { g.setColour (theme::ecto); g.fillPath (star); }
        else { g.setColour (theme::textDim); g.strokePath (star, juce::PathStrokeType (1.0f)); }
        g.setColour (current ? theme::ecto : theme::text);
        g.setFont (theme::font (13.0f, current));
        g.drawText (e.name, 28, 0, w - 178, h, juce::Justification::centredLeft, true);
        g.setColour (theme::textDim);
        g.setFont (theme::font (11.0f));
        g.drawText (e.category, w - 150, 0, 142, h, juce::Justification::centredRight, true);
        // 1.8: its tags, small, after the name.
        g.setFont (theme::font (10.0f));
        const int nameW = juce::jmin (w - 178, (int) std::ceil (juce::TextLayout::getStringWidth (theme::font (13.0f, current), e.name)) + 10);
        g.drawText (e.tags.joinIntoString (" . ").toLowerCase(), 28 + nameW, 0, w - 178 - nameW, h, juce::Justification::centredLeft, true);
    }
    void listBoxItemClicked (int row, const juce::MouseEvent& e) override
    {
        if (e.x < 26 && juce::isPositiveAndBelow (row, (int) shown.size()))
        {
            // The star column: add or remove a favourite (does not load the preset).
            const auto& name = all[(size_t) shown[(size_t) row]].name;
            const bool fav = ! favourites.contains (name);
            setFavouritePreset (name, fav);
            favourites = favouritePresets();
            if (favs.getToggleState()) filter(); else list_.repaint();
            return;
        }
        load (row, false);   // one click: hear it
    }
    void returnKeyPressed (int row) override { load (row, true); }

    // TextEditor::Listener
    void textEditorTextChanged (juce::TextEditor&) override { filter(); }
    void textEditorReturnKeyPressed (juce::TextEditor&) override { load (list_.getSelectedRow(), true); }
    void textEditorEscapeKeyPressed (juce::TextEditor&) override
    {
        if (auto* box = findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
    }
    bool keyPressed (const juce::KeyPress& k) override
    {
        // Up and Down move through the results while typing.
        if (k == juce::KeyPress::upKey || k == juce::KeyPress::downKey)
        {
            const int next = juce::jlimit (0, (int) shown.size() - 1, list_.getSelectedRow() + (k == juce::KeyPress::upKey ? -1 : 1));
            list_.selectRow (next);
            return true;
        }
        return false;
    }

    GhostProcessor& proc;
    juce::TextEditor search;
    juce::ListBox list_;
    juce::TextButton folder { "OPEN USER PRESET FOLDER" }, favs { "FAVOURITES" };
    juce::StringArray favourites;
    juce::OwnedArray<juce::TextButton> tagChips;   // 1.8
    std::vector<Entry> all;
    std::vector<int> shown;
public:
    int resultCount() const { return (int) shown.size(); }
};
} // namespace

std::unique_ptr<juce::Component> makePresetBrowser (GhostProcessor& p, const juce::String& query)
{
    return std::make_unique<PresetBrowser> (p, query);
}

TopBar::TopBar (GhostProcessor& p) : proc (p), afterlife (p, GL_AFTERLIFE, "AFTERLIFE")
{
    for (auto* b : { &prev, &next, &presetButton, &save, &slotA, &slotB, &copy, &reseed, &settings, &easyButton, &proButton })
        addAndMakeVisible (b);
    addAndMakeVisible (afterlife);
    prev.onClick = [this] { step (-1); };
    next.onClick = [this] { step (1); };
    // 1.5: a click opens the search browser; a right-click opens the category menu, as before.
    presetButton.onClick = [this]
    {
        // Inside the editor: it takes the editor's look (and theme) and closes with it.
        auto* top = getTopLevelComponent();
        juce::CallOutBox::launchAsynchronously (makePresetBrowser (proc), top->getLocalArea (&presetButton, presetButton.getLocalBounds()), top);
    };
    presetButton.setComponentID ("presetButton");
    presetButton.setTooltip ("Presets: click to search by name or category (one click on a result plays it, Enter closes). Right-click for the category menu.");
    presetButton.addMouseListener (&presetRightClick, false);
    presetRightClick.onRightClick = [this] { showPresetMenu(); };
    save.onClick = [this] { savePreset(); };

    // A/B compare + morph. The slots and the morph position are session state
    // (saved with the project), never part of a preset.
    for (auto* b : { &slotA, &slotB })
    {
        b->setRadioGroupId (0xAB);
        b->setClickingTogglesState (true);
    }
    slotA.setTooltip ("Sound A. Switch between A and B to compare two versions of your sound.");
    slotB.setTooltip ("Sound B. The first visit starts as a copy of A, so nothing is lost.");
    slotA.onClick = [this] { proc.selectSlot (0); };
    slotB.onClick = [this] { proc.selectSlot (1); };
    copy.setTooltip ("Copy the sound you hear into the other slot.");
    copy.onClick = [this] { proc.copyActiveToOtherSlot(); };
    morph.setSliderStyle (juce::Slider::LinearHorizontal);
    morph.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    morph.setRange (0.0, 1.0);
    morph.setDoubleClickReturnValue (true, 0.0);
    morph.setTooltip ("Morph: blends every control between A (left) and B (right). Switches and module choices flip halfway.");
    morph.onValueChange = [this] { if (morph.isMouseButtonDown()) proc.morph ((float) morph.getValue()); };
    addAndMakeVisible (morph);

    afterlife.setTooltip ("Afterlife: the effects only come through when you stop playing. The ghost lives in the silence.");
    reseed.setTooltip ("New seed: every random choice (Wanderers, grains, bursts) changes, and renders stay repeatable.");
    reseed.onClick = [this]
    {
        const int seed = (int) proc.paramValue (GL_SEED);
        proc.setParamValue (GL_SEED, (float) (1 + (int) (rng::hash ((uint32_t) seed, 0x5EEDu) % 9999u)));
    };

    // Easy / Pro: a view choice, saved with the session, not automatable.
    for (auto* b : { &easyButton, &proButton })
    {
        b->setRadioGroupId (0xE5);
        b->setClickingTogglesState (true);
    }
    easyButton.setTooltip ("Easy: the Room, Manifest, the special FX and one Mix knob per slot.");
    proButton.setTooltip ("Pro: every control, including each module's panel, the Spirit Board, Haunt and the mod matrix.");
    auto setMode = [this] (bool pro)
    {
        if (proc.ui.proMode == pro) return;
        proc.ui.proMode = pro;
        if (onModeChanged) onModeChanged();
    };
    easyButton.onClick = [setMode] { setMode (false); };
    proButton.onClick = [setMode] { setMode (true); };
    settings.onClick = [this] { showSettings(); };
}

void TopBar::resized()
{
    auto r = getLocalBounds().reduced (12, 12);
    r.removeFromLeft (190);
    prev.setBounds (r.removeFromLeft (28));
    r.removeFromLeft (4);
    presetButton.setBounds (r.removeFromLeft (172));
    r.removeFromLeft (4);
    next.setBounds (r.removeFromLeft (28));
    r.removeFromLeft (6);
    save.setBounds (r.removeFromLeft (52));
    r.removeFromLeft (14);
    slotA.setBounds (r.removeFromLeft (30));
    r.removeFromLeft (3);
    slotB.setBounds (r.removeFromLeft (30));
    r.removeFromLeft (5);
    copy.setBounds (r.removeFromLeft (50));
    r.removeFromLeft (8);
    morph.setBounds (r.removeFromLeft (96).withTrimmedTop (12).translated (0, 2));

    settings.setBounds (r.removeFromRight (84));
    r.removeFromRight (8);
    proButton.setBounds (r.removeFromRight (46));
    easyButton.setBounds (r.removeFromRight (50));
    r.removeFromRight (10);
    reseed.setBounds (r.removeFromRight (68));
    r.removeFromRight (70); // seed readout
    afterlife.setBounds (r.removeFromRight (92));
}

void TopBar::paint (juce::Graphics& g)
{
    g.fillAll (theme::bg);
    g.setColour (theme::line);
    g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
    // Wordmark with a soft ectoplasm glow.
    auto mark = getLocalBounds().reduced (14, 8).removeFromLeft (186);
    g.setFont (theme::font (26.0f, true));
    for (int i = 3; i >= 1; --i)
    {
        g.setColour (theme::ecto.withAlpha (0.07f));
        g.drawText ("GHOST", mark.expanded (i, 0), juce::Justification::centredLeft);
    }
    g.setColour (theme::text);
    g.drawText ("GHOST", mark, juce::Justification::centredLeft);
    g.setColour (theme::textDim);
    g.setFont (theme::font (11.0f, true));
    g.drawText ("LOWKEI AUDIO", mark.withTrimmedLeft (96), juce::Justification::centredLeft);
    // Morph label above its slider, and the seed readout.
    theme::drawLabel (g, "Morph A-B", morph.getBounds().withY (8).withHeight (14), juce::Justification::centred, theme::textDim, 10.0f);
    auto seedArea = reseed.getBounds().translated (-70, 0).withWidth (66);
    theme::drawLabel (g, "Seed " + juce::String ((int) proc.paramValue (GL_SEED)), seedArea, juce::Justification::centredRight, theme::text);
}

void TopBar::refresh()
{
    const auto name = proc.getPresetName();
    if (name != shownPreset) { shownPreset = name; presetButton.setButtonText (name); }
    const int seed = (int) proc.paramValue (GL_SEED);
    if (seed != shownSeed) { shownSeed = seed; repaint(); }
    if (proc.getActiveSlot() != shownSlot)
    {
        shownSlot = proc.getActiveSlot();
        slotA.setToggleState (shownSlot == 0, juce::dontSendNotification);
        slotB.setToggleState (shownSlot == 1, juce::dontSendNotification);
        copy.setButtonText (shownSlot == 0 ? "A > B" : "B > A");
    }
    if (! morph.isMouseButtonDown() && std::abs ((float) morph.getValue() - proc.getMorph()) > 1.0e-4f)
        morph.setValue (proc.getMorph(), juce::dontSendNotification);
    if (proc.ui.proMode != shownPro || ! (easyButton.getToggleState() || proButton.getToggleState()))
    {
        shownPro = proc.ui.proMode;
        easyButton.setToggleState (! shownPro, juce::dontSendNotification);
        proButton.setToggleState (shownPro, juce::dontSendNotification);
    }
}

void TopBar::step (int delta)
{
    const int n = (int) factoryPresets().size();
    proc.loadFactoryPreset (((proc.getCurrentProgram() + delta) % n + n) % n);
}

void TopBar::showPresetMenu()
{
    juce::PopupMenu m;
    const auto& list = factoryPresets();
    for (auto& cat : presetCategories())
    {
        juce::PopupMenu sub;
        for (int i = 0; i < (int) list.size(); ++i)
            if (list[(size_t) i].category == cat)
                sub.addItem (list[(size_t) i].name, true, proc.getPresetName() == list[(size_t) i].name,
                             [this, i] { proc.loadFactoryPreset (i); });
        m.addSubMenu (cat, sub);
    }
    m.addSeparator();
    juce::PopupMenu user;
    for (auto& f : proc.userPresets())
        user.addItem (f.getFileNameWithoutExtension(), [this, f] { proc.loadUserPreset (f); });
    if (proc.userPresets().isEmpty()) user.addItem ("No user presets yet", false, false, nullptr);
    m.addSubMenu ("User", user);
    m.addItem ("Open user preset folder", [] { userPresetFolder().createDirectory(); userPresetFolder().startAsProcess(); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetButton));
}

void TopBar::savePreset()
{
    auto* w = new juce::AlertWindow ("Save preset", "Name your preset. It will appear under User.", juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("name", proc.getPresetName());
    w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w] (int result)
    {
        if (result == 1)
        {
            const auto name = w->getTextEditorContents ("name").trim();
            if (! proc.saveUserPreset (name))
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Preset not saved",
                                                        "Ghost could not write to " + userPresetFolder().getFullPathName());
        }
    }), true);
}

void TopBar::showSettings()
{
    juce::PopupMenu m;
    m.addItem ("Reduced motion", true, proc.ui.reducedMotion, [this]
    {
        proc.ui.reducedMotion = ! proc.ui.reducedMotion;
        if (onSettingsChanged) onSettingsChanged();
    });
   #if JUCE_WINDOWS
    m.addItem ("GPU rendering (Direct2D)", true, proc.ui.gpuRenderer, [this]
    {
        proc.ui.gpuRenderer = ! proc.ui.gpuRenderer;
        if (onSettingsChanged) onSettingsChanged();
    });
   #endif
    juce::PopupMenu size;
    for (float s : { 0.75f, 1.0f, 1.25f, 1.5f })
        size.addItem (juce::String ((int) (s * 100)) + "%", true, std::abs (proc.ui.scale - s) < 0.01f, [this, s]
        {
            proc.ui.scale = s;
            proc.ui.scaleChosen = true;
            theme::saveScale (s);   // 1.10: remembered for new instances
            if (onSettingsChanged) onSettingsChanged();
        });
    m.addSubMenu ("Window size", size);

    // Theme: a per-user choice (every Ghost window follows it). The editor
    // notices the change on its next frame and redraws in the new palette.
    juce::PopupMenu themeMenu;
    const auto choice = theme::loadChoice();
    const std::pair<theme::Choice, const char*> themes[] = { { theme::Choice::FollowSystem, "Follow system" },
                                                             { theme::Choice::Dark, "Dark" },
                                                             { theme::Choice::Light, "Light" } };
    for (auto& [c, name] : themes)
        themeMenu.addItem (name, true, choice == c, [c] { theme::saveChoice (c); theme::apply (theme::wantsDark (c)); });
    m.addSubMenu ("Theme", themeMenu);

    m.addSeparator();
    const int mapped = proc.midiLearn.numMappings();
    m.addItem ("Forget all MIDI mappings" + (mapped > 0 ? " (" + juce::String (mapped) + ")" : juce::String()), mapped > 0, false,
               [this] { proc.midiLearn.clearAll(); });
    m.addItem ("MIDI: right-click a knob or switch to learn. Notes 36-40 play the pads.", false, false, nullptr);
    m.addSeparator();
    m.addItem ("Ghost " + juce::String (JucePlugin_VersionString) + " by LowKei Audio", false, false, nullptr);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&settings));
}

// =============================================================================
// StandaloneBar
// =============================================================================
StandaloneBar::StandaloneBar (GhostProcessor& p) : proc (p)
{
    for (auto* b : { &load, &play, &loop, &tap }) addAndMakeVisible (b);
    loop.setClickingTogglesState (true);
    loop.setToggleState (proc.filePlayer().isLooping(), juce::dontSendNotification);
    bpm.setSliderStyle (juce::Slider::LinearHorizontal);
    bpm.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 22);
    addAndMakeVisible (bpm);
    bpmAtt = std::make_unique<APVTS::SliderAttachment> (p.state, spec (GL_BPM).id, bpm);
    bpm.setNumDecimalPlacesToDisplay (1);
    load.setTooltip ("Load a loop or track (WAV, AIFF, FLAC, OGG, MP3) to hear Ghost without a DAW.");
    tap.setTooltip ("Tap the tempo. Used by synced effects when no host tempo is available.");
    load.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Load audio", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f.existsAsFile())
            {
                if (proc.filePlayer().load (f)) proc.filePlayer().setPlaying (true);
                else juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Could not open file", f.getFileName());
            }
        });
    };
    play.onClick = [this] { proc.filePlayer().setPlaying (! proc.filePlayer().isPlaying()); };
    loop.onClick = [this] { proc.filePlayer().setLooping (loop.getToggleState()); };
    tap.onClick = [this] { proc.setTapTempo(); };
}

void StandaloneBar::resized()
{
    auto r = getLocalBounds().reduced (12, 8);
    load.setBounds (r.removeFromLeft (100));
    r.removeFromLeft (6);
    play.setBounds (r.removeFromLeft (70));
    r.removeFromLeft (6);
    loop.setBounds (r.removeFromLeft (60));
    tap.setBounds (r.removeFromRight (56));
    r.removeFromRight (6);
    bpm.setBounds (r.removeFromRight (230));
}

void StandaloneBar::paint (juce::Graphics& g)
{
    g.fillAll (theme::bg);
    g.setColour (theme::line);
    g.drawHorizontalLine (0, 0.0f, (float) getWidth());
    auto r = getLocalBounds().reduced (12, 8);
    r.removeFromLeft (100 + 6 + 70 + 6 + 60 + 12);
    r.removeFromRight (56 + 6 + 230 + 12 + 40); // tap, bpm slider and its label
    auto& fp = proc.filePlayer();
    g.setColour (theme::panelHi);
    g.fillRoundedRectangle (r.toFloat(), 5.0f);
    if (fp.hasFile())
    {
        g.setColour (theme::ecto.withAlpha (0.18f));
        g.fillRoundedRectangle (r.toFloat().withWidth ((float) r.getWidth() * (float) fp.progress()), 5.0f);
    }
    g.setColour (fp.hasFile() ? theme::text : theme::textDim);
    g.setFont (theme::font (12.0f));
    g.drawText (fp.hasFile() ? fp.fileName() : juce::String ("No audio loaded. Live input is processed too."), r.reduced (10, 0), juce::Justification::centredLeft, true);
    theme::drawLabel (g, "BPM", bpm.getBounds().translated (-40, 0).withWidth (36), juce::Justification::centredRight);
}

void StandaloneBar::refresh()
{
    auto& fp = proc.filePlayer();
    play.setButtonText (fp.isPlaying() ? "STOP" : "PLAY");
    const double pr = fp.progress();
    if (std::abs (pr - shownProgress) > 0.002) { shownProgress = pr; repaint(); }
}
} // namespace ghost
