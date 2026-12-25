#pragma once
// Folder and ZIP exporters (architecture §7): pre-flight, atomic staging and rename, per-item failures,
// destination failures that leave nothing behind, replace only with a fresh confirmation, library guard,
// manifest. Item states and job states use the schema's values (export_items.state, export_jobs.state).
//
// Staging (architecture §7.2): every export writes into its own hidden folder beside the target,
// `.sv-export-<job id>/`, holding a marker file (`sv-export-staging.json`) and the payload (the pack folder
// or the .zip, and a manifest written beside the pack). Committing renames the payload into place; the
// staging folder is then removed. Start-up cleanup removes only folders with that name and a matching
// marker (cleanUpStaging).
#include "sv/contracts/Render.h"
#include "sv/export/ExportFs.h"
#include "sv/export/Planner.h"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace sv::exp {

enum class TargetKind { folder, zip };
enum class JobState { completed, completedWithErrors, failed, cancelled };
enum class ItemState { pending, done, skipped, failed, cancelled };
const char* jobStateName (JobState);    // export_jobs.state values
const char* itemStateName (ItemState);  // export_items.state values

/** Cooperative cancellation: C4's token, so one token cancels the export and the renders it starts. */
using CancelToken = contracts::CancelToken;

/** Manifest issue code of an ItemSource note: a loop of the original that the converted file does not have. */
inline constexpr const char* loopLeftOutIssueCode = "loop-left-out";

/** Where the bytes of a planned item come from. Copies: the source file, opened read-only. Renders: the
 *  rendered file (C6 lookup, else C4 render), at integration. */
class ItemSource
{
public:
    virtual ~ItemSource() = default;
    virtual Result<std::unique_ptr<InputFile>> open (const PlannedItem&) = 0;
    /** What a person should know about the file open() gave for this item, in plain words (SV-ENG-002). A source that
     *  wraps another passes them on. */
    virtual std::vector<std::string> notesFor (const PlannedItem&) const { return {}; }
};

/** Copies only; render items fail with errc::renderUnavailable until C4 is integrated. */
class CopyItemSource final : public ItemSource
{
public:
    explicit CopyItemSource (ExportFs& fs) : fs_ (fs) {}
    Result<std::unique_ptr<InputFile>> open (const PlannedItem&) override;
private:
    ExportFs& fs_;
};

struct LibraryGuard
{
    std::vector<std::filesystem::path> libraryRoots;   // registered libraries (sv_library)
};

inline constexpr const char* stagingPrefix = ".sv-export-";
inline constexpr const char* stagingMarkerName = "sv-export-staging.json";
inline constexpr const char* stagingMarkerFormat = "sv-export-staging/1";
/** Written in the staging folder when everything is staged and flushed, before anything is put at the
 *  destination (export-transaction/1): {format, job_id, target, beside_manifest, manifest_sha256, replacing}. */
inline constexpr const char* stagingSealName = "sealed";
inline constexpr const char* stagingSealFormat = "sv-export-sealed/1";
/** Written in the staging folder after the pack was put in place (the commit point). */
inline constexpr const char* stagingCommittedName = "committed";

/** Name of the manifest written beside a pack (ManifestPlacement::beside). */
std::string besideManifestName (const std::string& rootName);

/** A name of the plan that the destination's own file system does not write as it is: it refuses a character
 *  of the name, or silently changes it (Windows and the FAT family drop a trailing dot or space; NTFS reads
 *  "a:b" as a stream of "a"). Found by probing the destination before anything is written. */
struct UnacceptedName
{
    std::string path;                      // "<root>/<relative path>", the first one with this feature
    std::string feature;                   // the character ("?"), "a trailing dot" or "a trailing space"
    std::size_t names = 1;                 // how many names of the plan have it
    std::string reason;
};

/** Two plan paths that are one name on the destination's file system (E-114). */
struct NameClash
{
    std::optional<std::size_t> item;       // the plan item refused; empty for a folder
    std::string path;                      // "<root>/<relative path>" of the later one, in plan order
    std::string sameAs;                    // the earlier path it would be on this file system
    std::string reason;
};

/** Longest absolute path, in UTF-16 units, the platform's file functions accept; 0 checks nothing. On
 *  Windows without long-path support (no longPathAware manifest): MAX_PATH (260) less the terminating NUL
 *  for a file, and 12 less for a folder (CreateDirectory leaves room for an 8.3 name), per Microsoft's
 *  documentation. Elsewhere no limit is checked. */
