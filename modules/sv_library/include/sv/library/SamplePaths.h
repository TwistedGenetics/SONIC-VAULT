#pragma once
// SV-R44 (D-30, ADR-0010): the one place where a catalogued file's path is made.
//
// A file is catalogued under its library-relative path as the folder walk reached it. When the walk
// reached it through a Finder alias, that path runs through the alias file ("Breaks alias/Apache.wav"),
// which the system cannot open. Every use of a file (audition, waveform, rendering, drag-and-drop,
// Reveal in Finder, Library Health, the storage attribution of the report) asks this resolver
// for the path to open instead of joining "volume mount path / library root / relative path" itself.
//
// Resolution reads the database only (the library's folder and state, and the aliases and links
// recorded by its scans in `library_links`, migration 0008): no file-system or operating-system call,
// so it is safe on the interface thread (SV-R26). Finding the targets again (a target moved or renamed,
// a drive connected again or remounted elsewhere) is done in the background by refreshLibraryLinks and
// by every scan, which write what they found; resolution reads it.
//
// Loops cannot happen: each recorded alias holds the absolute path of its target, and a path is
// rewritten at most once, by the innermost alias on it (nested aliases each record their own target).
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace sv::db { class Database; }

namespace sv::library {

struct DiscoveryReport;

/** Whether a catalogued file can be opened now, as the database records it. */
enum class FileAccess
{
    available,           // its library is online, and every alias or link on its way leads somewhere
    libraryOffline,      // its library's drive is not connected
    targetUnavailable,   // found through a Finder alias or folder link whose target's drive is not connected
    targetBroken,        // found through an alias or link whose target was not found, or that is no longer there
    unknownSample        // no such sample
};
/** "available", "library_offline", "target_unavailable", "target_broken", "unknown_sample". */
const char* fileAccessCode (FileAccess a);

struct SamplePath
{
    std::int64_t sampleId = 0, libraryId = 0;
    std::string rel;                          // library-relative, as catalogued ("Breaks alias/Apache.wav")
    std::filesystem::path libraryRoot;        // the library's folder (its volume's mount path and root)
    /** The path to open: the library's folder and `rel`, except that the part reached through a
        Finder alias is replaced by the alias's target. Folder links stay in the path (the system
        follows them). The last known place when the file is not available. */
    std::filesystem::path path;
    FileAccess access = FileAccess::unknownSample;
    std::string reason;                       // when not available: why, in plain words (may name a drive, never a path)
    /** The Finder alias or folder link the file was found through: when not available, the outermost
        one that is not available; otherwise the innermost alias (else link) on its path. 0 = none. */
    std::int64_t linkId = 0;
    std::string linkRel, linkKind;            // its library-relative path; "finder_alias" | "folder_link"
    std::filesystem::path linkItemPath;       // the alias file or link itself, as it is in the library's folder
    /** The volume recorded as holding the file: an alias's or link's target volume for a file found
        through one (the innermost), else the library's volume. 0 = not recorded. */
    std::int64_t volumeId = 0;
    bool available() const { return access == FileAccess::available; }
    /** Where Reveal in Finder points: the file when it is available; otherwise the alias or link it
        was found through, else its place in the library's folder. */
    std::filesystem::path revealPath() const;
};

/** Resolves catalogued files to the paths to open, from the database only. Each library's folder,
    state and links are read once and kept for the object's lifetime: use a new object (or
    invalidate()) after a scan or a link refresh. Not thread-safe; one per connection and thread. */
class SamplePaths
{
public:
    explicit SamplePaths (db::Database& db);
    SamplePath sample (std::int64_t sampleId);
    std::map<std::int64_t, SamplePath> samples (const std::vector<std::int64_t>& sampleIds);
    /** A library-relative path (a file or a folder) in one library. */
    SamplePath file (std::int64_t libraryId, const std::string& rel);
    void invalidate() { libs.clear(); }

    struct Link
    {
        std::int64_t id = 0, volumeId = 0;
        std::string rel, kind, targetKind, state, reason;
        std::filesystem::path target;
    };
private:
    struct Lib
    {
        bool found = false, online = false;
        std::filesystem::path root;
        std::int64_t volumeId = 0;
        std::string volumeName;
        std::vector<Link> links;              // shortest item path first
    };
    const Lib& library (std::int64_t id);
    db::Database& db;
    std::map<std::int64_t, Lib> libs;
};

/** One file, without keeping anything (for single uses). */
SamplePath resolveSamplePath (db::Database& db, std::int64_t sampleId);

/** After a scan's folder walk (the scanner calls it): records with the library each Finder alias and
    folder link the walk followed (bookmark, target, target volume), marks those it found but could not
    follow as unavailable (their target's drive is not connected) or broken, and removes the records
    of aliases and links that are gone or now left out, where the walk read everything (their files
    then follow the normal rules for missing files; their metadata is kept). Every question to the
    system is asked first; one short transaction writes (SV-R26). Returns the records changed. */
int updateLibraryLinks (db::Database& db, std::int64_t libraryId, const std::filesystem::path& libraryRoot,
                        const DiscoveryReport& report);

/** Looks for every recorded alias and link target again, for libraries whose folder is reachable:
    a target moved or renamed on its volume is followed (the alias's bookmark), a drive connected again
    makes its files available, a drive remounted elsewhere is found there; a target that is no longer
    found becomes unavailable (its drive is not connected) or broken. A target that now leads into its
    own library or to the same place as another recorded alias of that library is not used (broken),
    so nothing is reached twice. Uses the volume states refreshVolumeStates recorded: call that first.
    Asks the file system and the system with no transaction open, then writes in one short
    transaction. Never on the interface thread. Returns the records whose state or target changed.
    `libraryId` limits it to one library (0 = every library). */
int refreshLibraryLinks (db::Database& db, std::int64_t libraryId = 0);

/** Review 02 (SV-R44): a file found through a Finder alias or folder link whose target was moved,
    renamed or moved into a subfolder while its drive stayed mounted (so no volume change announces
    it). Checks the file at its recorded path (one file-system query, no transaction); when it is not
    there, looks for that library's aliases and links again (refreshLibraryLinks for the library) and
    resolves the file again. Also says whether the file now at the path differs in size or
    modification time from the catalogue (a target replaced by another file with the same name; the
    next scan analyses it again, keeping your data). Asks the file system: never on the interface
    thread. Files not found through an alias or link are only checked, never re-resolved. */
struct Revalidation
{
    SamplePath path;                    // the resolution afterwards
    bool checked = false;               // the file system was asked (not for unknown or offline-library files)
    bool reresolved = false;            // the library's aliases and links were looked for again
    int linksChanged = 0;               // records whose state or target that changed
    bool present = false;               // a file is at path.path now
    bool changedSinceScan = false;      // present, but its size or modification time differ from the catalogue
};
Revalidation revalidateSamplePath (db::Database& db, std::int64_t sampleId);

/** Test hook: called before each file-system or system query that updateLibraryLinks and
    refreshLibraryLinks make, so a test can check that none is made inside a transaction. */
void setLinkQueryHookForTests (std::function<void()> hook);

} // namespace sv::library
