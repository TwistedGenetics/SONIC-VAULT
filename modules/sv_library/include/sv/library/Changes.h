#pragma once
// Which filesystem notifications can change what a scan would find (SV-R25). The rules mirror the
// scanner's own: hidden files and folders are never read; only files with a supported audio
// extension are catalogued; a catalogued file counts as changed only when its size or modification
// time differs. Attribute-only changes (extended attributes, Finder info) change neither.
#include "sv/platform/Platform.h"
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace sv::db { class Database; }

namespace sv::library {

enum class EventRelevance
{
    ignored,          // hidden path, not audio, outside every library, or attributes only
    audioFile,        // an audio file was created, removed, renamed or modified: check it
    folder,           // a folder was created, removed or renamed: files may have come or gone
    rescanRequired    // the system dropped events or a watched root moved
};

/** Classifies one notification against the library roots. No disk or database access. */
EventRelevance classifyEvent (const std::vector<std::filesystem::path>& roots, const platform::FileEvent& e);

struct ChangeSummary
{
    std::int64_t added = 0, modified = 0, removed = 0, folders = 0, rescanRequired = 0, unchanged = 0, unchecked = 0;
    bool any() const { return added + modified + removed + folders + rescanRequired + unchecked > 0; }
    /** "2 audio files added, 1 modified" style text, without file names. */
    std::string text() const;
};

/** Checks relevant notifications against the catalogue. An audio file counts as added when the
    catalogue has no row for it, modified when its size or modification time differs, removed when
    it is catalogued (not missing) but gone. Folder and rescan-required notifications count without
    checking. At most `limit` distinct audio paths are checked; any more count as unchecked (and so
    as changes). Reads the database and stats files; never writes. */
ChangeSummary verifyChanges (db::Database& db, const std::vector<platform::FileEvent>& relevant, std::size_t limit = 500);

/** The modification time the scanner records for a file (0 if it cannot be read). */
std::int64_t fileModificationTicks (const std::filesystem::path& p);

} // namespace sv::library
