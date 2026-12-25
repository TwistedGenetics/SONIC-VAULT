#pragma once
// The areas of the organisation, and where a sample can be put (D-59; docs/architecture/GROUPS-SAVE-ADD-CONTRACT.md,
// sections 2 and 3). Shared by the Groups workspace, Save & Add in the sample editor, and the pack builder.
//
// Nothing here is stored except the recently used destinations. An area follows from where a node is in the tree, so there is
// nothing to migrate and a build that knows no areas opens the same library.
#include "sv/virtual/Organiser.h"
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sv::virt {

/** Where a node belongs. (Libraries, the physical folders, are not nodes.) A node has one area; the tree of another area can
    show it as well: see AreaRow::elsewhere. */
enum class Area { groups, collections, packBuilder };

/** Folders to be made for a destination: each name one level below the one before; samples go in the last one. With a parent,
    all are folders inside it. Without one, the first is a new divider in Groups, so at least two names are needed ("Next
    Track", "Breaks"): a divider holds folders, never samples. */
struct NewFolder
{
    std::optional<NodeId> parent;
    std::vector<std::string> names;
};

/** Exactly one of the two is set; neither or both is refused (checkDestination). */
struct Destination
{
    std::optional<NodeId> node;
    std::optional<NewFolder> create;
};

/** One row of the destination list. */
struct DestinationRow
{
    NodeId id;
    NodeKind kind = NodeKind::folder;
    Area area = Area::collections;
    std::string name;                     // as shown: with "(2)" when others beside it have the same name
    std::string pathText;                 // the containing nodes, "Next Track › Drums"; empty at the top level
    bool holdsItems = false;              // false for a divider: a folder can be made inside it, samples cannot go in it
    std::optional<IconRef> icon;
};

/** The node's area: Pack Builder when it is a pack project or inside one, wherever that is; else Groups when its top node is a
    divider (a group); else Collections. */
Result<Area> areaOf (const Organiser& organiser, NodeId node);

/** One row of an area's tree, in display order: each node before what is inside it. */
struct AreaRow
{
    NodeId id;
    std::optional<NodeId> parent;         // the row it is under in this tree; none for a top row
    int depth = 1;                        // 1 for a top row
    NodeKind kind = NodeKind::folder;
    std::string uuid, name;               // name as shown, with "(2)" when others beside it have the same name
    std::string pathText;                 // only for a top row that is inside other nodes: where it is
    Area area = Area::collections;        // the node's own area (areaOf)
    bool elsewhere = false;               // shown here as well, but its area is another one
    bool collapsed = false, hasChildren = false;
    std::optional<std::string> colour;
    std::optional<IconRef> icon;
};

/** The tree of one area.
     - Groups: every tree whose top node is a divider, whole.
     - Collections: every other tree but the pack projects at the top, whole; then every collection that is below a divider,
       with where it is.
     - Pack Builder: every pack project, wherever it is, with everything in it.
    Every node that can be reached from the top is in at least one. Rows under a collapsed node are included. */
Result<std::vector<AreaRow>> areaTree (const Organiser& organiser, Area area);

/** "Find in Groups": the rows whose own name has at least one of the words, and that have all of them with the names they are
    inside, as indices into `rows` (a whole areaTree) in its order. Words, case and accents as in destinations(); smart folders
    are found too. Nothing typed finds nothing. */
std::vector<std::size_t> findRows (const std::vector<AreaRow>& rows, std::string_view search);
/** A row of an area's tree in the chooser of a place, as an index into the tree. */
struct PlaceRow
{
    std::size_t index;
    /** How well it has what was searched for: 3 every word in its own name, 2 some of them there and the rest in what it is inside,
        1 all of them in what it is inside; 0 none of that: it is on the way to one that has them, or nothing was typed. */
    int match = 0;
};
/** The rows of a whole areaTree that the chooser shows, in its order: smart folders never, nothing typed all others; else those that
    have every word in the name or in the names they are inside, and the way to them. Words, case and accents as in destinations(). */
std::vector<PlaceRow> placeRows (const std::vector<AreaRow>& rows, std::string_view search);
/** Nodes that no tree can show: their parents refer to each other in a loop, or a node they are in is marked as deleted.
    Empty in every library the app made. For Library Health and for tests. */
Result<std::vector<NodeId>> unreachableNodes (const Organiser& organiser);

/** Where samples can go, and the dividers a folder can be made in; smart folders are left out. `search`: every word must occur
    in the name or in the names it is inside, in any order, whatever the case and accents. First the rows whose own name has
    every word, then those whose own name has some, then those found by where they are; within each, Groups, Collections, Pack
    Builder in tree order. At most `limit` rows. */
Result<std::vector<DestinationRow>> destinations (const Organiser& organiser, std::string_view search, std::size_t limit);

/** Whether samples can be put there; the reason when not. Changes nothing. */
Result<void> checkDestination (const Organiser& organiser, const Destination& destination);
/** The node to add to: the one given, or the last of the new folders. All are made now, as one undo step of their own or, inside
    Organiser::batch, as part of that step; all or none. Refuses what checkDestination refuses. */
Result<NodeId> openDestination (Organiser& organiser, const Destination& destination);

inline constexpr std::size_t maxRecentDestinations = 8;
/** Remembers the node as the one used last (app_meta, "recent_destinations"; not an undo step). Inside a transaction it is
    part of it. Remembering never adds anything to the node. */
Result<void> rememberDestination (Organiser& organiser, NodeId node);
/** The destinations used last, newest first. A node that was removed is left out, and is back when the removal is undone, as
    long as nothing was remembered in between. */
Result<std::vector<DestinationRow>> recentDestinations (const Organiser& organiser);

} // namespace sv::virt
