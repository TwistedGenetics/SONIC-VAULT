#pragma once
// The panels of the Concept 2 "Modular" main window (ADR-0008): top bar, section rail, sidebar,
// sample browser, module rack and audition strip. The inspector is in Inspector.h.
#include "AppModel.h"
#include "Organisation.h"
#include "OrgNodes.h"
#include "LibraryDrop.h"
#include "Theme.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace sv::gui {

/** Owner question A-Q9 (organisation screen 01 deviation 8), for candidate renders only: no scope control in the top bar
    while a folder or collection of the organisation sidebar is browsed without search words. Off by default (SV-R43). */
void setCandidateScopeHiding (bool on);

class TopBar final : public juce::Component, public juce::TooltipClient, private juce::TextEditor::Listener
{
public:
    explicit TopBar (AppModel& m);
    juce::String getTooltip() override;     // the whole status line, when it does not fit
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    void updateFromModel();
    std::function<void (int)> onTab;
    std::function<void()> onScopeChanged;   // SV-R43: the sidebar shows the new scope
    int activeTab = 0;
    /** Organisation screen 07 (deviation 4): while Browse shows a collection, the Collections tab is the highlighted one.
        -1: the highlight is activeTab's. Set by MainComponent from the source; the content shown is still Browse's. */
    int sourceTab = -1;
    int shownTab() const { return activeTab == 0 && sourceTab > 0 ? sourceTab : activeTab; }
    juce::Rectangle<float> tabBounds (int i) const { return tabArea (i); }
    juce::TextEditor& searchField() { return search; }
    void showScopeMenu();
    juce::Rectangle<int> scopeArea() const { return scopeBox; }
    // SV-BETA-013 (workstream C): the reading of the field ("Smart" or "Text"), and each filter's own remove mark.
    void showModeMenu();
    juce::Rectangle<int> modeArea() const { return modeBox; }
    const std::vector<std::pair<std::string, juce::Rectangle<float>>>& chipAreas() const { return chipBoxes; }
    int chipsBehindMore() const { return (int) hiddenChips.size(); }
    bool behindMore (const std::string& id) const { for (auto& c : hiddenChips) if (c.id == id) return true; return false; }
    void removeFilter (const std::string& id);              // what the x of a filter and the "+N" menu do
private:
    void textEditorTextChanged (juce::TextEditor&) override;
    void textEditorReturnKeyPressed (juce::TextEditor&) override;
    juce::Rectangle<float> tabArea (int i) const;
    AppModel& model;
    juce::TextEditor search;
    juce::Rectangle<int> searchBox, scopeBox, modeBox;
    std::vector<std::pair<std::string, juce::Rectangle<float>>> chipBoxes;   // as painted; "more": the ones below
    std::vector<search::Chip> hiddenChips;                                   // filters with no room of their own
public:
    juce::Rectangle<int> searchArea() const { return searchBox; }
private:
    juce::Rectangle<float> statusArea;
    bool statusCut = false;
    juce::String statusLine, cpuLine, scopeText, midiLine;
    std::int64_t reviewCount = 0;
};

class Rail final : public juce::Component
{
public:
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    std::function<void (int)> onSelect;
    int active = 0;
    static constexpr const char* icons[] = { "ui.libraries", "ui.collections", "ui.smart", "ui.favourites", "ui.duplicates", "ui.missing" };
    static constexpr const char* tips[] = { "Libraries", "Collections", "Smart folders", "Favourites", "Duplicates", "Missing files" };
    juce::Rectangle<float> buttonBounds (int i) const { return button (i); }   // for the self-test's clicks
private:
    juce::Rectangle<float> button (int i) const;
};

