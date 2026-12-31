#include "MainComponent.h"
#include "EditorHost.h"
#include "MeasurePanel.h"
#include "StallMonitor.h"
#include "MacSystem.h"
#include "Widgets.h"

namespace sv::gui {

namespace {
// Size limits for the resizable panels, as multiples of the token sizes, so a different theme scales
// them: sidebar 0.7-1.8 x, inspector 0.85-1.7 x (its edit rows need the width), rack 0.6-1.6 x.
constexpr int minBrowserWidth = 420, minBrowserHeight = 240, dividerHitSize = 8;
constexpr int minHalfHeight = 150, halvesGap = 12;                 // D-61
float minFactor (int panel) { return panel == 0 ? 0.7f : panel == 1 ? 0.85f : 0.6f; }
float maxFactor (int panel) { return panel == 0 ? 1.8f : panel == 1 ? 1.7f : 1.6f; }
}

/** An invisible handle over the gap between two panels. It shows a line while hovered or dragged. */
class Divider final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Divider (bool vertical, bool withHandle = false) : verticalLine (vertical), handle (withHandle)
    {
        setMouseCursor (vertical ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::UpDownResizeCursor);
        setRepaintsOnMouseActivity (true);
    }
    std::function<void()> onDragStart, onDoubleClick;
    std::function<void (int delta)> onDrag;
    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds();
        if (handle)
        {
            // D-61: the bar between the halves is always seen, over the whole width that it moves.
            g.setColour (theme().colour (C::raised));
            g.fillRect (b);
            g.setColour (theme().colour (isMouseOverOrDragging() ? C::focus : C::ink));
            g.fillRoundedRectangle (b.toFloat().withSizeKeepingCentre (84, 4), 2);
            return;
        }
        if (! isMouseOverOrDragging()) return;
        g.setColour (theme().colour (C::focus));
        g.fillRect (verticalLine ? b.withSizeKeepingCentre (2, b.getHeight()) : b.withSizeKeepingCentre (b.getWidth(), 2));
    }
    void mouseDown (const juce::MouseEvent&) override { if (onDragStart) onDragStart(); }
    void mouseDrag (const juce::MouseEvent& e) override { if (onDrag) onDrag (verticalLine ? e.getDistanceFromDragStartX() : e.getDistanceFromDragStartY()); }
    void mouseDoubleClick (const juce::MouseEvent&) override { if (onDoubleClick) onDoubleClick(); }
private:
    bool verticalLine, handle;
};

void MainComponent::InputNoter::mouseDown (const juce::MouseEvent&) { StallMonitor::get().noteInput (StallMonitor::nowMs()); }
void MainComponent::InputNoter::mouseDrag (const juce::MouseEvent&) { StallMonitor::get().noteInput (StallMonitor::nowMs()); }
void MainComponent::InputNoter::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) { StallMonitor::get().noteInput (StallMonitor::nowMs()); }