struct AbsolutePathLimits
{
    std::size_t file = 0;
    std::size_t folder = 0;
};
AbsolutePathLimits windowsPathLimits();          // { 259, 247 }
AbsolutePathLimits defaultAbsolutePathLimits();  // windowsPathLimits() on Windows, { 0, 0 } elsewhere

/** A path this export would write, rename or remove that is over the platform's limit. */
struct LongPath
{
    std::optional<std::size_t> item;       // the plan item refused; empty for a folder, the manifest or the target
    std::string path;                      // absolute, as given, in its longest form (inside the staging folder)
    std::size_t units = 0;
    std::size_t limit = 0;
    std::string reason;
};

struct Preflight
{
    // Paths (architecture §7.1): `target` and `besideManifest` are the destination AS GIVEN (made absolute,
    // never resolved), so reports, the database and the GUI show the folder the user chose. Everything the
    // exporter writes goes through these paths. `resolvedTarget` (links, macOS /var -> /private/var,
    // Windows 8.3 short names resolved) is used only by the safety checks that compare paths.
    std::filesystem::path target;          // destination/<root> or destination/<root>.zip, as given
    std::filesystem::path besideManifest;  // destination/<root>.sonic-vault-manifest.json, as given, when written beside
    std::filesystem::path resolvedTarget;  // target with the destination resolved: for comparisons only
    Error status;                          // the first blocking problem; empty code when there is none
    bool targetExists = false;             // the target or the beside manifest exists
    std::string existingDigest;            // listing digest of what exists, for a replace confirmation
    std::uint64_t requiredBytes = 0;
    std::uint64_t availableBytes = 0;
    // Destination case (E-114). A folder export planned with case-sensitive rules is checked against the
    // destination before anything is written: a probe file (`.sv-case-probe-<uuid>`) is created in the
    // destination folder (never inside a library), looked up under another case, and removed. On a
    // case-insensitive file system the plan's paths are compared with case folding, and every later path
    // of a clashing pair is a `name_collision` (status, and one NameClash each; items inside a clashing
    // folder are refused with it). A probe that fails is `case_probe_failed`, never a pass. Plans made
    // with case-insensitive rules cannot clash by case, and ZIP entries do not live on the destination's
    // file system, so neither is probed.
    std::optional<bool> destinationCaseInsensitive;   // set when probed
    std::vector<NameClash> clashes;
    // Names the destination does not take (name_not_accepted). A plan made with rules more permissive than
    // the destination's file system (APFS rules on an exFAT card, or any Unicode-rules plan on Windows) can hold
    // names with " * : < > ? \ | or a trailing dot or space. Each such feature the plan uses is probed in the
    // destination folder with a file `.sv-name-probe-<uuid>...`, removed again; never inside a library.
    std::vector<UnacceptedName> unacceptedNames;
    // Absolute path lengths (lead decision E-114, item 3). Every path the export writes, renames or removes
    // is counted as given, in its longest form: inside the staging folder `.sv-export-<uuid>/`, and for a
    // replace also under its `replaced/` folder (the existing target's own files, as listed), and the extra
    // files (programs) the request plans. Any path over the limit blocks the export (path_too_long; one
    // LongPath each; items inside a long folder are refused with it).
    std::vector<LongPath> longPaths;
};

/** The user's confirmation to replace an existing target, made from a pre-flight's report. */
struct ReplaceConfirmation
{
    std::filesystem::path target;
    std::string digest;
};

Preflight preflight (const ExportPlan&, const std::filesystem::path& destinationParent, TargetKind, const LibraryGuard&, ExportFs&,
                     const AbsolutePathLimits& = defaultAbsolutePathLimits(), const std::vector<std::string>& plannedExtraFiles = {});
ReplaceConfirmation confirmReplace (const Preflight&);

/** A program or other text file written with the export (e.g. an SFZ beside its samples). */
struct ExtraFile
{
    std::string relativePath;               // inside the export root
    std::string content;
    std::string kind;                       // "sfz", "dspreset"
    std::size_t zones = 0;
    std::vector<std::string> notes;
};

struct ItemOutcome;
/** Called after the items are written, with their outcomes, so programs reference only written files. */
using ExtraFilesBuilder = std::function<std::vector<ExtraFile> (const ExportPlan&, const std::vector<ItemOutcome>&)>;

