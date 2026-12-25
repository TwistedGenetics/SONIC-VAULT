#pragma once
// User PNG icons (Stream B, item 4). An imported icon is checked completely (png::decode) and stored as
// app data, <icon folder>/<sha256>.png, never inside a sample library; the user's original file is only
// read. The icons table (schema 2) records it by content hash, so importing the same image twice gives
// the same icon.
#include "sv/virtual/Organiser.h"
#include "sv/virtual/Png.h"
#include <filesystem>
#include <string>
#include <string_view>

namespace sv::virt {

struct IconImport
{
    std::int64_t iconId = 0;
    std::string sha256;              // 64 hex digits: of the stored canonical file (png::canonicalise), not of the original
    int width = 0, height = 0;
    bool alreadyImported = false;    // the same image was imported before; nothing new was stored
    std::filesystem::path storedAt;
};

/** Whether path is inside (or is) the root of a registered library. When that cannot be determined
    (the path cannot be resolved, or the libraries cannot be read) the answer is true, so callers refuse. */
bool insideLibrary (db::Database& db, const std::filesystem::path& path);

/** Imports the PNG file: checked, made smaller when it is larger than icons are stored (png::iconFrom), and kept as a copy. The
    file's size is checked before it is read. One undo step. `limits`: what is accepted. */
Result<IconImport> importIcon (Organiser& organiser, const std::filesystem::path& file, const std::filesystem::path& iconFolder,
                               const png::Limits& limits = png::importLimits);
/** The same for PNG bytes already in memory (a backup's embedded icon); originalName is for display. */
Result<IconImport> importIconBytes (Organiser& organiser, std::string_view bytes, const std::string& originalName,
                                    const std::filesystem::path& iconFolder, const png::Limits& limits = png::importLimits);

/** Gives the node the person's PNG as its icon: imported and assigned as ONE undo step ("Change the icon of ..."), also when
    it replaces another icon. The file is only read; the node keeps its icon when the file is later moved or deleted.
    Taking an icon away, or going back to the default, is Organiser::setIcon (node, nothing): a node without an icon of its own
    shows the default for its kind. */
Result<IconImport> assignIcon (Organiser& organiser, NodeId node, const std::filesystem::path& file, const std::filesystem::path& iconFolder,
                               const png::Limits& limits = png::importLimits);

/** Imported icons that nothing needs: no node, no library folder, no step of the undo history and no reference kept from a
    backup. Only a list: nothing here deletes an icon. An error, not a shorter list, when the history cannot be read. (A backup
    file carries its icons itself.) */
struct UnusedIcon { std::int64_t id = 0; std::string sha256, originalName; };
Result<std::vector<UnusedIcon>> unusedIcons (const Organiser& organiser);

/** Stores checked PNG bytes in the icon folder (atomically; an existing correct copy is kept) without a
    database change. Used by importIconBytes and by restore inside its own transaction. */
Result<std::filesystem::path> storeIconFile (db::Database& db, std::string_view bytes, const std::string& sha256, const std::filesystem::path& iconFolder);

} // namespace sv::virt
