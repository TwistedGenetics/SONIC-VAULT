#include "MainComponent.h"
#include "Widgets.h"

namespace sv::gui {

MainComponent::MainComponent (AppModel& m)
    : model (m), top (m), sidebar (m), browserPanel (m), inspectorPanel (m), rack (m), audition (m)
{
    for (auto* c : std::initializer_list<juce::Component*> { &top, &rail, &sidebar, &browserPanel, &inspectorPanel, &rack, &audition })
        addAndMakeVisible (c);
    model.onResults = [this] { browserPanel.updateFromModel(); top.repaint(); };
    model.onSelection = [this] { inspectorPanel.updateFromModel(); rack.repaint(); audition.repaint(); browserPanel.repaint(); };
    model.onData = [this] { sidebar.repaint(); inspectorPanel.updateFromModel(); browserPanel.repaint(); };
    model.onStatus = [this] { top.updateFromModel(); };
    model.onTransport = [this] { audition.repaint(); if (model.playing()) rack.repaint(); };
    rail.onSelect = [this] (int i)
    {
        Source s;
        switch (i)
        {
            case 0: sidebar.scrollTo (TreeItem::Kind::heading, "Libraries"); return;
            case 1: sidebar.scrollTo (TreeItem::Kind::heading); return;
            case 2: sidebar.scrollTo (TreeItem::Kind::smart); return;
            case 3: s.kind = SourceKind::favourites; s.label = "Favourites"; break;
            case 4: s.kind = SourceKind::duplicates; s.label = "Duplicates (identical files)"; break;
            case 5: s.kind = SourceKind::missing; s.label = "Missing files"; break;
        }
        model.setSource (s);
        sidebar.repaint();
    };
    top.onTab = [this] (int t) { showTab (t); };
    top.updateFromModel();
    inspectorPanel.updateFromModel();
    setWantsKeyboardFocus (false);
    startTimerHz (30);
}

MainComponent::~MainComponent() { stopTimer(); model.onResults = model.onSelection = model.onData = model.onStatus = model.onTransport = nullptr; }

void MainComponent::refreshAll() { top.updateFromModel(); browserPanel.updateFromModel(); inspectorPanel.updateFromModel(); sidebar.repaint(); rack.repaint(); audition.repaint(); }

void MainComponent::showTab (int tab)
{
    phaseMessage.clear();
    if (tab == 1) phaseMessage = "Collections: virtual folders, song projects and drag-and-drop arrive in Phase 2. Collections you already have appear in the sidebar.";
    if (tab == 2) phaseMessage = "Pack builder: naming templates, batch variations and pack export arrive in Phase 6.";
    Source s;
    if (tab == 3) { s.kind = SourceKind::review; s.label = "Needs review (conflicting or weak evidence)"; }
    model.setSource (s);
    browserPanel.setVisible (phaseMessage.isEmpty());
    inspectorPanel.setVisible (phaseMessage.isEmpty());
    repaint();
}

void MainComponent::timerCallback()
{
    model.poll();
    if (model.playing()) { rack.repaint(); audition.repaint(); }
    static int tick = 0;
    if (++tick % 30 == 0) top.updateFromModel();
    if (tick % 4 == 0) audition.repaint();
}

void MainComponent::paint (juce::Graphics& g)
{
    const auto& t = theme();
    g.fillAll (t.colour (C::base));
    if (phaseMessage.isNotEmpty())
    {
        g.setColour (t.colour (C::panel));
        g.fillRect (phaseArea);
        g.setColour (t.colour (C::ink2));
        g.setFont (t.font (F::body));
        g.drawFittedText (phaseMessage, phaseArea.reduced (60), juce::Justification::centred, 3);
    }
}

void MainComponent::resized()
{
    const auto& t = theme();
    const int gap = t.px (S::gap);
    auto r = getLocalBounds();
    top.setBounds (r.removeFromTop (t.px (S::topBarHeight)));
    r.removeFromTop (gap);
    rail.setBounds (r.removeFromLeft (t.px (S::railWidth)));
    r.removeFromLeft (gap);
    audition.setBounds (r.removeFromBottom (t.px (S::auditionHeight)));
    r.removeFromBottom (gap);
    rack.setBounds (r.removeFromBottom (t.px (S::rackHeight)));
    r.removeFromBottom (gap);
    sidebar.setBounds (r.removeFromLeft (t.px (S::sidebarWidth)));
    r.removeFromLeft (gap);
    inspectorPanel.setBounds (r.removeFromRight (t.px (S::inspectorWidth)));
    r.removeFromRight (gap);
    browserPanel.setBounds (r);
    phaseArea = browserPanel.getBounds().getUnion (inspectorPanel.getBounds());
}

bool MainComponent::keyPressed (const juce::KeyPress& k) { return browserPanel.keyPressed (k); }

} // namespace sv::gui
