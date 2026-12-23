#pragma once
// Per-stage analysis versions (SV-R22, SV-R16). Each derived result records the version of the
// algorithm that produced it. A result from an older version is shown as outdated (queued while a
// scan that will redo it is running), never as current. Name, folder and content-type stages are
// redone without decoding audio; the measurement stages share one decode pass.
#include "sv/library/NameParser.h"
#include <atomic>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace sv::db { class Database; }

namespace sv::library {

struct StageInfo { const char* id; const char* label; bool needsDecode; };
/** Every stage in display order: decode, filename, folder, content_type, pitch, clipping, dc,
    loudness, peaks, ai (reserved for Phase 4; not produced by this build). */
const std::vector<StageInfo>& analysisStages();
/** The version this build produces for a stage; empty for stages it does not produce (ai). */
std::string currentStageVersion (std::string_view stage);
/** The measurement stages one decode pass produces (peaks only when a peak cache is written). */
std::vector<std::string> decodeStages (bool withPeaks);

enum class StageState { notAnalysed, outdated, queued, complete, failed, unavailable, notApplicable };
const char* stageStateLabel (StageState);

struct StageStatus
{
    std::string stage, label, version, current, detail;
    StageState state = StageState::notAnalysed;
};
/** Every stage of one file. `scanningLibrary`: -1 when no scan runs, 0 when all libraries are being
    scanned, otherwise the library being scanned; files a running scan will redo show as queued. */
std::vector<StageStatus> stageStatuses (db::Database& db, std::int64_t sampleId, std::int64_t scanningLibrary);

struct StageCounts
{
    std::string stage, label, current;
    std::int64_t complete = 0, outdated = 0, notAnalysed = 0, failed = 0, unavailable = 0;
};
std::vector<StageCounts> stageCounts (db::Database& db);

/** Records a stage result for one file at this build's version. */
void recordStage (db::Database& db, std::int64_t sampleId, std::string_view stage, std::string_view state, std::string_view detail = {});

/** Files whose filename, folder or content-type classification is missing or older than this build's. */
std::int64_t outdatedMetadataCount (db::Database& db, std::int64_t libraryId = 0);
/** Files whose decode-pass measurements are missing or older than this build's (failures included). */
std::int64_t outdatedMeasurementCount (db::Database& db, bool withPeaks, std::int64_t libraryId = 0);

/** A file whose names could not be read again, and the reason. */
struct FailedMetadata { std::int64_t sampleId = 0; std::string path, reason; };
struct MetadataFilter
{
    std::int64_t libraryId = 0;   // 0 = all libraries
    std::int64_t sampleId = 0;    // 0 = all files
    std::vector<std::int64_t> sampleIds;   // when not empty: these files, in this order (sampleId is not used)
    bool force = false;           // redo even files that are current
    bool skipDisabled = true;     // disabled libraries are not processed
    /** SV-ENG-010: when set (the scan), a file that cannot be updated for a reason of its own (db::belongsToOneRow) is rolled
        back whole and added here, and the others go on. It stays outdated: it is tried again at the next start, once in each
        run. Trouble of the whole database is thrown, as is everything when this is not set (an edit must know that it was
        not made). */
    std::vector<FailedMetadata>* failed = nullptr;
};
/** Metadata-only update (SV-R13, SV-R22): re-parses file and folder names, re-classifies the content
    type and re-resolves labels and attributes from the stored evidence, for files whose metadata
    stages are outdated. No audio is decoded. Writes 16 files per transaction, each file's stage
    versions with its labels, so an interrupted update resumes where it stopped. User-confirmed,
    user-override, locked and rejected values are never changed. Returns the files updated. */
std::int64_t updateMetadata (db::Database& db, const MetadataFilter& filter, bool c4IsMiddleC,
                             const std::atomic<bool>* cancel = nullptr, std::atomic<std::int64_t>* done = nullptr,
                             std::atomic<std::int64_t>* total = nullptr);

} // namespace sv::library