MainComponent::MainComponent (AppModel& m)
    : model (m), top (m), sidebar (m), browserPanel (m), lowerBrowser (m, ListId::groups), upperPath (m, ListId::library), lowerPath (m, ListId::groups), inspectorPanel (m), rack (m), audition (m)
{
    juce::Desktop::getInstance().addGlobalMouseListener (&inputNoter);
    measure = std::make_unique<MeasurePanel> (model);
    addChildComponent (*measure);
    installSystemEventObservers();
    for (auto* c : std::initializer_list<juce::Component*> { &top, &rail, &sidebar, &browserPanel, &inspectorPanel, &rack, &audition })
        addAndMakeVisible (c);
    sidebarDivider = std::make_unique<Divider> (true);
    inspectorDivider = std::make_unique<Divider> (true);
    rackDivider = std::make_unique<Divider> (false);
    const std::pair<Divider*, Panel> dividers[] = { { sidebarDivider.get(), Panel::sidebar }, { inspectorDivider.get(), Panel::inspector }, { rackDivider.get(), Panel::rack } };
    for (auto [d, p] : dividers)
    {
        auto startSize = std::make_shared<int> (0);
        const Panel panel = p;
        d->onDragStart = [this, startSize, panel] { *startSize = panelHidden (panel) ? 0 : panel == Panel::rack && groups ? rack.getHeight() : sizeOf (panel); };   // as it is seen
        d->onDrag = [this, startSize, panel] (int delta) { dragPanel (panel, *startSize, delta); };
        d->onDoubleClick = [this, panel] { setPanelHidden (panel, ! panelHidden (panel)); };
        d->setTooltip ("Drag to resize. Double-click to hide or show the panel.");
        addAndMakeVisible (*d);
    }
    // D-61: made here, shown by setGroupsArea.
    for (auto* c : std::initializer_list<juce::Component*> { &lowerBrowser, &upperPath, &lowerPath }) addChildComponent (c);
    halvesDivider = std::make_unique<Divider> (false, true);
    halvesDivider->setTooltip ("Drag to share the height between Libraries and Groups. Double-click for half and half.");
    {
        auto startUpper = std::make_shared<int> (0);
        halvesDivider->onDragStart = [this, startUpper] { *startUpper = halvesDivider->getY() - top.getBottom() - theme().px (S::gap); };
        halvesDivider->onDrag = [this, startUpper] (int delta) { dragHalves (*startUpper, delta); };
        halvesDivider->onDoubleClick = [this] { layout.upperShare = 0.5; layoutChanged(); };
    }
    addChildComponent (*halvesDivider);
    // D-74: the question before a very loud edited sample, in the lists as in the editor; the editor's third button needs an editor
    addChildComponent (loudQuestion);
    model.onLoudInList = [this] (const std::string&, const engine::ClipLevel& level)
    {
        EditorHost::loadFonts();
        loudQuestion.setBounds (getLocalBounds());
        loudQuestion.showQuestion (editor::loudQuestion (level, nullptr), false);
        // Listen in the duplicate review: a window of its own, which may lie over this one
        auto* asking = juce::TopLevelWindow::getActiveTopLevelWindow();
        askedFrom = asking != nullptr && asking != getTopLevelComponent() ? asking : nullptr;
        if (askedFrom != nullptr) { getTopLevelComponent()->toFront (true); loudQuestion.grabKeyboardFocus(); }
    };
    model.onLoudInListWithdrawn = [this] { loudQuestion.close(); };
    loudQuestion.onChoice = [this] (bool, editor::gui::LoudPanel::Choice choice)
    {
        if (choice == editor::gui::LoudPanel::Choice::playAnyway) model.listGate().playAnyway(); else model.listGate().cancel();
        if (askedFrom != nullptr) askedFrom->toFront (true); else browserPanel.grabKeyboardFocus();
        askedFrom = nullptr;
    };
    upperPath.onGo = [this] (const Source& s) { goTo (ListId::library, s); };
    lowerPath.onGo = [this] (const Source& s) { goTo (ListId::groups, s); };
    lowerBrowser.onEditorTileDropped = [this] (std::int64_t token, std::int64_t node) { if (onEditorTileDropped) onEditorTileDropped (token, node); };
    lowerBrowser.onOpenVirtual = [this] { if (onOpenEditor) onOpenEditor(); };
    // SV-R26: the panel updates are timed so a long interface interval can be tied to them.
    model.onResults = [this] { StallScope s ("update browser"); syncChromeToSource(); browserPanel.updateFromModel(); if (groups) { if (! model.groupsHalfFollows()) lowerBrowser.updateFromModel(); upperPath.updateFromModel(); lowerPath.updateFromModel(); headingsFit(); } top.updateFromModel(); if (packBuilder) packBuilder->repaint(); };
    model.onSelection = [this] { StallScope s ("update inspector (selection)"); if (packBuilder) packBuilder->repaint(); inspectorPanel.updateFromModel(); rack.repaint(); audition.repaint(); headingsFit(); browserPanel.repaint(); lowerBrowser.repaint(); };
    model.onData = [this] { StallScope s ("update inspector (data)"); sidebar.repaint(); if (groups) { if (! model.groupsHalfFollows()) groups->refresh(); if (collectionsBar() != nullptr) collections->refresh(); upperPath.updateFromModel (true); lowerPath.updateFromModel (true); } inspectorPanel.updateFromModel(); browserPanel.repaint(); if (! model.groupsHalfFollows()) lowerBrowser.repaint(); };
    model.onStatus = [this] { StallScope s ("update top bar"); top.updateFromModel(); };
    // Stream B, component 9: the inspector's Collection tab opens the sidebar's colour and icon popover (screen 03).
    inspectorPanel.nodeInspector().onColourAndIcon = [this] (std::int64_t node) { sidebar.showColourIcon (node); };
    inspectorPanel.virtualInspector().onOpenInEditor = [this] { if (onOpenEditor) onOpenEditor(); };   // Stream B (D-51, AV-7)
    model.onTransport = [this] { audition.repaint(); if (model.playing()) rack.repaint(); };
    model.onWaveforms = [this] { StallScope s ("repaint new waveforms"); browserPanel.repaint(); lowerBrowser.repaint(); rack.repaint(); };
    rail.onSelect = [this] (int i)
    {
        Source s;
        switch (i)
        {
            case 0: sidebar.scrollTo (TreeItem::Kind::heading, "Libraries"); syncChromeToSource(); return;
            case 1: sidebar.scrollTo (TreeItem::Kind::heading); syncChromeToSource(); return;
            case 2: sidebar.scrollTo (TreeItem::Kind::smart); syncChromeToSource(); return;
            case 3: s.kind = SourceKind::favourites; s.label = "Favourites"; break;
            case 4: s.kind = SourceKind::duplicates; s.label = "Duplicates (identical files)"; break;
            case 5: s.kind = SourceKind::missing; s.label = "Missing files"; break;
        }
        model.setSource (s);
        syncChromeToSource();
        sidebar.repaint();
    };
    top.onTab = [this] (int t) { showTab (t); if (editor != nullptr && onChosenBehindEditor) onChosenBehindEditor(); };
    // doc 10 (integration-work/A-virtual): a virtual sample opens in the editor on double-click, as with Command-E;
    // the editor's tile dropped on the sidebar goes back to that editor (MainWindow)
    browserPanel.onOpenVirtual = [this] { if (onOpenEditor) onOpenEditor(); };
    sidebar.onEditorTileDropped = [this] (std::int64_t token, std::int64_t node) { if (onEditorTileDropped) onEditorTileDropped (token, node); };
    top.onScopeChanged = [this] { sidebar.repaint(); browserPanel.updateFromModel(); };
    top.updateFromModel();
    inspectorPanel.updateFromModel();
    setWantsKeyboardFocus (false);
    if (startWithGroupsArea) setGroupsArea (true);
    startTimerHz (30);
}

