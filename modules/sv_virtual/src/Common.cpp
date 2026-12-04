#include "sv/virtual/CollectionStore.h"

namespace sv::virt {

std::string_view toString (NodeKind k)
{
    switch (k)
    {
        case NodeKind::group: return "group";
        case NodeKind::folder: return "folder";
        case NodeKind::collection: return "collection";
        case NodeKind::smartFolder: return "smart_folder";
        case NodeKind::songProject: return "song_project";
        case NodeKind::packProject: return "pack_project";
    }
    return "folder";
}

std::optional<NodeKind> nodeKindFromString (std::string_view s)
{
    for (auto k : { NodeKind::group, NodeKind::folder, NodeKind::collection, NodeKind::smartFolder, NodeKind::songProject, NodeKind::packProject })
        if (toString (k) == s) return k;
    return std::nullopt;
}

} // namespace sv::virt
