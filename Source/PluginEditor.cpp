#include "PluginEditor.h"

namespace ghost
{
// ---- Content ----------------------------------------------------------------
GhostContent::GhostContent (GhostProcessor& p)
    : proc (p), topBar (p), room (p), board (p), haunt (p), ritual (p), scenes (p), easyScenes (p, true), matrix (p), modulePanel (p), fx (p), slotMix (p), chain (p), output (p)
{
    setOpaque (true);
    for (auto* c : std::initializer_list<juce::Component*> { &topBar, &room, &board, &haunt, &ritual, &scenes, &matrix, &modulePanel, &fx, &slotMix, &chain, &output })
        addAndMakeVisible (c);
    addChildComponent (easyScenes);
    for (auto* t : { &tabBoard, &tabHaunt, &tabRitual, &tabScenes, &tabMatrix })
    {
        t->setRadioGroupId (0x7AB5);
        t->setClickingTogglesState (true);
        addAndMakeVisible (t);
    }
    tabBoard.onClick = [this] { showTab (0); };
    tabHaunt.onClick = [this] { showTab (1); };
    tabMatrix.onClick = [this] { showTab (2); };
    tabRitual.onClick = [this] { showTab (3); };   // 3: the saved tab numbers of 1.2 keep their meaning
    tabScenes.onClick = [this] { showTab (4); };   // 1.6
    tabScenes.setTooltip ("Scenes: eight stored sounds, switched on the next beat or bar.");
    tabRitual.setTooltip ("Ritual: a 16-step pattern locked to the beat. Draw it, then drag RITUAL onto any knob.");
    tabBoard.setTooltip ("Spirit Board: morph between four captured sounds.");
    tabHaunt.setTooltip ("Haunt: the modulation sources. Drag a chip onto any knob.");
    tabMatrix.setTooltip ("Matrix: all eight modulation routes in one place.");
    chain.onSelectionChanged = [this] { modulePanel.refresh(); };
    modulePanel.onModuleChosen = [this] { chain.refresh(); };
    topBar.onSettingsChanged = [this] { if (onSettingsChanged) onSettingsChanged(); };
    topBar.onModeChanged = [this] { applyMode(); };

    if (proc.isStandalone())
    {
        standaloneBar = std::make_unique<StandaloneBar> (p);
        addAndMakeVisible (*standaloneBar);
    }
    setSize (kWidth, kHeight + (standaloneBar ? kStandaloneBar : 0));
    applyMode();
}

void GhostContent::applyMode()
{
    const bool pro = proc.ui.proMode;
    for (auto* c : std::initializer_list<juce::Component*> { &tabBoard, &tabHaunt, &tabRitual, &tabScenes, &tabMatrix, &modulePanel })
        c->setVisible (pro);
    slotMix.setVisible (! pro);
    easyScenes.setVisible (! pro);
    chain.setEasy (! pro);
    showTab (proc.ui.rightTab); // hides the right-hand panels in Easy
    resized();
    repaint();
}

void GhostContent::showTab (int tab)
{
    proc.ui.rightTab = juce::jlimit (0, 4, tab);
    const bool pro = proc.ui.proMode;
    board.setVisible (pro && proc.ui.rightTab == 0);
    haunt.setVisible (pro && proc.ui.rightTab == 1);
    matrix.setVisible (pro && proc.ui.rightTab == 2);
    ritual.setVisible (pro && proc.ui.rightTab == 3);
    scenes.setVisible (pro && proc.ui.rightTab == 4);
    tabScenes.setToggleState (proc.ui.rightTab == 4, juce::dontSendNotification);
    tabRitual.setToggleState (proc.ui.rightTab == 3, juce::dontSendNotification);
    tabBoard.setToggleState (proc.ui.rightTab == 0, juce::dontSendNotification);
    tabHaunt.setToggleState (proc.ui.rightTab == 1, juce::dontSendNotification);
    tabMatrix.setToggleState (proc.ui.rightTab == 2, juce::dontSendNotification);
}

void GhostContent::resized()
{
    auto r = juce::Rectangle<int> (0, 0, kWidth, kHeight);
    topBar.setBounds (r.removeFromTop (56));
    if (proc.ui.proMode) layoutPro (r);
    else                 layoutEasy (r);
    if (standaloneBar)
        standaloneBar->setBounds (0, kHeight, kWidth, kStandaloneBar);
}

void GhostContent::layoutPro (juce::Rectangle<int> r)
{
    mixArea = {};
    auto middle = r.removeFromTop (410).reduced (10, 8);
    roomArea = middle.removeFromLeft (712);
    room.setBounds (roomArea);
    middle.removeFromLeft (10);
    rightArea = middle;
    auto inner = rightArea.reduced (6);
    auto tabs = inner.removeFromTop (30);
    // SPIRIT BOARD is the longest name, so it gets the most room.
    const int tw = (tabs.getWidth() - 108) / 4;
    tabBoard.setBounds (tabs.removeFromLeft (108).reduced (2, 0));
    tabHaunt.setBounds (tabs.removeFromLeft (tw).reduced (2, 0));
    tabRitual.setBounds (tabs.removeFromLeft (tw).reduced (2, 0));
    tabScenes.setBounds (tabs.removeFromLeft (tw).reduced (2, 0));
    tabMatrix.setBounds (tabs.reduced (2, 0));
    inner.removeFromTop (4);
    board.setBounds (inner);
    haunt.setBounds (inner);
    ritual.setBounds (inner);
    scenes.setBounds (inner);
    matrix.setBounds (inner);

    auto lower = r.removeFromTop (174).reduced (10, 0);
    moduleArea = lower.removeFromLeft (752);
    lower.removeFromLeft (10);
    fxArea = lower;
    modulePanel.setBounds (moduleArea);
    fx.setBounds (fxArea);

    auto bottom = r.reduced (10, 8);
    chainArea = bottom.removeFromLeft (792);
    bottom.removeFromLeft (10);
    outputArea = bottom;
    chain.setBounds (chainArea);
    output.setBounds (outputArea);
}

void GhostContent::layoutEasy (juce::Rectangle<int> r)
{
    rightArea = moduleArea = {};
    // The Room takes the big space; Manifest and the pads stand beside it.
    auto middle = r.removeFromTop (444).reduced (10, 8);
    roomArea = middle.removeFromLeft (800);
    room.setBounds (roomArea);
    middle.removeFromLeft (10);
    fxArea = middle;
    fx.setBounds (fxArea);

    mixArea = r.removeFromTop (140).reduced (10, 0);
    slotMix.setBounds (mixArea);
    // 1.6: the Scenes row sits in the Slot Mix header, at the right.
    easyScenes.setBounds (mixArea.getRight() - 12 - 8 * 30 - 62, mixArea.getY() + 5, 8 * 30 + 62, 22);

    auto bottom = r.reduced (10, 8);
    chainArea = bottom.removeFromLeft (792);
    bottom.removeFromLeft (10);
    outputArea = bottom;
    chain.setBounds (chainArea);
    output.setBounds (outputArea);
}

void GhostContent::paint (juce::Graphics& g)
{
    g.fillAll (theme::bg);
    for (auto area : { rightArea, moduleArea, mixArea })
        if (! area.isEmpty()) theme::drawPanel (g, area.toFloat());
    theme::drawPanel (g, fxArea.toFloat());
    theme::drawPanel (g, chainArea.toFloat());
    theme::drawPanel (g, outputArea.toFloat());
    g.setColour (theme::line);
    g.drawRoundedRectangle (roomArea.toFloat().expanded (1.0f), 8.0f, 1.0f);
}

void GhostContent::tick (float dt)
{
    room.tick (dt, proc.ui.reducedMotion);
    topBar.refresh();
    if (board.isVisible()) board.refresh();
    if (haunt.isVisible()) haunt.refresh();
    if (ritual.isVisible()) ritual.refresh();
    if (scenes.isVisible()) scenes.refresh();
    if (easyScenes.isVisible()) easyScenes.refresh();
    if (matrix.isVisible()) matrix.refresh();
    if (modulePanel.isVisible()) modulePanel.refresh();
    if (slotMix.isVisible()) slotMix.refresh();
    fx.refresh();
    chain.refresh();
    output.refresh();
    if (standaloneBar) standaloneBar->refresh();
}

// ---- Editor -------------------------------------------------------------------
GhostEditor::GhostEditor (GhostProcessor& p) : AudioProcessorEditor (p), proc (p)
{
    // Theme: the user's choice (Follow system by default), shared by every Ghost window.
    theme::apply (theme::wantsDark (theme::loadChoice()));
    juce::Desktop::getInstance().addDarkModeSettingListener (this);
    setLookAndFeel (&lnf);
    buildContent();
    setWantsKeyboardFocus (true);   // 1.6: Ctrl+Z / Ctrl+Y

    const double aspect = (double) GhostContent::kWidth / (double) baseHeight();
    setResizable (true, true);
    setResizeLimits ((int) (GhostContent::kWidth * 0.6), (int) (baseHeight() * 0.6),
                     GhostContent::kWidth * 2, baseHeight() * 2);
    getConstrainer()->setFixedAspectRatio (aspect);
    if (! proc.ui.scaleChosen)
    {
        // First open: the size last chosen in any Ghost (1.10), else what fits comfortably on
        // a small laptop screen; never bigger than the screen.
        const float last = theme::loadScale();
        float want = last > 0.0f ? juce::jlimit (0.6f, 2.0f, last) : 1.0f;
        if (auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        {
            const auto area = display->userArea;
            const float fit = std::min ((float) area.getWidth() * 0.92f / (float) GhostContent::kWidth,
                                        (float) area.getHeight() * 0.88f / (float) baseHeight());
            want = std::min (want, fit);
        }
        proc.ui.scale = juce::jlimit (0.6f, 2.0f, want);
    }
    setSize ((int) std::round (GhostContent::kWidth * proc.ui.scale), (int) std::round (baseHeight() * proc.ui.scale));
    lastTick = juce::Time::getMillisecondCounterHiRes();
    startTimerHz (proc.ui.reducedMotion ? 15 : 30);
}

GhostEditor::~GhostEditor()
{
    stopTimer();
    if (proc.ui.scaleChosen) theme::saveScale (proc.ui.scale);   // 1.10: the next new Ghost opens at this size
    juce::Desktop::getInstance().removeDarkModeSettingListener (this);
    tooltips.reset();
    if (content) content->setLookAndFeel (nullptr);
    content.reset();
    setLookAndFeel (nullptr);
}

void GhostEditor::buildContent()
{
    // Rebuilt from scratch on a theme change, so every colour picked up at
    // construction (accents, pads, look-and-feel ids) comes from the new palette.
    tooltips.reset();
    if (content) content->setLookAndFeel (nullptr);
    content.reset();
    lnf.applyColours();
    content = std::make_unique<GhostContent> (proc);
    content->setLookAndFeel (&lnf);
    content->onSettingsChanged = [this] { applySettings(); };
    addAndMakeVisible (*content);
    tooltips = std::make_unique<juce::TooltipWindow> (content.get(), 700);
    tooltips->setLookAndFeel (&lnf);
    shownThemeGeneration = theme::generation;
    resized();
}

void GhostEditor::darkModeSettingChanged()
{
    // Only "Follow system" follows the OS; the rebuild happens on the next frame.
    if (theme::loadChoice() == theme::Choice::FollowSystem)
        theme::apply (juce::Desktop::getInstance().isDarkModeActive());
}

int GhostEditor::baseHeight() const
{
    return GhostContent::kHeight + (proc.isStandalone() ? GhostContent::kStandaloneBar : 0);
}

void GhostEditor::resized()
{
    if (content == nullptr || getWidth() <= 0) return;
    const float s = (float) getWidth() / (float) GhostContent::kWidth;
    content->setTransform (juce::AffineTransform::scale (s));
    content->setBounds (0, 0, GhostContent::kWidth, baseHeight());
    if (std::abs (s - proc.ui.scale) > 0.005f) proc.ui.scaleChosen = true; // the user resized the window
    proc.ui.scale = s;
}

void GhostEditor::applySettings()
{
    stopTimer();
    startTimerHz (proc.ui.reducedMotion ? 15 : 30);
    setSize ((int) std::round (GhostContent::kWidth * proc.ui.scale), (int) std::round (baseHeight() * proc.ui.scale));
    applyRenderer();
}

void GhostEditor::applyRenderer()
{
   #if JUCE_WINDOWS
    // Software rendering by default (predictable in every host); Direct2D on request.
    if (auto* peer = getPeer())
    {
        const auto engines = peer->getAvailableRenderingEngines();
        const int wanted = engines.indexOf (proc.ui.gpuRenderer ? "Direct2D" : "Software Renderer");
        if (wanted >= 0 && wanted != peer->getCurrentRenderingEngine())
            peer->setCurrentRenderingEngine (wanted);
    }
   #endif
}

void GhostEditor::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    const float dt = (float) juce::jlimit (0.0, 0.1, (now - lastTick) * 0.001);
    lastTick = now;
    // A theme change (OS setting, Settings menu, or another Ghost window) rebuilds
    // the controls here, outside any menu callback that belongs to them.
    if (theme::generation != shownThemeGeneration)
        buildContent();
    if (! isShowing()) return; // nothing to draw: costs nothing while hidden
    content->tick (dt);
}
} // namespace ghost

juce::AudioProcessorEditor* ghost::GhostProcessor::createEditor() { return new GhostEditor (*this); }
