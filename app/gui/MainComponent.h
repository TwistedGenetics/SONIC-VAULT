#pragma once
#include "AppModel.h"
#include "CollectionsBar.h"
#include "GroupsPanel.h"
#include "Inspector.h"
#include "ListPath.h"
#include "LoudnessView.h"
#include "Panels.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace sv::gui {

/** Sizes of the resizable panels. A size of -1 means the theme token's default (the mockup's size).
    Hidden panels keep their size so showing them again restores it (SV-R08). */
struct PanelLayout
{
    int sidebar = -1, inspector = -1, rack = -1;
    bool sidebarHidden = false, inspectorHidden = false, rackHidden = false;
    /** D-61: the part of the height the upper half (Libraries and its samples) has, and whether Groups is closed to its
        heading. A settings file from before has neither: half and half, open. */
    double upperShare = 0.5;
    bool groupsClosed = false;
    bool operator== (const PanelLayout&) const = default;
};

class Divider;

class MeasurePanel;

/** The Concept 2 main window: rail | sidebar | browser | inspector over the module rack and the
    audition strip. Panel sizes start at the theme tokens' sizes; dividers between panels resize
    them (drag) and collapse or restore them (double-click). */
class MainComponent final : public juce::Component, public juce::DragAndDropContainer, private juce::Timer
{
public:
    explicit MainComponent (AppModel& m);
    ~MainComponent() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    /** The library's list: the only one while the Groups area is off. */
    Browser& browser() { return browserPanel; }
    editor::gui::LoudPanel& loudPanel() { return loudQuestion; }

    // ---- two halves, one bar (D-61; docs/architecture/GROUPS-SAVE-ADD-GUI.md) ------------------------------------
    /** On: Libraries and its samples above, Groups and its samples below. Off: the window of 3e40c8d6. */
    void setGroupsArea (bool on);
    /** What a new main component starts with: on, in the app, the self-tests and the pictures; --without-groups-area gives the window
        of 3e40c8d6, for its approved reference pictures only. */
    static inline bool startWithGroupsArea = true;
    bool groupsArea() const { return groups != nullptr; }
    Browser& groupsBrowser() { return lowerBrowser; }
    /** The list the keys, the inspector and the menus are about: the one a sample was chosen in last. */
    Browser& activeBrowser() { return model.activeList() == ListId::groups ? lowerBrowser : browserPanel; }
    GroupsPanel* groupsPanel() { return groups.get(); }
    /** What the Collections tab offers, above the upper samples; nullptr while it is not shown. */
    CollectionsBar* collectionsBar() { return collections && top.shownTab() == 1 ? collections.get() : nullptr; }
    ListPath& pathOf (ListId l) { return l == ListId::groups ? lowerPath : upperPath; }
    /** Shows a folder of Groups in the lower half, as a click on it in the tree does. */
    void showInGroups (std::int64_t node);
    /** The bar between the halves, in this component's coordinates (empty when there is none). */
    juce::Rectangle<int> halvesBar() const;

    // ---- the sample editor inside the window (D-61; stream S) ----------------------------------------------------
    /** It covers both sample lists, the inspector and the module rack. Both folder lists, the rail, the top bar and the
        audition strip stay. nullptr: the lists are back as they were. Not owned; the panel layout is not changed. */
    void setEditorView (juce::Component* view);
    juce::Component* editorView() const { return editor; }
    /** The area it has, or would have if one were set now. */
    juce::Rectangle<int> editorArea() const { return editorRoom; }
    /** After resized() and after a divider was moved, when that area has changed. */
    std::function<void()> onEditorAreaChanged;
    /** The space bar while an editor lies over the lists: that editor's (R06-01). */
    std::function<void()> onSpaceForEditor;
    std::function<void()> onKeysForEditor;       // a key went down or up while the editor is docked (SV-ENG-042)
    bool keyStateChanged (bool) override { if (onKeysForEditor) onKeysForEditor(); return false; }
    /** The person went somewhere in a folder list while the editor covers the samples. */
    std::function<void()> onChosenBehindEditor;
    Inspector& inspector() { return inspectorPanel; }
    TopBar& topBar() { return top; }
    Rail& railBar() { return rail; }
    /** Organisation screens 01 (deviation 7) and 07 (deviation 4): the rail's highlight and the highlighted tab follow
        what is browsed (the source), not the last icon or tab clicked. No database work here (SV-R26): the node's kind is
        the model's (AppModel::sourceIsCollection, asked once when the source is set). */
    void syncChromeToSource();
    Sidebar& sidebarView() { return sidebar; }
    MeasurePanel& measurePanel() { return *measure; }
    void refreshAll();
    /** Samples dragged out of the window become a drag of their files (into a DAW or the Finder); nothing is moved. */
    bool shouldDropFilesWhenDraggedExternally (const juce::DragAndDropTarget::SourceDetails&, juce::StringArray& files, bool& canMoveFiles) override;

