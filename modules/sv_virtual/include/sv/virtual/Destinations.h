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

/** A folder to be made for a destination. Without a parent it is made at the top level, which is in Collections.
    `divider`: a divider (a group). It holds folders, never samples, so a divider alone is refused as a destination. */
struct NewFolder
{
    std::optional<NodeId> parent;
    std::string name;
    bool divider = false;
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

} // namespace sv::virt
