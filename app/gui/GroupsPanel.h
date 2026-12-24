#pragma once
// D-59, D-61: the lower-left tree. It shows Groups (contract GROUPS-SAVE-ADD-CONTRACT.md, sections 2 and 8): every divider
// with its folders, subfolders and collections, from sv_virtual's areaTree. Stream L places it in the main window
// (MainComponent); stream G writes it. Libraries and searches stay in the Sidebar above it.
#include "AppModel.h"
#include "OrgNodes.h"
#include "Organisation.h"
#include <functional>
#include <memory>
#include <optional>

namespace sv::gui {

class GroupsPanel final : public juce::Component, public juce::TooltipClient, public juce::FileDragAndDropTarget, public juce::DragAndDropTarget,
                          private juce::Timer, private juce::ScrollBar::Listener
{
public:
    explicit GroupsPanel (AppModel&);
    ~GroupsPanel() override;

    // ---- for the main window (stream L) ---------------------------------------------------------------------
    /** The person chose this node (a click, the keyboard, a node just made, or where samples were dropped). The panel has already
        set the Groups list's source (AppModel::ListScope); this is for what else the window does. A divider is chosen too: it
        holds no samples itself. Never called by reveal() or setChosen(). */
    std::function<void (std::int64_t node)> onChoose;
    /** The highlighted node. 0 when nothing is chosen. setChosen only draws: call it when the lower half shows another node
        for a reason of its own (its path, a restart). */
    std::int64_t chosen() const;
    void setChosen (std::int64_t node);
    /** Opens what the node is in, scrolls to it and highlights it. The panel is opened when it was closed. */
    void reveal (std::int64_t node);
    /** Closed, only the heading is left; the main window gives it headingHeight() and the rest to the upper half. */
    void setOpen (bool open);
    bool isOpen() const;
    int headingHeight() const;
    /** Open or closed changed: lay the window out again. `kept` is false when a drag opened the panel only on its way (and when it
        closes again after it): do not write that to the settings. */
    std::function<void (bool open, bool kept)> onOpenChanged;
    /** A drag rests on the closed heading (the panel calls this itself; the main window may too, from its own drop areas): opens
        the panel for the time of the drag. dragEnded (dropped) closes it again unless something was dropped in Groups. */
    void springOpenForDrag();
    void dragEnded (bool droppedHere);
    /** The organisation changed (AppModel::onTreeChanged or whatever the window uses today): read the tree again. Cheap when
        nothing changed. */
    void refresh();
    /** The keyboard goes to the tree. */
    void focusTree();

    // ---- hooks as the Sidebar has them ------------------------------------------------------------------------
    std::function<void (std::int64_t editorToken, std::int64_t node)> onEditorTileDropped;
    std::function<void (std::int64_t node, std::string name)> onExportNode;
    /** The tile dropped, with a place that may be a folder still to be made (dropped on a divider and named): saved, made and added
        in one step by Save & Add. Not set: the folder is made first, a step of its own, and onEditorTileDropped is called. */
    std::function<void (std::int64_t editorToken, virt::Destination)> onEditorTileTo;
    /** SV-ENG-023: the question that a dropped tile led to is answered, or cancelled: its editor's window comes forward again. */
    std::function<void (std::int64_t editorToken)> onEditorTileAnswered;

    // ---- the same names as the Sidebar's, so that one check can work on a row wherever it is shown ---------------
    /** The node's row in this component's coordinates; empty when it is not in the list as it is open now, or scrolled away. */
    juce::Rectangle<int> rowBounds (std::int64_t node);
    /** Scrolls so that the row can be seen, opening nothing. False when a closed folder or the search hides it. */
    bool scrollToRow (std::int64_t node);
    OrgMenu* showNodeMenu (std::int64_t node, std::optional<juce::Point<int>> at = {});
    ColourIconPopover* showColourIcon (std::int64_t node);
    void startRename (std::int64_t node);
    juce::TextEditor* renameField() const;
    juce::TextEditor& findField();
    juce::ScrollBar& scrollBar();
    juce::Rectangle<int> treeArea() const;
    /** Where the open-close mark of a row is. */
    juce::Point<int> chevronOf (std::int64_t node);
    /** Where the row's own plus is (D-62): a new folder in that divider or folder. 0, 0 when it has none: no folder can go there. */
    juce::Point<int> plusOf (std::int64_t node);
    /** What the tooltip says at a place of this component. */
    juce::String tipAt (juce::Point<int>);
    /** How many rows the list has as it is open now, and the text beside the search field. */
    int rowCount();
    /** Whether in every row icon, name, count, plus and dots are beside each other without touching, at the width there is now. */
    bool partsApart();
    juce::String foundText();
    /** What the words at the pointer say a drop will do now; empty when nothing is dragged over the tree or it goes between rows. */
    juce::String dropText() const;
    /** What the plus offers. */
    juce::PopupMenu newMenu();
    /** Makes a node in `parent` (nothing: a divider), shows it and asks for its name in place. The name typed then belongs to the same
        undo step (D-62). */
    std::optional<std::int64_t> create (std::optional<std::int64_t> parent, virt::NodeKind kind);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    juce::String getTooltip() override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragMove (const juce::StringArray&, int x, int y) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int x, int y) override;
    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragMove (const SourceDetails&) override;
    void itemDragExit (const SourceDetails&) override;
    void itemDropped (const SourceDetails&) override;

private:
    void timerCallback() override;
    void scrollBarMoved (juce::ScrollBar*, double) override;
    struct Impl;
    std::unique_ptr<Impl> impl;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GroupsPanel)
};

} // namespace sv::gui
