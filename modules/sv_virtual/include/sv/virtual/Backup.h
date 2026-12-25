#pragma once
// Contract C7, organisation-backup/1.0 (docs/architecture/INTEGRATION-CONTRACTS.md). Provided by
// Stream B; consumed by the lead's snapshots (F-42) and Stream F.
//
// A backup is one JSON document: groups, folders, collections, smart folders (with their rules),
// saved searches, colours, icons (built-in keys; custom PNGs by SHA-256, optionally embedded), collapsed
// state and order, and items by sample content hash plus library UUID and library-relative path (and
// virtual samples by UUID), so it survives relinking. Its "integrity" member is the SHA-256 of the
// rest of the document in canonical JSON (keys sorted, no whitespace).
//
// Reading checks, in this order, before anything else happens: that the text is JSON; that it is an
// organisation backup; its version (a newer one is refused); its checksum (a damaged or edited one is
// refused); and its structure (identifiers, the tree, kind rules, nesting, rules of smart folders).
// planRestore then matches every item against the catalogue without changing anything. restore applies
// the plan as one transaction and one undo step. Nothing here reads, writes or moves audio, and
// unmatched items are never dropped: they are kept as pending items (with the proposed migration) or,
// without it, the restore is refused unless the caller accepts them after seeing the report.
#include "sv/virtual/Organiser.h"
#include "sv/contracts/OrganisationBackup.h"
#include "sv/virtual/Png.h"
#include "sv/core/Json.h"
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sv::virt {

// The document's constants are the lead's C7 header (sv_contracts: sv/contracts/OrganisationBackup.h).
using contracts::organisationBackupContractVersion;
using contracts::backupFormat;
using contracts::backupMajor;
using contracts::backupMinor;
using contracts::backupVersionText;
using contracts::backupIntegrityMember;
using contracts::backupIntegrityAlgorithm;
using contracts::maxBackupBytes;          // backups larger than this are refused before they are read
using contracts::canReadBackupVersion;

struct BackupOptions
{
    bool embedCustomIcons = true;            // include the PNG bytes of custom icons (base64)
    std::filesystem::path iconFolder;        // where custom icons are stored (<data folder>/icons)
    std::string createdBy = "Sonic Vault";   // application name and version, for the reader
};

/** The document (with its integrity member). */
Result<json::Value> makeBackup (Organiser& organiser, const BackupOptions& options);
/** Indented JSON text of a document. */
std::string backupText (const json::Value& document);
/** Writes a backup file atomically. Refuses a destination inside a sample library. */
Result<void> writeBackupFile (Organiser& organiser, const std::filesystem::path& file, const BackupOptions& options);

struct BackupSummary
{
    std::string version, createdAt, createdBy;
    int groups = 0, folders = 0, collections = 0, smartFolders = 0, songProjects = 0, packProjects = 0;
    int savedSearches = 0, items = 0, pendingItems = 0, customIcons = 0, embeddedIcons = 0;
    int deepest = 0;                          // nesting depth of the deepest node
};

struct VerifiedBackup
{
    json::Value document;
    BackupSummary summary;
};

/** Checks a backup's text: JSON, format, version, integrity, structure. */
Result<VerifiedBackup> readBackup (std::string_view text);
Result<VerifiedBackup> readBackupFile (const std::filesystem::path& file);

struct ItemMatch
{
    enum class How
    {
        content,              // the same file (content hash), at the same or another path
        path,                 // the same library and path; the backup had no content hash
        pathContentChanged,   // the same library and path, but its content changed since the backup
        otherLibraryPath,     // the same path in one other library (the library was registered again)
        virtualSample,        // a virtual sample with the same UUID
        unresolved,           // nothing matched; kept as pending (or reported)
        audio,                // portable collections: the same audio (PCM hash) in a file whose bytes differ
        nameAndSize,          // portable collections: the only file with this name and size
    };
    std::string nodeUuid;
    std::size_t index = 0;                    // position in the node's list in the backup
    How how = How::unresolved;
    std::optional<ItemRef> ref;               // set unless unresolved
    std::string description;                  // file name and library path, for the report
    std::string reason;                       // for unresolved and changed matches
    std::string sortKey;
    json::Value reference;                    // the item as in the backup
    /** A matched virtual sample that is in Recently deleted here: since when (virtual_samples.trashed_at). */
    std::optional<std::string> recentlyDeletedAt;
};

struct RestorePlan
{
    VerifiedBackup backup;
    std::vector<ItemMatch> items;             // every item and pending item in the backup, in document order
    int byContent = 0, byPath = 0, changed = 0, otherLibrary = 0, virtualSamples = 0, unresolved = 0;
    /** Matched virtual samples that folders here already reference: adding the backup as a new group
        makes them linked references (D-09); replacing does not. */
    int linkedVirtual = 0;
    /** Matched virtual samples that are in Recently deleted here. A backup's references to virtual samples match
        them whether or not they are there (the samples exist; nothing is "not found"). Those moved there after
        the backup was made (trashed_at later than the backup's createdAt) are put back by the restore, in its one
        undo step: the backup shows them. Those already there when the backup was made stay there, and their
        references stay hidden, as they were. `virtualPutBack` counts the first kind, by sample. Equal times (to the
        millisecond) count as already there. Exact within one library database; across machines it relies on their
        clocks (docs/architecture/INTEGRATION-CONTRACTS.md, C7). */
    int virtualInRecentlyDeleted = 0, virtualPutBack = 0;
    std::vector<std::string> warnings;        // icons that are missing, smart folder rules that refer to missing taxonomy
};

/** Matches every item against this database. Changes nothing. `progress` (optional) is called with the
    items matched so far and the total; returning false stops the check (errc::cancelled). */
Result<RestorePlan> planRestore (Organiser& organiser, const VerifiedBackup& backup,
                                 const std::function<bool (std::size_t done, std::size_t total)>& progress = {});

enum class RestoreMode
{
    replace,       // the backup becomes the organisation (the current one goes; undo brings it back)
    addAsGroup,    // the backup is added inside a new top-level group, with new identities
};

/** The restore a dialogue offers first: adding beside the current organisation (owner decision D-37;
    Review 02). Replacing needs explicit confirmation and a safety backup (RestoreOptions). One setting. */
inline constexpr RestoreMode defaultRestoreMode = RestoreMode::addAsGroup;

/** Where a restore is (RestoreOptions::progress). `total` counts the backup's folders and references. */
struct RestoreProgress
{
    enum class Stage { safetyBackup, icons, rows, undoStep };
    Stage stage = Stage::rows;
    std::size_t done = 0, total = 0;
};

struct RestoreOptions
{
    RestoreMode mode = defaultRestoreMode;
    /** replace only: the person confirmed, in so many words, that the current organisation is replaced.
        Without it a replace is refused and nothing changes. */
    bool confirmReplace = false;
    std::string groupName;                    // addAsGroup; default "Restored <date>"
    /** Without the proposed migration unmatched items cannot be kept; the restore is refused unless
        this is set (after the person has seen the plan's list). With the migration they are kept as
        pending items and this is not needed. */
    bool acceptUnresolved = false;
    std::filesystem::path iconFolder;         // where embedded custom icons are stored
    png::Limits iconLimits;
    /** The current organisation is backed up to this file first (icons embedded from iconFolder); if that
        fails, nothing is restored. Required for replace (a replace always takes a safety backup first);
        optional for addAsGroup, which changes nothing that exists. */
    std::optional<std::filesystem::path> safetyBackup;
    /** Called on the thread that runs restore() at each stage and every few hundred rows (SV-R26: the
        interface shows it and can cancel). Returning false stops the restore before its undo step is
        recorded: the transaction is rolled back, nothing in the organisation changes, and restore()
        returns errc::cancelled. A safety backup already written stays where it was written. */
    std::function<bool (const RestoreProgress&)> progress;
};

struct RestoreReport
{
    int nodes = 0, items = 0, pending = 0, savedSearches = 0, iconsStored = 0;
    int virtualPutBack = 0;                   // virtual samples put back from Recently deleted (RestorePlan::virtualPutBack)
    std::vector<ItemMatch> unresolved;        // also stored as pending when the database supports it
    std::vector<std::string> warnings;
    std::optional<NodeId> group;              // addAsGroup: the new group
    /** Whether Undo undoes this restore. False when its change set was too large for the undo history
        (Organiser.h, undoStepByteLimit): show "Undo undoes the restore" only when this is true. */
    bool undoable = false;
    /** Where the safety backup was written, when one was. */
    std::optional<std::filesystem::path> safetyBackup;
};

Result<RestoreReport> restore (Organiser& organiser, const RestorePlan& plan, const RestoreOptions& options);

/** Tries pending items again (after a drive returns or a library is added) and turns the ones that now
    match into items. One undo step when anything matched. Returns how many were matched. */
Result<int> resolvePending (Organiser& organiser);

} // namespace sv::virt