MainComponent::~MainComponent() { juce::Desktop::getInstance().removeGlobalMouseListener (&inputNoter); stopTimer(); model.onResults = model.onSelection = model.onData = model.onStatus = model.onTransport = model.onWaveforms = nullptr; }

bool MainComponent::shouldDropFilesWhenDraggedExternally (const juce::DragAndDropTarget::SourceDetails& d, juce::StringArray& files, bool& canMoveFiles)
{
    canMoveFiles = false;
    if (! DraggedItems::fromVar (d.description)) return false;
    auto* list = dynamic_cast<Browser*> (d.sourceComponent.get());
    if (list == nullptr) return false;
    files = list->takeDraggedFiles();
    return ! files.isEmpty();
}

// ---- two halves, one bar (D-61) --------------------------------------------------------------------------
void MainComponent::setGroupsArea (bool on)
{
    if (on == groupsArea()) return;
    model.setGroupsBelow (on);
    if (on)
    {
        groups = std::make_unique<GroupsPanel> (model);
        groups->onChoose = [this] (std::int64_t node) { showInGroups (node); };
        groups->onEditorTileDropped = [this] (std::int64_t token, std::int64_t node) { if (onEditorTileDropped) onEditorTileDropped (token, node); };
        groups->onOpenChanged = [this] (bool open, bool kept)
        {
            model.setGroupsListOpen (open);
            if (kept) { layout.groupsClosed = ! open; layoutChanged(); }
            else { resized(); repaint(); }                 // open only for the time of a drag: not in the settings
        };
        addAndMakeVisible (*groups);
        // Tab goes as one reads: the folders and their samples above, then those below, then the information.
        int order = 1;
        for (auto* c : std::initializer_list<juce::Component*> { &sidebar, &browserPanel, groups.get(), &lowerBrowser, &inspectorPanel }) c->setExplicitFocusOrder (order++);
        collections = std::make_unique<CollectionsBar> (model);
        collections->onChoose = [this] (std::int64_t node) { goTo (ListId::library, sourceOfNode (model, node)); };
        collections->onEditorTileDropped = groups->onEditorTileDropped;
        groups->onExportNode = [this] (std::int64_t node, std::string name) { if (sidebar.onExportNode) sidebar.onExportNode (node, std::move (name)); };
        collections->onExportNode = groups->onExportNode;
        addChildComponent (*collections);
        groups->setOpen (! layout.groupsClosed);
        model.setGroupsListOpen (! layout.groupsClosed);
    }
    else { model.setGroupsListOpen (false); groups.reset(); collections.reset(); for (auto* c : std::initializer_list<juce::Component*> { &sidebar, &browserPanel, &lowerBrowser, &inspectorPanel }) c->setExplicitFocusOrder (0); }
    upperPath.updateFromModel (true);
    lowerPath.updateFromModel (true);
    resized();
    repaint();
}

void MainComponent::showInGroups (std::int64_t node)
{
    goTo (ListId::groups, sourceOfNode (model, node));
}

