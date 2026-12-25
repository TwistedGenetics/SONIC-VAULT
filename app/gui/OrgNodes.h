#pragma once
// D-61: what every place that shows organisation rows shares: the Sidebar, the Groups tree (GroupsPanel) and the bar of the
// Collections tab. One planning of drops, one menu, one format for samples dragged out of a list.
#include "AppModel.h"
#include "Organisation.h"
#include <functional>
#include <optional>
#include <vector>

namespace sv::gui {

/** Samples dragged out of one of the two lists: the description given to juce::DragAndDropContainer::startDragging. */
struct DraggedItems
{
    std::vector<virt::ItemRef> refs;               // originals and edited samples, in list order
    std::vector<std::int64_t> itemIds;             // the folder's own references, one for each of refs; empty when the list is not one folder's own
    std::int64_t fromNode = 0;                     // the folder they are shown from; 0: a library, a search
    juce::String firstName;
    juce::var toVar() const;
    static std::optional<DraggedItems> fromVar (const juce::var&);
};

/** The sample editor's tile (EditorHost::tileDragDescription). */
bool isEditorTile (const juce::var&);

/** A row a drop can be planned on, in the coordinates of the component that draws it. */
struct NodeRow
{
    std::int64_t id = 0;
    bool node = true;                              // false: a library, a folder on disk, or a row that is no node
    bool heading = false;                          // a group at the top level
    bool groups = false;                           // drawn in the Groups tree: a heading is a divider
    bool collapsed = false, hasChildren = false;
    float top = 0, height = 0, lineX = 0;          // lineX: where the line between rows starts
};
struct DropPlan
{
    DragView::Mode mode = DragView::Mode::none;
    std::optional<std::int64_t> parent;
    std::optional<std::size_t> position;
    std::int64_t target = 0;
    float lineY = 0, lineX = 0;
    bool after = false;                            // insert: after `row` and everything in it
    bool askFolder = false;                        // a divider: ask for a new folder in it, then put the samples there
    bool move = false;                             // samples: taken out of the folder they come from
    juce::String title, hint;
};
/** An organisation row dragged to height y of `row`. */
DropPlan planNodeOn (AppModel&, std::int64_t dragged, const NodeRow& row, float y, bool copy);
/** Files from the libraries dragged on `row`. dividersAsk: a drop on a divider asks for a new folder (Groups, D-61); else it is refused. */
DropPlan planSamplesOn (AppModel&, const std::vector<std::int64_t>& samples, const NodeRow& row, bool dividersAsk = false);
/** The editor's tile dragged on `row`. */
DropPlan planTileOn (AppModel&, const juce::var& tile, const NodeRow& row, bool dividersAsk = false);
/** Samples dragged out of a list. Between folders of Groups they move, with `copy` they are copied; from anywhere else a
    reference is added and nothing is taken away (owner, D-61). */
DropPlan planItemsOn (AppModel&, const DraggedItems& items, const NodeRow& row, bool copy, bool dividersAsk = true);

/** Does what planNodeOn planned: one undo step, a copy too. */
bool dropNode (AppModel&, std::int64_t dragged, const DropPlan& plan, bool copy);
/** Does what planItemsOn or planSamplesOn planned, as one undo step; with askFolder, `newFolder` is made first in the same step.
    The node they went to. */
std::optional<std::int64_t> dropItems (AppModel&, const DraggedItems& items, const DropPlan& plan, const std::string& newFolder = {});
/** One place up (-1) or down (1) among what stands beside the node; dividers among dividers. */
void nudgeNode (AppModel&, std::int64_t node, int by);

/** What the menu of a row needs from the component that shows the row. Every function may be called after that component is
    gone and then does nothing. */
struct NodeView
{
    std::function<juce::Component*()> owner;       // the window's content, which menus and dialogues cover
    std::function<void (std::int64_t)> rename, colourIcon;
    std::function<void (SmartFolderEditor::Setup)> smartFolder;
    std::function<void()> repaint;
    std::function<void (std::int64_t, std::string)> exportNode;             // unset: no such item
    // Only in Groups:
    bool groups = false;                                                     // a group at the top is called a divider; the items below are offered
    std::function<void (std::optional<std::int64_t>, virt::NodeKind)> create; // makes it and asks for its name; unset: AppModel::createNode
    std::function<void (std::int64_t, bool copy)> choosePlace;               // "Move to..." and "Copy to..." with a list to search
};
std::vector<OrgMenu::Item> nodeMenuItems (AppModel&, std::int64_t node, NodeView view);
/** "folder", "divider", ...: the word for a node in Groups. */
juce::String groupsWordOf (AppModel&, std::int64_t node, virt::NodeKind kind);

} // namespace sv::gui