class Sidebar final : public juce::Component, public juce::TooltipClient, public juce::FileDragAndDropTarget, public juce::DragAndDropTarget,
                      private juce::Timer
{
public:
    explicit Sidebar (AppModel& m);                // D-51: Return renames the pressed row
    void resized() override { placeLibraryDrop(); }
    /** D-61, with Groups below: "Libraries" as a heading like the one of Groups, with "+" and a menu. 0 without Groups. */
    int headingHeight() const { return model.organisationSidebar() && model.groupsBelow() ? 42 : 0; }
    juce::Rectangle<int> addButton() const { return { getWidth() - 66, 6, 28, 30 }; }
    juce::Rectangle<int> moreButton() const { return { getWidth() - 36, 6, 28, 30 }; }
    std::function<void()> onAddLibrary;            // as File > Add Library Folder...
    juce::PopupMenu librariesMenu();
    LibraryDrop& folderDrop() { return libraryDrop; }   // D-61: folders from Finder on Libraries (stream X)
    ~Sidebar() override;
    // Screen 04: drag and drop. Rows are dragged inside the sidebar; samples arrive as files (from the
    // browser, which drags the original files out, or from the Finder) and become references.
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragMove (const juce::StringArray& files, int x, int y) override;
    void fileDragExit (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;
    // doc 10 (integration-work/A-virtual): the sample editor's tile dragged from its window onto a folder or
    // collection adds that editor's virtual sample there. The editor (EditorHost) starts the drag; the drop
    // is handed back to it through onEditorTileDropped (it asks to save first when it has unsaved changes).
    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragMove (const SourceDetails&) override;
    void itemDragExit (const SourceDetails&) override;
    void itemDropped (const SourceDetails&) override;
    std::function<void (std::int64_t editorToken, std::int64_t node)> onEditorTileDropped;
    /** Stream F hook (D-51): "Export..." in the right-click menu of a folder, collection, project or smart folder,
        and of a library's folder. Unset: no such item. */
    std::function<void (std::int64_t node, std::string name)> onExportNode;
    std::function<void (std::int64_t libraryId, std::string relPath, std::string name)> onExportLibraryFolder;
    /** Screenshots: the feedback of dragging `node` (or, with nodes empty, these samples) to `at` (sidebar
        coordinates), exactly as during a real drag. */
    void previewNodeDrag (std::int64_t node, juce::Point<float> at, bool copy = false);
    void previewSampleDrag (const std::vector<std::int64_t>& samples, const juce::String& firstName, juce::Point<float> at);
    void endDragPreview();
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    /** Full names and locations for truncated rows (SV-R17). */
    juce::String getTooltip() override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void scrollTo (TreeItem::Kind kind, const std::string& label = {});
    int selectedRow = -1;
    // Organisation sidebar (Stream B): the heading under the pointer shows its "+" (screenshots set it).
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void setHoverLabel (const std::string& label);
    /** Screen 02: the context menu of an organisation row (group, folder, collection, smart folder,
        project), at `at` in the menu owner's coordinates (nothing: below the row). The row gets a focus
        ring while the menu is open. Returns the menu (screenshots highlight an item). */
    OrgMenu* showNodeMenu (std::int64_t node, std::optional<juce::Point<int>> at = {});
    /** Screen 03: the colour and icon popover beside the row. */
    ColourIconPopover* showColourIcon (std::int64_t node);
    /** Inline rename of an organisation row (Return keeps, Escape cancels). */
    void startRename (std::int64_t node);
    /** The row of an organisation node in this component's coordinates (empty when not shown). */
    juce::Rectangle<int> rowBounds (std::int64_t node) const;
    std::int64_t contextNode = 0;      // the right-clicked row: drawn with a focus ring
    /** SV-BETA-001 (D-57): what the "New..." row (and File > New) offers: everything the top level holds. */
    juce::PopupMenu addRootMenu();
    /** Makes one at the top level (one undo step), shows it and asks for its name in place. */
    std::optional<std::int64_t> createAtRoot (virt::NodeKind kind);
private:
    int rowHeight (const TreeItem& t) const;
    void paintOrganisation (juce::Graphics&);
    float organisationTop() const;
    void organisationClick (const juce::MouseEvent&);
    void showAddMenu (const TreeItem& heading);
    void showAddRootMenu();
    void openSmartFolderEditor (SmartFolderEditor::Setup setup);
    juce::Component* overlayOwner();
    std::optional<NodeRow> nodeRowAt (float y, bool wholeRow) const;
    DropPlan planNodeDrop (std::int64_t dragged, juce::Point<float> p, bool copy);
    DropPlan planSampleDrop (const std::vector<std::int64_t>& samples, juce::Point<float> p);
    DropPlan planVirtualDrop (const juce::var& tile, juce::Point<float> p);
    void showDrag (const DropPlan& plan, juce::Point<float> at, const juce::String& chip, const std::string& icon, juce::Colour colour, int badge);
    void timerCallback() override;
    DragView drag;
    std::unique_ptr<DragOverlay> overlay;
    std::int64_t pressedNode = 0, hoverOpenNode = 0;
    bool draggingNode = false;
    std::vector<std::int64_t> fileDragSamples;
    std::unique_ptr<juce::TextEditor> renameEditor;
    std::int64_t renaming = 0;
    void finishRename (bool commit);
    int hoverRow = -1, hoverButton = 0;
    const TreeItem* itemAt (float y) const;
    void showLibraryMenu (std::int64_t libraryId);
    AppModel& model;
    float scroll = 0;
    std::unique_ptr<juce::FileChooser> chooser;
    LibraryDrop libraryDrop { model };
    juce::Rectangle<int> libraryDropArea() const;       // from below the Libraries heading to the bottom, as far as it is in view
    void placeLibraryDrop();
};

class Browser final : public juce::Component, public juce::TooltipClient, public juce::FileDragAndDropTarget, public juce::DragAndDropTarget, private juce::ScrollBar::Listener
{
public:
    /** The List view's columns for a width (tests read them too). */
    struct Columns { float name, category, pitch, length; bool rating = true; };       // widths, from the start of the name
    Columns columnWidths (float width) const;
    /** One class, made twice (D-61): `list` is the one it shows, whichever is active. Every method that asks the model opens
        that list's scope first, and so does every callback that needs rows or the selection. */
    explicit Browser (AppModel& m, ListId list = ListId::library);
    ListId listShown() const { return which; }
    /** D-61, where the height is short: the left `width` of this list's heading belongs to its path (ListPath), so both stand on
        one line; the views and the order are then one menu. 0: a heading of its own, as always. */
    void setPathRoom (int width) { if (pathRoom != width) { pathRoom = width; repaint(); } }
    /** What the heading needs beside the path: how many samples there are or are chosen, and the menu. */
    float headingWidth() const;
    /** How many whole rows of the List view a list of this height shows. */
    static int rowsIn (int height);
    int rowsInView() const { return rowsIn (getHeight()); }
    // D-61: samples dropped on the Groups list go to the folder it shows (planned and done as a drop on that folder in the
    // tree is: OrgNodes.h). The library's list takes no drops. Files stay where they are.
    bool isInterestedInFileDrag (const juce::StringArray&) override { return which == ListId::groups; }
    void fileDragMove (const juce::StringArray& files, int x, int y) override;
    void fileDragExit (const juce::StringArray&) override { endDrop(); }
    void filesDropped (const juce::StringArray& files, int x, int y) override;
    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragMove (const SourceDetails&) override;
    void itemDragExit (const SourceDetails&) override { endDrop(); }
    void itemDropped (const SourceDetails&) override;
    /** The sample editor's tile was dropped on the folder shown (doc 10). */
    std::function<void (std::int64_t editorToken, std::int64_t node)> onEditorTileDropped;
    /** The files behind the drag that runs, when it leaves the window; what cannot be offered is said in the status line. */
    juce::StringArray takeDraggedFiles() { if (draggedLeftOut.isNotEmpty()) model.sayInStatusLine (draggedLeftOut.toStdString()); return draggedFiles; }
    /** The rows a drag from row `index` carries: every chosen one when it is one of several, else that row. */
    std::optional<DraggedItems> itemsToDrag (int index);
    /** What a drop here would do, as the person reads it during the drag; empty when nothing is dragged over the list. */
    juce::String dropText() const { return dropNote; }
    juce::String getTooltip() override;
    /** Right-click: Reveal in Finder and the content type (SV-R13). */
    void showItemMenu (int index);
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void focusGained (FocusChangeType) override { repaint(); }      // with two lists, the one with the keyboard shows it
    void focusLost (FocusChangeType) override { repaint(); }
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void updateFromModel();
    /** Screen 07 (Stream B, captures and the self-test): shows a row of the saved order as it looks while dragged
        to before row `to` (the insert line and the chip at the pointer), without moving anything. False when the
        list is not a saved order or the row cannot be dragged (a reference not found). */
    bool previewReorder (int from, int to);
    void endReorderPreview();
    /** Tests: ends a row drag as the mouse button's release does (the move, if the rows are still there). */
    void dropReorder();
    juce::Rectangle<float> reorderChipBounds() const { return reorderChip; }
    void ensureSelectionVisible();
    double scrollPosition() const { return scrollY; }
    /** Back to a position noted earlier, once the results it belongs to are listed. */
    void setScrollPosition (double y) { wantedScroll = y; updateFromModel(); }
    /** Tests: where row `index` is drawn, in this component's coordinates (scrolled). */
    void visibilityChanged() override;
    juce::Rectangle<float> boundsOfRow (int index) const { return itemBounds (index); }
    /** Double-click on a virtual sample's row (doc 10): open it in the sample editor. */
    void mouseDoubleClick (const juce::MouseEvent&) override;
    std::function<void()> onOpenVirtual;
    /** SV-BETA-022: "Export..." in the menu of the selection. */
    std::function<void()> onExportSelection;
    /** The original files a drag of row `index` offers: every chosen sample when the row is one of several chosen, else the
        row's own. A file that is not there now is left out. Read-only: files are offered, never moved. */
    /** The files a drag from this row offers: every selected file, or that row's. `leftOut`: what is not offered and why, for
        the status line; empty when nothing is left out. Reads the library, never the disk. */
    juce::StringArray filesToDrag (int index, juce::String* leftOut = nullptr);
    /** "3 selected", with how many a search hides; empty when one listed row (or none) is chosen, as in Phase 1. */
    juce::String selectionText() const;
    /** Tests: the menu a right-click on row `index` shows for a selection of several (its text and what it does). */
    juce::PopupMenu selectionMenu();
    /** What is said before `n` samples are edited together when a search hides some of the selected ones; empty when all
        of them are listed (then the edit is made at once). */
    juce::String hiddenEditWarning (std::size_t n) const;
private:
    void scrollBarMoved (juce::ScrollBar*, double) override;
    juce::Rectangle<int> content() const;
    int columns() const;
    bool drawsWaveforms() const;
    float itemHeight() const;
    juce::Rectangle<float> itemBounds (int index) const;
    int indexAt (juce::Point<int> p) const;
    void paintItem (juce::Graphics&, int index, juce::Rectangle<float> r, bool selected);
    juce::Rectangle<float> viewButton (int i) const;
    // D-61: with four lists in the window this one can be narrow. The columns then take what there is, the least needed ones
    // go first, and the five views become one button with a menu. Wide lists, and the window without Groups, are as approved.
    bool narrow() const;
    int pathRoom = 0;
    AppModel& model;
    const ListId which;
    juce::String dropNote;
    bool dropRefused = false, dropCopies = false;
    NodeRow shownNode();                                  // the folder shown, as a row that things are dropped on
    void showDrop (const DropPlan& plan);
    void endDrop() { dropNote = {}; repaint(); }
    void doDrop (const DraggedItems& items, const DropPlan& plan);
    std::vector<std::int64_t> droppedSamples (const juce::StringArray& files);
    juce::ScrollBar scrollBar { true };
    double scrollY = 0;
    std::optional<double> wantedScroll;
    /** Makes the edit; when some of the samples are not in the list, only after the person has been told how many samples
        it changes and has agreed. */
    void editSelected (std::size_t n, const juce::String& what, std::function<void()> edit);
    juce::StringArray draggedFiles;    // the files behind the drag that runs, should it leave the window; what is left out, said then
    juce::String draggedLeftOut;
    bool dragStarted = false;
    int pressedInSelection = -1;       // a press on one of several chosen rows: it may start a drag of them all, so the click's
                                       // own selection waits for the release
    void askForTag (std::vector<std::int64_t> ids);
    // Screen 07: the saved order of a collection or folder (drag by the handle, ⌥⌘↑/↓).
    bool manualList() const;
    void mouseUp (const juce::MouseEvent&) override;
    int reorderFrom = -1, reorderTo = -1;                     // indices, valid only straight after syncReorder()
    // A row drag holds what is dragged and where the line stands as row identities (Stream 1, D-53): the list can be made
    // again while the button is down (a scan ending, an edit elsewhere), and an index would then name another row.
    std::optional<AppModel::RowIdentity> reorderRow, reorderBefore;
    bool reorderAtEnd = false;
    void setReorderTarget (int to);
    bool syncReorder();
    juce::Point<float> reorderPointer;                        // screen 07 deviation 5: where the dragged row's chip is drawn (Stream B)
    juce::Rectangle<float> reorderChip;                       // the chip as last drawn (empty when none)
    juce::Rectangle<float> orderBox, playBox;                 // playBox: screen 07's "Play in order" (Stream B, D-51)
    std::unique_ptr<OrderPlayer> orderPlayer;
};

class Rack final : public juce::Component
{
public:
    explicit Rack (AppModel& m) : model (m) {}
    /** The line under the waveform: what the sound is, and where it is edited. */
    static juce::String lineBelow (AppModel& model, const search::Row& row, bool wide);
    void visibilityChanged() override;
    void paint (juce::Graphics&) override;
private:
    AppModel& model;
};

class AuditionBar final : public juce::Component
{
public:
    explicit AuditionBar (AppModel& m);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    juce::Rectangle<float> transportButton (int i) const;      // 0 Play, 1 Stop, 2 Repeat
private:
    juce::Rectangle<float> keyboardArea() const;
    juce::Rectangle<float> midiArea() const;
    AppModel& model;
    juce::Slider volume;
};

} // namespace sv::gui
