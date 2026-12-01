#pragma once
// Folder and ZIP exporters (architecture §7): pre-flight, atomic staging and rename, per-item failures,
// destination failures that leave nothing behind, replace only with a fresh confirmation, library guard,
// manifest. Item states and job states use the schema's values (export_items.state, export_jobs.state).
#include "sv/export/ExportFs.h"
#include "sv/export/Planner.h"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace sv::exp {

enum class TargetKind { folder, zip };
enum class JobState { completed, completedWithErrors, failed, cancelled };
enum class ItemState { pending, done, skipped, failed, cancelled };
const char* jobStateName (JobState);    // export_jobs.state values
const char* itemStateName (ItemState);  // export_items.state values

struct CancelToken
{
    std::atomic<bool> flag { false };
    void cancel() { flag.store (true); }
    bool cancelled() const { return flag.load(); }
};

/** Where the bytes of a planned item come from. Copies: the source file, opened read-only. Renders: the
 *  rendered file (C6 lookup, else C4 render), at integration. */
class ItemSource
{
public:
    virtual ~ItemSource() = default;
    virtual Result<std::unique_ptr<InputFile>> open (const PlannedItem&) = 0;
};

/** Copies only; render items fail with Errc::renderUnavailable until C4 is integrated. */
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

struct Preflight
{
    std::filesystem::path target;          // destination/<root> or destination/<root>.zip
    Status status;                         // the first blocking problem, or ok
    bool targetExists = false;
    std::string existingDigest;            // listing digest of the existing target, for a replace confirmation
    std::uint64_t requiredBytes = 0;
    std::uint64_t availableBytes = 0;
};

/** The user's confirmation to replace an existing target, made from a pre-flight's report. */
struct ReplaceConfirmation
{
    std::filesystem::path target;
    std::string digest;
};

Preflight preflight (const ExportPlan&, const std::filesystem::path& destinationParent, TargetKind, const LibraryGuard&, ExportFs&);
ReplaceConfirmation confirmReplace (const Preflight&);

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
};

struct ItemOutcome
{
    std::size_t index = 0;
    ItemState state = ItemState::pending;
    Errc code = Errc::ok;
    std::string detail;
    std::string outputSha256;               // hex
    std::uint64_t outputBytes = 0;
};

struct ExportReport
{
    JobState state = JobState::failed;
    Status destinationError;                // why a failed job failed
    std::filesystem::path target;
    std::vector<ItemOutcome> items;
    std::string manifestJson;
    std::filesystem::path leftover;         // a staging or replaced folder that could not be removed, if any
    std::size_t count (ItemState) const;
};

ExportReport runExport (const ExportPlan&, const ExportRequest&, ExportFs&, ItemSource&);

/** The manifest (`export-manifest/1.0`) for a plan and its outcomes. */
std::string buildManifest (const ExportPlan&, const std::vector<ItemOutcome>&, const ExportRequest&);

/** True if `inner` is `outer` or inside it, compared component by component under `rules`' collision keys. */
bool pathWithin (const std::filesystem::path& inner, const std::filesystem::path& outer, const NameRules& rules);

} // namespace sv::exp
