#include "PluginEditor.h"

namespace ghost
{
// ---- Content ----------------------------------------------------------------
GhostContent::GhostContent (GhostProcessor& p)
    : proc (p), topBar (p), room (p), board (p), haunt (p), matrix (p), modulePanel (p), fx (p), chain (p), output (p)
{
    setOpaque (true);
    for (auto* c : std::initializer_list<juce::Component*> { &topBar, &room, &board, &haunt, &matrix, &modulePanel, &fx, &chain, &output })
        addAndMakeVisible (c);
    for (auto* t : { &tabBoard, &tabHaunt, &tabMatrix })
    {
        t->setRadioGroupId (0x7AB5);
        t->setClickingTogglesState (true);
        addAndMakeVisible (t);
    }
    tabBoard.onClick = [this] { showTab (0); };
    tabHaunt.onClick = [this] { showTab (1); };
    tabMatrix.onClick = [this] { showTab (2); };
    tabBoard.setTooltip ("Spirit Board: morph between four captured sounds.");
    tabHaunt.setTooltip ("Haunt: the modulation sources. Drag a chip onto any knob.");
    tabMatrix.setTooltip ("Matrix: all eight modulation routes in one place.");
    chain.onSelectionChanged = [this] { modulePanel.refresh(); };
    modulePanel.onModuleChosen = [this] { chain.refresh(); };
    topBar.onSettingsChanged = [this] { if (onSettingsChanged) onSettingsChanged(); };

    if (proc.isStandalone())
    {
        standaloneBar = std::make_unique<StandaloneBar> (p);
        addAndMakeVisible (*standaloneBar);
    }
    setSize (kWidth, kHeight + (standaloneBar ? kStandaloneBar : 0));
    showTab (proc.ui.rightTab);
}

void GhostContent::showTab (int tab)
{
    proc.ui.rightTab = juce::jlimit (0, 2, tab);
    board.setVisible (proc.ui.rightTab == 0);
    haunt.setVisible (proc.ui.rightTab == 1);
    matrix.setVisible (proc.ui.rightTab == 2);
    tabBoard.setToggleState (proc.ui.rightTab == 0, juce::dontSendNotification);
    tabHaunt.setToggleState (proc.ui.rightTab == 1, juce::dontSendNotification);
    tabMatrix.setToggleState (proc.ui.rightTab == 2, juce::dontSendNotification);
}

void GhostContent::resized()
{
    auto r = juce::Rectangle<int> (0, 0, kWidth, kHeight);
    topBar.setBounds (r.removeFromTop (56));
    auto middle = r.removeFromTop (410).reduced (10, 8);
    roomArea = middle.removeFromLeft (712);
    room.setBounds (roomArea);
    middle.removeFromLeft (10);
    rightArea = middle;
    auto inner = rightArea.reduced (6);
    auto tabs = inner.removeFromTop (30);
    const int tw = tabs.getWidth() / 3;
    tabBoard.setBounds (tabs.removeFromLeft (tw).reduced (2, 0));
    tabHaunt.setBounds (tabs.removeFromLeft (tw).reduced (2, 0));
    tabMatrix.setBounds (tabs.reduced (2, 0));
    inner.removeFromTop (4);
    board.setBounds (inner);
    haunt.setBounds (inner);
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

    if (standaloneBar)
        standaloneBar->setBounds (0, kHeight, kWidth, kStandaloneBar);
}

void GhostContent::paint (juce::Graphics& g)
{
    g.fillAll (theme::bg);
    theme::drawPanel (g, rightArea.toFloat());
    theme::drawPanel (g, moduleArea.toFloat());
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
    if (matrix.isVisible()) matrix.refresh();
    modulePanel.refresh();
    fx.refresh();
    chain.refresh();
    output.refresh();
    if (standaloneBar) standaloneBar->refresh();
}

// ---- Editor -------------------------------------------------------------------
GhostEditor::GhostEditor (GhostProcessor& p) : AudioProcessorEditor (p), proc (p), content (p)
{
    setLookAndFeel (&lnf);
    content.setLookAndFeel (&lnf);
    addAndMakeVisible (content);
    tooltips = std::make_unique<juce::TooltipWindow> (&content, 700);
    tooltips->setLookAndFeel (&lnf);
    content.onSettingsChanged = [this] { applySettings(); };

    const double aspect = (double) GhostContent::kWidth / (double) baseHeight();
    setResizable (true, true);
    setResizeLimits ((int) (GhostContent::kWidth * 0.6), (int) (baseHeight() * 0.6),
                     GhostContent::kWidth * 2, baseHeight() * 2);
    getConstrainer()->setFixedAspectRatio (aspect);
    if (! proc.ui.scaleChosen)
    {
        // First open: fit comfortably on small laptop screens.
        if (auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        {
            const auto area = display->userArea;
            const float fit = std::min ((float) area.getWidth() * 0.92f / (float) GhostContent::kWidth,
                                        (float) area.getHeight() * 0.88f / (float) baseHeight());
            proc.ui.scale = juce::jlimit (0.6f, 1.0f, fit);
        }
    }
    setSize ((int) std::round (GhostContent::kWidth * proc.ui.scale), (int) std::round (baseHeight() * proc.ui.scale));
    lastTick = juce::Time::getMillisecondCounterHiRes();
    startTimerHz (proc.ui.reducedMotion ? 15 : 30);
}

GhostEditor::~GhostEditor()
{
    stopTimer();
    tooltips.reset();
    content.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

int GhostEditor::baseHeight() const
{
    return GhostContent::kHeight + (proc.isStandalone() ? GhostContent::kStandaloneBar : 0);
}

void GhostEditor::resized()
{
    const float s = (float) getWidth() / (float) GhostContent::kWidth;
    content.setTransform (juce::AffineTransform::scale (s));
    content.setBounds (0, 0, GhostContent::kWidth, baseHeight());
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
    if (! isShowing()) return; // nothing to draw: costs nothing while hidden
    content.tick (dt);
}
} // namespace ghost

juce::AudioProcessorEditor* ghost::GhostProcessor::createEditor() { return new GhostEditor (*this); }