/** Somewhere else in one of the lists: the tree, the path and the list agree, whichever of them was clicked. */
void MainComponent::goTo (ListId list, const Source& s)
{
    {
        const AppModel::ListScope here (model, list);
        if (! (model.source() == s)) model.setSource (s);
        else if (s.nodeId > 0) model.folderChosenAgain();
    }
    if (list == ListId::groups) { lowerBrowser.setScrollPosition (0); if (groups && groups->chosen() != s.nodeId) { if (s.nodeId > 0) groups->reveal (s.nodeId); else groups->setChosen (0); } }
    else { browserPanel.setScrollPosition (0); syncChromeToSource(); sidebar.repaint(); }
    if (list == ListId::groups && editor != nullptr && onChosenBehindEditor) onChosenBehindEditor();   // the library: syncChromeToSource
}

juce::Rectangle<int> MainComponent::halvesBar() const { return halvesDivider->isVisible() ? halvesDivider->getBounds() : juce::Rectangle<int>(); }

void MainComponent::dragHalves (int startUpper, int delta)
{
    const int room = halvesDivider->getY() - (top.getBottom() + theme().px (S::gap)) + (groups ? groups->getHeight() : 0);   // both halves together
    if (room <= 2 * minHalfHeight) return;
    layout.upperShare = (double) juce::jlimit (minHalfHeight, room - minHalfHeight, startUpper + delta) / (double) room;
    layoutChanged();
}

void MainComponent::setEditorView (juce::Component* view)
{
    if (view == editor) return;
    if (editor != nullptr) removeChildComponent (editor);
    editor = view;
    if (editor != nullptr) addAndMakeVisible (*editor);
    resized();
    repaint();
}

void MainComponent::syncChromeToSource()
{
    const AppModel::ListScope here (model, ListId::library);     // the rail and the tabs are about the upper list
    const auto& src = model.source();
    if (! (src == librarySeen))
    {
        librarySeen = src;                                       // whoever changed it: the sidebar sets the source itself
        if (editor != nullptr && onChosenBehindEditor) onChosenBehindEditor();
    }
    int railIndex = 0, tab = -1;
    switch (src.kind)
    {
        case SourceKind::collection:
            railIndex = 1;
            if (model.sourceIsCollection()) tab = 1;   // the model's answer (asked when the source was set), not the sidebar's visible rows
            break;
        case SourceKind::smart:      railIndex = 2; break;
        case SourceKind::favourites: railIndex = 3; break;
        case SourceKind::duplicates: railIndex = 4; break;
        case SourceKind::missing:    railIndex = 5; break;
        default: break;              // All Samples, a library or one of its folders, Review: Libraries
    }
    if (rail.active != railIndex) { rail.active = railIndex; rail.repaint(); }
    if (groups)
    {
        // Each tab has a list of its own then. A collection that something else shows in Browse lights the Collections tab, as
        // before, and has the bar of that tab above it.
        if (listing != 0) tab = -1;
        // A library, a folder on disk or the favourites chosen beside Collections or Review: that is Browse.
        if ((listing == 3 && src.kind != SourceKind::review) || (listing == 1 && src.kind != SourceKind::collection && src.kind != SourceKind::smart))
        {
            listing = shownTab = 0;
            top.activeTab = 0;
            top.repaint();
            resized();
        }
    }
    if (collections) collections->setChosen (src.kind == SourceKind::collection || src.kind == SourceKind::smart ? src.nodeId : 0);
    if (top.sourceTab != tab)
    {
        top.sourceTab = tab;
        top.repaint();
        if (collections) resized();                                // the bar comes or goes with it
    }
}

void MainComponent::refreshAll() { syncChromeToSource(); top.updateFromModel(); browserPanel.updateFromModel(); if (groups) { groups->refresh(); lowerBrowser.updateFromModel(); upperPath.updateFromModel (true); lowerPath.updateFromModel (true); } inspectorPanel.updateFromModel(); sidebar.repaint(); rack.repaint(); audition.repaint(); }

