#pragma once
// D-59, section 3: one or several folders added as libraries at once (dropped from Finder, or chosen together).
// Everything below the window: which of them can be added, and why the others cannot, one result per folder in
// the order given. Registration itself is registerLibrary, unchanged. The folders are only read; nothing in them
// or in an existing library (its registration, ratings, favourites, analysis) is changed.
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace sv::db { class Database; }

namespace sv::library {

// LIMITATION (known, tested as it is; lead, 23 December): a link or Finder alias INSIDE a new folder that leads into a
// registered library is not looked for, because only the scan's walk finds it. The scan follows it, so those files get
// a second entry under the link's path. Both entries hold the same content hash and are shown as exact duplicates; the
// first entry and everything set on it stay. The walk is not changed: libraries of today may hold samples found through
// such links, and those would become missing.
enum class FolderOutcome
{
    added,             // a library of its own now (checkFolders: it can be added)
    alreadyThere,      // it is a registered library, or it was given twice
    insideLibrary,     // its files are found through `library` already (a registered one, or one added with it)
    containsLibrary,   // it holds `library`: adding it would index those files twice
    refused            // not a folder, not there, cannot be read, ...: see `reason`
};
/** "added", "already_there", "inside_library", "contains_library", "refused". */
const char* folderOutcomeCode (FolderOutcome);

struct FolderResult
{
    std::filesystem::path given;         // as it was given
    std::filesystem::path folder;        // the folder itself: links and Finder aliases followed; empty when it was not found
    FolderOutcome outcome = FolderOutcome::refused;
    std::int64_t libraryId = 0;          // the new library, or the one it meets; 0 when there is none
    std::string library;                 // that library's name
    std::string reason;                  // for people; empty only when added
};

/** What addFolders would do, without doing it. Reads the database and asks the disk, which can take seconds for a
    sleeping drive: call it on a worker, with a connection of its own. */
std::vector<FolderResult> checkFolders (db::Database& db, const std::vector<std::filesystem::path>& folders);

/** Checks the folders and registers those that can be added, each on its own: one that fails does not stop the
    others. Of folders inside each other only the outer one is added; its scan finds the inner one's files. The
    caller starts one scan for all of them (Scanner::start (0)). Throws for an unknown purpose, before anything. */
std::vector<FolderResult> addFolders (db::Database& db, const std::vector<std::filesystem::path>& folders,
                                      const std::string& purpose = "samples", bool c4IsMiddleC = false);

/** Where a folder lies, seen from another. By the paths, and by what the disk says they are: the same folder under
    another spelling (a link, another letter case on a disk that ignores case) is the same folder. */
enum class FolderPlace { apart, same, inside, contains };
FolderPlace folderPlace (const std::filesystem::path& folder, const std::filesystem::path& other);

} // namespace sv::library