struct ExportRequest
{
    std::filesystem::path destinationParent;
    TargetKind kind = TargetKind::folder;
    LibraryGuard guard;
    std::optional<ReplaceConfirmation> replace;
    std::string jobId;                      // export_jobs.uuid
    std::string createdAt;                  // ISO-8601, written into the manifest (and the ZIP timestamps)
    std::string appVersion;
    const CancelToken* cancel = nullptr;
    bool requireSourceHash = true;          // a copy without a pinned content hash fails (missing data is an error)
    std::size_t chunkBytes = 1 << 20;
    ExtraFilesBuilder extraFiles;           // programs (SFZ, Decent Sampler), optional
    AbsolutePathLimits pathLimits = defaultAbsolutePathLimits();
    /** Relative paths `extraFiles` will write (programPaths() for programs), counted by the pre-flight. Any
     *  extra file is also checked before it is written; one over the limit fails the job (path_too_long),
     *  and nothing reaches the target. */
    std::vector<std::string> plannedExtraFiles;
    /** D-63: why this item's source cannot be used now (none: it can). Set, the pack is written whole or not at all: every source is asked
     *  about before the first file is created, and the first file that cannot be written ends the job, with this reason where it has one.
     *  Unset: an item that fails is reported and the others are written. */
    std::function<std::optional<Error> (const PlannedItem&)> sourceProblem;
};

struct ItemOutcome
{
    std::size_t index = 0;
    ItemState state = ItemState::pending;
    std::string code;                       // empty: no error (errc codes otherwise)
    std::string detail;
    std::string outputSha256;               // hex
    std::uint64_t outputBytes = 0;
    std::vector<std::string> notes;         // about the written file, in plain words (e.g. a loop left out)
};

struct ExtraFileOutcome
{
    std::string relativePath, kind, outputSha256;
    std::uint64_t outputBytes = 0;
    std::size_t zones = 0;
    std::vector<std::string> notes;
};

struct ExportReport
{
    JobState state = JobState::failed;
    Error destinationError;                 // why a failed job failed; empty code otherwise
    std::filesystem::path target;
    std::vector<ItemOutcome> items;
    std::vector<ExtraFileOutcome> extraFiles;
    std::string manifestJson;
    std::filesystem::path leftover;         // a staging or replaced folder that could not be removed, if any
    std::size_t count (ItemState) const;
};

ExportReport runExport (const ExportPlan&, const ExportRequest&, ExportFs&, ItemSource&);

/** The manifest (`export-manifest/1.1`) for a plan and its outcomes. */
std::string buildManifest (const ExportPlan&, const std::vector<ItemOutcome>&, const ExportRequest&,
                           const std::vector<ExtraFileOutcome>& extraFiles = {});

/** Start-up cleanup of staging folders left by interrupted exports. Looks only at the direct children of
 *  the given destination folders (those recorded in export_jobs), and removes a child only if it is a real
 *  folder named `.sv-export-<uuid>`, holds a regular-file marker of this format naming the same job id,
 *  and that job is not running. Everything else is left and listed with the reason. */
/** What start-up recovery found and did for one interrupted export (export-transaction/1). */
struct StagingRecovery
{
    enum class Outcome
    {
        removedIncomplete,   // never sealed: nothing had been put at the destination; the staging folder is gone
        rolledBack,          // sealed, the pack not in place: our manifest removed, the previous export put back
        committed,           // the pack was in place (past the commit point): only the staging folder was tidied
        left                 // something could not be undone or removed: the staging folder stays, with the reason
    };
    std::string jobId;
    std::filesystem::path staging;
    Outcome outcome = Outcome::left;
    std::size_t restored = 0;        // entries of a previous export put back
    std::string detail;              // why it was left
};
const char* stagingOutcomeName (StagingRecovery::Outcome);

struct StagingCleanupReport
{
    std::vector<std::filesystem::path> removed;
    std::vector<std::pair<std::filesystem::path, std::string>> left;
    std::vector<StagingRecovery> recovered;   // one per staging folder of this app that was not running
};
StagingCleanupReport cleanUpStaging (const std::vector<std::filesystem::path>& destinationFolders,
                                     const std::set<std::string>& runningJobIds, const LibraryGuard&, ExportFs&);

/** True if `inner` is `outer` or inside it, compared component by component under `rules`' collision keys. */
bool pathWithin (const std::filesystem::path& inner, const std::filesystem::path& outer, const NameRules& rules);

} // namespace sv::exp