    enum class Panel { sidebar, inspector, rack };
    PanelLayout panelLayout() const { return layout; }
    void setPanelLayout (const PanelLayout& l);
    void setPanelHidden (Panel p, bool hidden);
    bool panelHidden (Panel p) const;
    void resetPanelSizes();
    /** Called after the user resizes, hides or shows a panel (to persist the layout). */
    std::function<void()> onLayoutChanged;
    /** E-6: Command-E asks to open the sample editor on the selected sample. */
    std::function<void()> onOpenEditor;
    /** doc 10: the sample editor `editorToken` had its tile dropped on folder or collection `node` (integration-work/A-virtual). */
    std::function<void (std::int64_t editorToken, std::int64_t node)> onEditorTileDropped;

    /** Stream F hook (D-51): the Pack builder tab's content, made when the tab is chosen (none: the tab's message). */
    std::function<std::unique_ptr<juce::Component>()> makePackBuilder;
    /** Stream F hook (D-51, the self-test): shows a top-bar tab as a click on it does. */
    void selectTab (int tab) { showTab (tab); }
private:
    bool paintOpen = false;
    int sizeOf (Panel p) const;
    bool rackMakesRoom = false;                     // D-61: hidden by the start arrangement alone, for the rows of the lists
    void headingsFit();                             // lays out again when a list's path and heading now fit on one line, or no longer do
    bool onOneLine (ListId list, int halfHeight, int width);
    void dragPanel (Panel p, int startSize, int delta);
    void layoutChanged();
    void timerCallback() override;
    void showTab (int tab);
    void dragHalves (int startUpper, int delta);
    void goTo (ListId list, const Source& s);
    AppModel& model;
    TopBar top;
    Rail rail;
    Sidebar sidebar;
    Browser browserPanel, lowerBrowser;
    editor::gui::LoudPanel loudQuestion;         // D-74, D-77: a very loud sound, played from the lists
    juce::Component::SafePointer<juce::Component> askedFrom;      // the window it was played from, when that is another one
    ListPath upperPath, lowerPath;
    std::unique_ptr<GroupsPanel> groups;            // while the Groups area is on
    std::unique_ptr<CollectionsBar> collections;    // likewise; seen while the Collections tab is chosen
    juce::Component* editor = nullptr;
    juce::Rectangle<int> editorRoom;
    Source librarySeen;
    Inspector inspectorPanel;
    Rack rack;
    AuditionBar audition;
    juce::String phaseMessage;
    // The tabs (showTab): which one is shown, whether the browser lists Browse's (0) or Review's (3) samples, and what the
    // other of the two had, to go back to.
    struct Listed { Source source; SelectionSet selection; double scroll = 0; };
    int shownTab = 0, listing = 0;
    std::optional<Listed> browseList, reviewList, collectionList;
    juce::Rectangle<int> phaseArea;
    std::unique_ptr<juce::Component> packBuilder;   // Stream F hook (D-51)
    std::unique_ptr<MeasurePanel> measure;          // workstream C hook (D-57 section 5): progress of a measurement
    PanelLayout layout;
    std::unique_ptr<Divider> sidebarDivider, inspectorDivider, rackDivider, halvesDivider;
    /** SV-R35: notes every mouse and key input for the responsiveness report (time since input). */
    struct InputNoter : juce::MouseListener
    {
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    } inputNoter;
    juce::TooltipWindow tooltips { this, 700 };
};

} // namespace sv::gui
