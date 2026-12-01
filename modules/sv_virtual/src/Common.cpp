#include "sv/virtual/CollectionStore.h"
#include "sv/virtual/Result.h"

namespace sv::virt {

std::string_view errorCodeName (ErrorCode c)
{
    switch (c)
    {
        case ErrorCode::notFound: return "not-found";
        case ErrorCode::invalidArgument: return "invalid-argument";
        case ErrorCode::notAllowed: return "not-allowed";
        case ErrorCode::cycle: return "cycle";
        case ErrorCode::depthLimit: return "depth-limit";
        case ErrorCode::conflict: return "conflict";
        case ErrorCode::nothingToUndo: return "nothing-to-undo";
        case ErrorCode::schemaUnsupported: return "schema-unsupported";
        case ErrorCode::io: return "io";
        case ErrorCode::damaged: return "damaged";
        case ErrorCode::newerVersion: return "newer-version";
        case ErrorCode::unsupported: return "unsupported";
        case ErrorCode::tooLarge: return "too-large";
        case ErrorCode::tooSmall: return "too-small";
        case ErrorCode::notPng: return "not-png";
        case ErrorCode::unresolved: return "unresolved";
        case ErrorCode::database: return "database";
    }
    return "unknown";
}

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