void MainComponent::showTab (int tab)
{
    const AppModel::ListScope here (model, ListId::library);     // the tabs change the upper samples only (D-61)
    phaseMessage.clear();
    if (tab == 1 && ! groups) phaseMessage = "Collections, folders and projects are in the sidebar: make one with New at the end of your groups (or the + beside a group), and drag samples onto it.";
    // Shown only where no pack builder panel is connected (makePackBuilder; the app's window always connects one)
    if (tab == 2) phaseMessage = juce::String::fromUTF8 ("Pack builder: export a collection or pack project with File \xE2\x80\xBA Export, or build a kit with File \xE2\x80\xBA Kit Builder.");
    // SV-BETA-011 (D-57): the Collections and Pack builder tabs cover the browser; they do not change what it lists. Setting
    // the source here ran the query again and put the selection on the first of All Samples, which the Pack builder then
    // offered for export whatever had been selected. Browse and Review do list different things: each keeps its own source,
    // selection and scroll position while the other is shown. A click on Browse while in Browse goes to All Samples, as before.
    auto now = [this] { return Listed { model.source(), model.selection(), browserPanel.scrollPosition() }; };
    auto show = [this] (const Listed& l) { model.returnTo (l.source, l.selection); browserPanel.setScrollPosition (l.scroll); };
    if (groups)
    {
        // D-61: Browse, Collections and Review each keep what they listed; the Pack builder covers the upper samples.
        auto& kept = [&]() -> std::optional<Listed>& { return listing == 1 ? collectionList : listing == 3 ? reviewList : browseList; }();
        if (tab != 2 && tab != listing)
        {
            kept = now();
            listing = tab;
            Listed first;
            if (tab == 1) first.source.kind = SourceKind::collection;     // none chosen yet
            if (tab == 3) { first.source.kind = SourceKind::review; first.source.label = "Needs review (conflicting or weak evidence)"; }
            show ((tab == 1 ? collectionList : tab == 3 ? reviewList : browseList).value_or (first));
        }
        else if (tab == 0 && shownTab == 0) model.setSource (Source());
        if (tab == 1) collections->refresh();
    }
    else if (tab == 3)
    {
        if (listing != 3)
        {
            browseList = now();
            Listed review;
            if (reviewList) review = *reviewList;
            else { review.source.kind = SourceKind::review; review.source.label = "Needs review (conflicting or weak evidence)"; }
            listing = 3;
            show (review);
        }
    }
    else if (tab == 0)
    {
        if (listing == 3)
        {
            if (model.source().kind == SourceKind::review) { reviewList = now(); show (browseList.value_or (Listed())); }
            listing = 0;                       // something else was chosen in the sidebar meanwhile: it stays
        }
        else if (shownTab == 0) model.setSource (Source());
    }
    shownTab = tab;
    if (top.activeTab != tab) { top.activeTab = tab; top.repaint(); }   // SV-ENG-004: a command that shows a tab lights it, as a click does
    syncChromeToSource();
    browserPanel.setVisible (phaseMessage.isEmpty());
    inspectorPanel.setVisible ((phaseMessage.isEmpty() || groups) && ! layout.inspectorHidden);
    packBuilder.reset();   // Stream F hook (D-51): the Pack builder tab's panel covers the message area
    if (tab == 2 && makePackBuilder) { packBuilder = makePackBuilder(); if (packBuilder) addAndMakeVisible (*packBuilder); }
    resized();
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
    // SV-R26: painting the window (this component and its children) is timed from here to
    // paintOverChildren().
    StallMonitor::get().beginOp ("paint window", StallMonitor::nowMs());
    paintOpen = true;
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

int MainComponent::sizeOf (Panel p) const
{
    const auto& t = theme();
    const S token = p == Panel::sidebar ? S::sidebarWidth : p == Panel::inspector ? S::inspectorWidth : S::rackHeight;
    const int stored = p == Panel::sidebar ? layout.sidebar : p == Panel::inspector ? layout.inspector : layout.rack;
    const int def = t.px (token);
    return stored < 0 ? def : juce::jlimit (juce::roundToInt (def * minFactor ((int) p)), juce::roundToInt (def * maxFactor ((int) p)), stored);
}

bool MainComponent::panelHidden (Panel p) const
{
    return p == Panel::sidebar ? layout.sidebarHidden : p == Panel::inspector ? layout.inspectorHidden : layout.rackHidden || rackMakesRoom;
}

void MainComponent::setPanelHidden (Panel p, bool hidden)
{
    (p == Panel::sidebar ? layout.sidebarHidden : p == Panel::inspector ? layout.inspectorHidden : layout.rackHidden) = hidden;
    // The person asks for the rack that the start arrangement had left out: from now on it has a size of theirs.
    if (p == Panel::rack && ! hidden && rackMakesRoom) layout.rack = juce::roundToInt ((float) theme().px (S::rackHeight) * minFactor ((int) Panel::rack));
    layoutChanged();
}

void MainComponent::setPanelLayout (const PanelLayout& l)
{
    layout = l;
    if (groups && groups->isOpen() == layout.groupsClosed) { groups->setOpen (! layout.groupsClosed); model.setGroupsListOpen (! layout.groupsClosed); }
    resized();
    repaint();
}
void MainComponent::resetPanelSizes() { layout = PanelLayout {}; layoutChanged(); }
void MainComponent::layoutChanged() { resized(); repaint(); if (onLayoutChanged) onLayoutChanged(); }

void MainComponent::dragPanel (Panel p, int startSize, int delta)
{
    // Dragging towards the browser grows the panel; the sidebar's divider is on its right, the
    // inspector's on its left and the rack's above it.
    const int wanted = p == Panel::sidebar ? startSize + delta : startSize - delta;
    const auto& t = theme();
    const S token = p == Panel::sidebar ? S::sidebarWidth : p == Panel::inspector ? S::inspectorWidth : S::rackHeight;
    const int def = t.px (token);
    const int minSize = juce::roundToInt (def * minFactor ((int) p));
    const bool hide = wanted < minSize / 2;                               // dragged well past the minimum: collapse
    int& stored = p == Panel::sidebar ? layout.sidebar : p == Panel::inspector ? layout.inspector : layout.rack;
    bool& hidden = p == Panel::sidebar ? layout.sidebarHidden : p == Panel::inspector ? layout.inspectorHidden : layout.rackHidden;
    hidden = hide;
    if (! hide) stored = juce::jlimit (minSize, juce::roundToInt (def * maxFactor ((int) p)), wanted);
    layoutChanged();
}

void MainComponent::resized()
{
    const auto& t = theme();
    const int gap = t.px (S::gap);
    auto r = getLocalBounds();
    loudQuestion.setBounds (r);
    top.setBounds (r.removeFromTop (t.px (S::topBarHeight)));
    r.removeFromTop (gap);
    rail.setBounds (r.removeFromLeft (t.px (S::railWidth)));
    r.removeFromLeft (gap);
    audition.setBounds (r.removeFromBottom (t.px (S::auditionHeight)));
    r.removeFromBottom (gap);

    int sideW = layout.sidebarHidden ? 0 : sizeOf (Panel::sidebar);
    int inspW = layout.inspectorHidden ? 0 : sizeOf (Panel::inspector);
    const int spare = r.getWidth() - 2 * gap - minBrowserWidth;
    if (sideW + inspW > spare)
    {
        const int over = sideW + inspW - std::max (0, spare);
        int fromInspector = std::min (inspW, over / 2 + over % 2);
        // D-61: the folder lists are where samples are dropped: the information gives way first, down to nothing if it must.
        if (groups) fromInspector = std::min (inspW, std::max (fromInspector, over - std::max (0, sideW - juce::roundToInt ((float) t.px (S::sidebarWidth) * minFactor (0)))));
        inspW -= fromInspector;
        sideW = std::max (0, sideW - (over - fromInspector));
    }
    const auto roomBefore = editorRoom;
    editorRoom = r.withTrimmedLeft (sideW + gap);

    // Panels give way to the browser when the window is small: the browser keeps a minimum size.
    const bool halves = groups != nullptr;
    const bool lowerOpen = halves && groups->isOpen();
    int rackH = layout.rackHidden || editor != nullptr ? 0 : sizeOf (Panel::rack);
    // While both halves are open and the person has not sized the rack, it starts at its smallest size: four lists need the room.
    if (lowerOpen && layout.rack < 0) rackH = std::min (rackH, juce::roundToInt ((float) t.px (S::rackHeight) * minFactor ((int) Panel::rack)));
    rackH = std::max (0, std::min (rackH, r.getHeight() - gap - (lowerOpen ? 2 * minHalfHeight + halvesGap : minBrowserHeight)));
    // The start arrangement (nothing set by the person): four rows in each list come before the rack. View > Show Module Rack
    // and its bar bring it back, and from then on it is the person's.
    rackMakesRoom = false;
    if (lowerOpen && layout.rack < 0 && ! layout.rackHidden && editor == nullptr)
    {
        const int room = r.getHeight() - gap - rackH - halvesGap;
        const int upper = juce::roundToInt (layout.upperShare * room);
        if (std::min (Browser::rowsIn (upper - ListPath::height), Browser::rowsIn (room - upper - ListPath::height)) < 4) { rackMakesRoom = true; rackH = 0; }
    }
    if (lowerOpen && rackH < 90) rackH = 0;                        // a strip that shows nothing: the lists have it
    rack.setVisible (rackH > 0);
    rack.setBounds (r.removeFromBottom (rackH));
    const auto rackGap = editor != nullptr ? juce::Rectangle<int>() : r.removeFromBottom (gap);
    rackDivider->setVisible (editor == nullptr);
    rackDivider->setBounds (rackGap.withSizeKeepingCentre (rackGap.getWidth(), dividerHitSize));

    sidebar.setVisible (sideW > 0);
    auto side = r.removeFromLeft (sideW);
    const auto sideGap = r.removeFromLeft (gap);
    sidebarDivider->setBounds (sideGap.withSizeKeepingCentre (dividerHitSize, sideGap.getHeight()));
    inspectorPanel.setVisible (editor == nullptr && inspW > 0 && (phaseMessage.isEmpty() || halves));
    inspectorPanel.setBounds (r.removeFromRight (inspW));
    const auto inspGap = r.removeFromRight (gap);
    inspectorDivider->setVisible (editor == nullptr);
    inspectorDivider->setBounds (inspGap.withSizeKeepingCentre (dividerHitSize, inspGap.getHeight()));

    // D-61: the same height is taken from the folder lists and the sample lists, so one bar moves both.
    juce::Rectangle<int> lowerSide, lower;
    if (halves)
    {
        const int room = r.getHeight() - halvesGap;
        const int lowerH = ! lowerOpen ? groups->headingHeight()
                                       : room - juce::jlimit (std::min (minHalfHeight, room / 2), std::max (room / 2, room - minHalfHeight), juce::roundToInt (layout.upperShare * room));
        lowerSide = side.removeFromBottom (lowerH);
        lower = r.removeFromBottom (lowerH);
        side.removeFromBottom (halvesGap);
        r.removeFromBottom (halvesGap);
        halvesDivider->setBounds (side.getX(), r.getBottom(), (editor != nullptr ? side.getWidth() : r.getRight() - side.getX()), halvesGap);
        groups->setBounds (lowerSide);
    }
    halvesDivider->setVisible (lowerOpen && (editor == nullptr || sideW > 0));
    if (groups) groups->setVisible (sideW > 0);
    sidebar.setBounds (side);
    phaseArea = halves ? r : r.getUnion (inspectorPanel.getBounds());
    upperPath.setVisible (halves && editor == nullptr && phaseMessage.isEmpty());
    lowerPath.setVisible (lowerOpen && editor == nullptr);
    lowerBrowser.setVisible (lowerOpen && editor == nullptr);
    browserPanel.setVisible (editor == nullptr && phaseMessage.isEmpty());
    if (collections)
    {
        const bool shown = collectionsBar() != nullptr && editor == nullptr;
        if (shown && ! collections->isVisible()) collections->refresh();
        collections->setVisible (shown);
        if (shown) collections->setBounds (r.removeFromTop (std::min (collections->idealHeight (r.getWidth()), std::max (72, r.getHeight() * 3 / 10))));
    }
    if (halves)
    {
        // While the bar of the Collections tab is there, it says where one is: the path would only take room from the samples.
        if (collections->isVisible()) upperPath.setVisible (false);
        else if (onOneLine (ListId::library, r.getHeight(), r.getWidth()))
            upperPath.setBounds (r.withHeight (t.px (S::browserToolbarHeight)).withWidth (juce::roundToInt (std::ceil (upperPath.compactWidth()))));
        else upperPath.setBounds (r.removeFromTop (ListPath::height));
        if (onOneLine (ListId::groups, lower.getHeight(), lower.getWidth()))
            lowerPath.setBounds (lower.withHeight (t.px (S::browserToolbarHeight)).withWidth (juce::roundToInt (std::ceil (lowerPath.compactWidth()))));
        else lowerPath.setBounds (lower.removeFromTop (std::min (ListPath::height, lower.getHeight())));
        for (const auto l : { ListId::library, ListId::groups })
        {
            auto& p = pathOf (l);
            auto& b = l == ListId::groups ? lowerBrowser : browserPanel;
            b.setPathRoom (p.isVisible() && p.isCompact() ? p.getWidth() : 0);
            if (p.isCompact()) p.toFront (false);
        }
        lowerBrowser.setBounds (lower);
    }
    browserPanel.setBounds (r);
    if (packBuilder) { packBuilder->setVisible (editor == nullptr); packBuilder->setBounds (phaseArea); }   // Stream F hook (D-51)
    if (measure) measure->place (browserPanel.getBounds());
    for (auto* d : { sidebarDivider.get(), inspectorDivider.get(), rackDivider.get(), halvesDivider.get() })
    {
        // Over the panels, and under a dialogue or menu that covers the window.
        juce::Component* overlay = nullptr;
        for (auto* c : getChildren())
            if (c != packBuilder.get() && c != measure.get() && c != editor && c != groups.get() && c != collections.get() && dynamic_cast<Divider*> (c) == nullptr
                && c != &top && c != &rail && c != &sidebar && c != &browserPanel && c != &lowerBrowser && c != &upperPath && c != &lowerPath && c != &inspectorPanel
                && c != &rack && c != &audition) { overlay = c; break; }
        if (overlay != nullptr) d->toBehind (overlay); else d->toFront (false);
    }
    if (editor != nullptr) editor->setBounds (editorRoom);
    if (editorRoom != roomBefore && onEditorAreaChanged) onEditorAreaChanged();
}

/** The path and the heading of a list stand on one line where the list would show fewer than four rows and both fit whole. */
bool MainComponent::onOneLine (ListId list, int halfHeight, int width)
{
    auto& p = pathOf (list);
    auto& b = list == ListId::groups ? lowerBrowser : browserPanel;
    const bool wanted = Browser::rowsIn (halfHeight - ListPath::height) < 4 && p.compactWidth() + b.headingWidth() <= (float) width;
    p.setCompact (wanted);
    return wanted;
}

void MainComponent::headingsFit()
{
    if (! groups || editor != nullptr) return;
    for (const auto l : { ListId::library, ListId::groups })
    {
        auto& p = pathOf (l);
        auto& b = l == ListId::groups ? lowerBrowser : browserPanel;
        if (! p.isVisible()) continue;
        const int half = b.getHeight() + (p.isCompact() ? 0 : p.getHeight());
        const bool wanted = Browser::rowsIn (half - ListPath::height) < 4 && p.compactWidth() + b.headingWidth() <= (float) b.getWidth();
        if (wanted != p.isCompact() || (wanted && p.getWidth() != juce::roundToInt (std::ceil (p.compactWidth())))) { resized(); return; }
    }
}

bool MainComponent::keyPressed (const juce::KeyPress& k)
{
    StallMonitor::get().noteInput (StallMonitor::nowMs());   // SV-R35
    // SV-R24: undo and redo of metadata edits (text fields handle their own when they have focus).
    if (k.getKeyCode() == 'Z' || k.getKeyCode() == 'z')
        if (k.getModifiers().isCommandDown())
        {
            if (k.getModifiers().isShiftDown()) model.redo(); else model.undo();
            return true;
        }
    if ((k.getKeyCode() == 'E' || k.getKeyCode() == 'e') && k.getModifiers().isCommandDown() && onOpenEditor)
    {
        onOpenEditor();   // E-6: the sample editor on the selected sample
        return true;
    }
    // Screen 02's shortcuts for the selected organisation row: ⇧⌘N new folder inside, ⌘D duplicate,
    // ⌥← collapse everything inside (outside the undo history, D-39).
    if (model.organisationSidebar() && model.source().nodeId > 0)
    {
        const virt::NodeId node { model.source().nodeId };
        const auto mods = k.getModifiers();
        if ((k.getKeyCode() == 'N' || k.getKeyCode() == 'n') && mods.isCommandDown() && mods.isShiftDown())
        {
            if (auto info = model.organisation().node (node); info && virt::childAllowed (info->kind, virt::NodeKind::folder)) model.createNode (node.value, virt::NodeKind::folder);
            return true;
        }
        if ((k.getKeyCode() == 'D' || k.getKeyCode() == 'd') && mods.isCommandDown() && ! mods.isShiftDown())
        {
            model.organise ("Could not duplicate it", [&]() -> sv::Result<void> { auto r = model.organisation().duplicate (node); if (! r) return r.error(); return {}; });
            return true;
        }
        if (k.getKeyCode() == juce::KeyPress::leftKey && mods.isAltDown())
        {
            (void) model.organisation().setCollapsedRecursive (node, true);
            model.rebuildTree();
            sidebar.repaint();
            return true;
        }
        // Screen 02's ↩ for Rename (D-51, deviation 1 resolved): Return renames the selected row while the sidebar
        // has the keyboard focus; elsewhere it keeps Phase 1's meaning (it auditions the selected sample).
        if (k == juce::KeyPress::returnKey && sidebar.hasKeyboardFocus (true))
        {
            sidebar.startRename (node.value);
            return true;
        }
    }
    // SV-BETA-022: Command-A and Escape are the browser's while nothing else has the keyboard (the sidebar and the inspector
    // take the focus when they are clicked; a text field uses both itself).
    if ((k == juce::KeyPress::escapeKey || ((k.getKeyCode() == 'A' || k.getKeyCode() == 'a') && k.getModifiers().isCommandDown()))
        && (sidebar.hasKeyboardFocus (true) || (groups && groups->hasKeyboardFocus (true)) || inspectorPanel.hasKeyboardFocus (true) || ! activeBrowser().isVisible())) return false;
    if (k == juce::KeyPress (juce::KeyPress::upKey, juce::ModifierKeys::commandModifier, 0) && groups) return pathOf (model.activeList()).goUp();   // as in the Finder
    // D-62: an editor lies over the lists. A key must not choose or play what is hidden behind it; Space is the strip's Play and Stop.
    if (editor != nullptr) { if (k != juce::KeyPress (juce::KeyPress::spaceKey)) return false; if (onSpaceForEditor) onSpaceForEditor(); return true; }
    return activeBrowser().keyPressed (k);
}

void MainComponent::paintOverChildren (juce::Graphics&)
{
    if (paintOpen) { StallMonitor::get().endOp (StallMonitor::nowMs()); paintOpen = false; }
}

} // namespace sv::gui
