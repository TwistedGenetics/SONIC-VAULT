#pragma once
// Library registration, scanning, resolution of evidence into displayed values, user edits and the
// health report (§4, §5, §7, §23). The scanner only ever reads library files (I-1).
#include "sv/library/NameParser.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace sv::db { class Database; }
namespace sv::audio { struct AudioInfo; }
namespace sv::analysis { struct Features; }

namespace sv::library {

struct LibraryRow
{
    std::int64_t id = 0;
    std::string uuid, name, state;
    std::filesystem::path root;        // current absolute root (mount path + relative root)
    bool online = false;
    std::optional<std::string> colour;
    std::string purpose = "samples";   // samples | reference | mixed (SV-R13)
    bool enabled = true;                // disabled libraries are kept but not scanned or searched (SV-R19)
};

/** Registers a folder as a library (volume identified by UUID where the OS provides one). Throws
    if the folder is missing, already registered, or inside / around an existing library. */
std::int64_t registerLibrary (db::Database& db, const std::filesystem::path& root, const std::string& name = {});
/** The registered libraries. With checkDisk (the default), `online` is checked on disk for each library
    (rootOnline: a sleeping or slow drive can take seconds). Without it nothing on disk is touched and
    `online` is the recorded state (refreshVolumeStates: not 'offline'). The interface lists them without
    the disk and takes the disk check from a worker (SV-R26, Stream A, 14 December 2026). */
std::vector<LibraryRow> listLibraries (db::Database& db, bool checkDisk = true);
/** Whether a library's root folder is reachable now (fs::is_directory). It may block on a slow drive. */
bool rootOnline (const std::filesystem::path& root);
/** Tests only: every rootOnline call first waits this long (a slow or sleeping drive). 0: none. */
void setRootCheckDelayForTests (int milliseconds);

// ---- library management (SV-R19). None of these touches a file on disk. -----------------------------
void renameLibrary (db::Database& db, std::int64_t libraryId, const std::string& name);
/** Disabled libraries keep all their data but are not scanned and are left out of searches. */
void setLibraryEnabled (db::Database& db, std::int64_t libraryId, bool enabled);
/** samples | reference | mixed. Marks the library's content types outdated and, with reclassifyNow,
    reclassifies them at once without decoding (SV-R13, SV-R22); otherwise the next scan's metadata
    pass does it, with progress. */
void setLibraryPurpose (db::Database& db, std::int64_t libraryId, const std::string& purpose, bool c4IsMiddleC = false, bool reclassifyNow = true);
/** Recomputes content types from stored names, durations and purposes (0 = every library), and
    re-resolves labels where a file changed between music and sample; returns the files re-resolved. */
int reclassifyContent (db::Database& db, std::int64_t libraryId = 0, bool c4IsMiddleC = false);
/** SV-R25 (round 6): scans still marked running, paused or queued when the app starts were
    interrupted (the app quit or stopped during them); they are recorded as such. Returns how many. */
int markInterruptedScans (db::Database& db);
/** The user's own content type for one file (nullopt clears it); analysis never replaces it. Labels
    are re-resolved at once if the file moves between music and sample. */
void setUserContentType (db::Database& db, std::int64_t sampleId, std::optional<std::string> type, bool c4IsMiddleC = false);
/** What removing a library would affect, for the confirmation dialogue. */
struct LibraryImpact { std::int64_t samples = 0, userEdited = 0, collectionItems = 0, virtualSamples = 0, exportRecords = 0; };
LibraryImpact libraryImpact (db::Database& db, std::int64_t libraryId);
/** Removes the library from the index. Refuses while collections, virtual samples or export records
    refer to it (disable it instead). Never deletes audio. */
void removeLibrary (db::Database& db, std::int64_t libraryId, const std::filesystem::path& backupFirst = {});
/** Points a library at a moved folder. With apply = false only checks how many of its files are at
    the new place; with apply = true also refuses unless at least half of the sampled files are there. */
struct RelocationCheck { int checked = 0, found = 0; bool applied = false; };
RelocationCheck relocateLibrary (db::Database& db, std::int64_t libraryId, const std::filesystem::path& newRoot, bool apply);
/** Re-resolves volume mount points (volumes can come back under a different /Volumes path) and
    marks libraries online or offline. Returns the number of state changes. */
int refreshVolumeStates (db::Database& db);
/** Test hook (SV-R26): called before each operating-system volume query refreshVolumeStates makes,
    so a test can check that none is made while its transaction is open. */
void setVolumeQueryHookForTests (std::function<void()> hook);

/** SV-R38 (closeout): where catalogued files are, for the audition evidence. Storage is recorded per
    volume and a library's files are normally on its folder's volume, but a file found through a
    folder link or a Finder alias (SV-R42) can be on another drive: each file's own volume is used.
    Asks the file system (one call per file, one device query per other volume found), so it is
    never called on the interface thread. */
struct SampleFileLocation
{
    std::int64_t libraryId = 0, volumeId = 0;
    std::string libraryStorage = "unknown";   // the storage kind recorded for the library's volume
    bool reachable = false;                   // the file exists at the path the app opens it by
    bool sameVolumeAsLibrary = false;         // the file and its library's folder are on one volume
    std::string storageKind = "unknown";      // of the volume that holds the file; unknown if not reachable
    std::string storageEvidence;
};
std::map<std::int64_t, SampleFileLocation> locateSampleFiles (db::Database& db, const std::vector<std::int64_t>& sampleIds);

// ---- resolution -------------------------------------------------------------------------------
struct ResolveInput
{
    std::int64_t sampleId = 0;
    const ParsedName* parsed = nullptr;
    const audio::AudioInfo* info = nullptr;          // embedded metadata
    const analysis::Features* features = nullptr;    // DSP evidence
    bool c4IsMiddleC = false;                         // D-12 preference, for octave digits in names
    std::string contentType;                          // SV-R13: tracks and mixes take no labels from their titles
    bool referenceLibrary = false;                    // a reference-music library: treated as music unless the user set a sample type
    /** Metadata-only re-resolution (SV-R22): name evidence and measured-pitch evidence are replaced;
        embedded-metadata evidence, which needs the file, is kept as it is. */
    bool metadataOnly = false;
    std::string featuresProducer;                     // version that measured `features` (default: this build's)
};
/** Writes assertions (superseding older ones from the same producers) and recomputes the resolved
    attributes and labels. Never touches user_confirmed / user_override / locked / rejected values. */
void resolveSample (db::Database& db, const ResolveInput& in);
/** Rebuilds the full-text row for one sample (after scans and after user edits). */
void refreshSearchText (db::Database& db, std::int64_t sampleId);

// ---- user edits (I-6, I-7) ----------------------------------------------------------------------
void setRating (db::Database& db, std::int64_t sampleId, int stars);
void setFavourite (db::Database& db, std::int64_t sampleId, bool favourite);
void setNotes (db::Database& db, std::int64_t sampleId, const std::string& notes);
/** User value for bpm / root_note / key / one_shot etc. nullopt = "not applicable" (user cleared it). */
void setUserAttribute (db::Database& db, std::int64_t sampleId, const std::string& key,
                       std::optional<double> number, std::optional<std::string> text, bool lock);
void setUserPrimaryCategory (db::Database& db, std::int64_t sampleId, std::int64_t taxonId);
void rejectLabel (db::Database& db, std::int64_t sampleId, std::int64_t taxonId);
void addTag (db::Database& db, std::int64_t sampleId, const std::string& tag);
void removeTag (db::Database& db, std::int64_t sampleId, const std::string& tag);

// ---- audio-hash successions (D-46; schema/proposed/A-audio-hash-successions.sql) -------------------------
/** One file decoded again with unchanged bytes and a different audio hash, as the scanner recorded it. Read by Stream
    E's "Keep my earlier decisions" (sv::similarity::keep::Succession). Hashes are the 16 stored bytes. */
struct AudioHashSuccession
{
    std::int64_t id = 0, sampleId = 0;
    std::array<std::uint8_t, 16> contentHash {}, oldAudioHash {}, newAudioHash {};
    std::string oldHashMethod, newHashMethod, oldDecoder, newDecoder, oldDecodeVersion, newDecodeVersion;
    std::string evidence;      // frames_identical | frames_differ | not_checked
    std::string recordedAt;
};
/** Whether this database records successions (the proposal applied, or its migration). */
bool recordsAudioHashSuccessions (db::Database& db);
/** The recorded successions with id > afterId, oldest first; none when the database does not record them. */
std::vector<AudioHashSuccession> audioHashSuccessions (db::Database& db, std::int64_t afterId = 0);

// ---- scanning ----------------------------------------------------------------------------------
struct ScanOptions
{
    std::size_t threads = 0;                   // 0 = cores - 1
    bool full = false;                         // re-analyse everything, not only new/changed files
    std::uint64_t maxInMemoryBytes = 256ull << 20;
    double maxDurationSeconds = 24 * 3600;     // absolute limit (SV-R02); decoding also stops when a stream
                                               // yields more audio than its file size allows (SV-R14)
    int maxChannels = 32;
    bool c4IsMiddleC = false;
    std::filesystem::path peaksDatabase;       // cache file; empty = no peak cache
    std::string reason;                        // why this scan was started (SV-R25), for logs and reports
    /** Stream D (D-51): after the decode pass, the suggestion pass measures tempo, key, root note and the octave
        check for files whose suggestions are missing or outdated (ml_Suggestions.h). Suggestions never change a
        resolved value. Off by default; the app turns it on. */
    bool suggestions = false;
    /** Which files the suggestion pass covers (owner question D-11; Stream A, 15 December 2026).
        - all: every file whose suggestions are missing or outdated (option a; svault and the tests).
        - newOrChanged: only the files this scan analysed because they were new, changed, revived or retried, not
          those analysed again only because a Phase 1 method changed. The existing library is then measured only
          when the person asks (Library > Measure Suggestions) or with a full rescan (option b, the app's
          provisional default; AppModel::Options::suggestionsOnRequest). */
    enum class SuggestionScope { all, newOrChanged };
    SuggestionScope suggestionScope = SuggestionScope::all;
    /** Analyse Selected Samples (D-57 section 5): when not empty, this is not a scan. No folder is walked, no name is
        classified and nothing is decoded for Phase 1's measurements: the suggestion pass alone runs, for these files.
        Scanner::measureReport says what was measured and what was left out, and why. */
    std::vector<std::int64_t> measureOnly;
    /** Tests only (D-46): the PCM-hash method this scan uses instead of sv-pcm-f32le/1, a stand-in for a future
        method (same layout, its own name in the header); the stored method stays computable, as every shipped one
        must. Empty in the app. */
    std::string pcmHashMethodForTests;
    /** Tests only (D-46): changes the decoded frames before they are hashed and measured (a stand-in for a decoder
        whose output changed). */
    std::function<void (float* interleaved, std::int64_t frames, int channels)> decodedFramesForTests;
    /** Tests only: called for each audio file found by the folder walk, outside any transaction
        (simulates a slow drive; SV-R26). */
    std::function<void()> onFileFoundForTests;
    /** Tests only (D-74): called where the size and time of an analysed file are asked of the file system, with whether the
        library's write transaction is open then. */
    std::function<void (bool insideTransaction)> onFileStatForTests;
    /** Tests only (SV-R42): a non-empty result is reported as that library-relative folder's read error. */
    std::function<std::string (const std::string& rel)> directoryErrorForTests;
};

struct ScanProgress
{
    std::atomic<std::int64_t> discovered { 0 }, queued { 0 }, analysed { 0 }, skipped { 0 }, failed { 0 }, missing { 0 };
    std::atomic<int> state { 0 };              // 0 idle, 1 discovering, 2 analysing, 3 paused, 4 finished, 5 cancelled, 6 failed,
                                               // 7 updating classifications (metadata pass, no decoding)
    std::atomic<std::int64_t> metadataTotal { 0 }, metadataDone { 0 };   // metadata pass (SV-R22)
    std::atomic<std::int64_t> metadataFailed { 0 };   // files this scan could not write; they keep what they had (SV-ENG-011, 012)
    std::atomic<std::int64_t> remeasured { 0 }; // files analysed again because a measurement version changed
    std::atomic<std::int64_t> bytes { 0 };     // size of the files analysed or failed so far
    std::atomic<std::int64_t> failedUnchanged { 0 };   // known failures skipped because unchanged (SV-R25)
    std::atomic<std::int64_t> workerLimitReductions { 0 };   // times the app lowered the worker limit (SV-R26)
    /** Stream D (D-51): the suggestion pass (ScanOptions::suggestions). While it runs, state stays 2 (analysing, or 3
        when paused) and `suggesting` is true. */
    std::atomic<bool> suggesting { false };
    std::atomic<std::int64_t> suggestionTotal { 0 }, suggestionDone { 0 };
    std::atomic<double> suggestionSeconds { 0 };
    // SV-R42: discovery, summed over the libraries scanned (details per library in scan_jobs.discovery_json).
    std::atomic<std::int64_t> directoriesVisited { 0 }, directoriesUnreadable { 0 }, filesSeen { 0 }, excludedFiles { 0 }, recognisedByContent { 0 };
    std::atomic<double> startedAt { 0 }, analysingSince { 0 }, finishedAt { 0 };   // monotonic seconds
    /** Seconds spent in each part, summed over all libraries (SV-R27). analysingSince is the start
        of the analysis stage of the library being scanned now (0 between libraries). */
    std::atomic<double> metadataSeconds { 0 }, discoverySeconds { 0 }, analysisSeconds { 0 };
    /** Analysis-stage seconds so far, including the library in progress. */
    double analysisElapsed() const;
    /** Estimated seconds remaining, from the analysis rate so far (-1 = unknown). */
    double etaSeconds() const;
};

/** What ScanOptions::measureOnly did. */
struct MeasureReport
{
    struct Skipped { std::string name, reason; };
    std::int64_t requested = 0, measured = 0, alreadyMeasured = 0;
    std::vector<Skipped> skipped;              // offline, missing, unreadable, changed since the last scan
    bool cancelled = false;
};

class Scanner
{
public:
    explicit Scanner (std::filesystem::path databaseFile, ScanOptions options = {});
    ~Scanner();
    /** Starts a background scan of one library (or all when libraryId = 0). */
    void start (std::int64_t libraryId = 0);
    void pause();
    void resume();
    void cancel();
    /** Blocks until the scan ends. */
    void wait();
    bool running() const;
    const ScanProgress& progress() const { return prog; }
    std::string lastError() const;
    /** SV-R42: problems that did not stop the scan (folders that could not be read), one line each. */
    std::vector<std::string> warnings() const;
    std::int64_t lastJobId() const { return jobId; }
    /** The result of a run with ScanOptions::measureOnly, once it has ended. */
    MeasureReport measureReport() const { std::lock_guard<std::mutex> l (m); return measured; }
    const ScanOptions& options() const { return opts; }
    /** Adaptive concurrency (SV-R26): how many files may be decoded at once, 1 to workerCount(). The
        app lowers it while the interface is missing frames and restores it afterwards. Safe to call
        from any thread at any time. */
    void setWorkerLimit (int n) { if (n < workerLimit.load()) ++prog.workerLimitReductions; workerLimit = std::max (1, n); }
    int workerLimitNow() const { return workerLimit.load(); }
    int workerCount() const { return workerMax.load(); }
private:
    void run (std::int64_t libraryId);
    void measureSelected (db::Database& db);
    std::atomic<int> workerLimit { 0 }, workerMax { 0 }, activeWorkers { 0 };
    std::filesystem::path dbFile;
    ScanOptions opts;
    ScanProgress prog;
    std::thread thread;
    std::atomic<bool> cancelFlag { false }, pauseFlag { false };
    mutable std::mutex m;
    std::string error;
    std::vector<std::string> warningList;
    MeasureReport measured;
    std::atomic<std::int64_t> jobId { 0 };
};

/** Reads the cached overview peaks of a sample, if present. */
std::optional<std::vector<std::uint8_t>> readPeaks (db::Database& peaksDb, const std::vector<std::uint8_t>& audioHash);
std::unique_ptr<db::Database> openPeaksDatabase (const std::filesystem::path& file);

// ---- health -------------------------------------------------------------------------------------
struct HealthReport
{
    std::int64_t samples = 0, analysed = 0, pending = 0, missing = 0, offline = 0, corrupt = 0, unsupported = 0;
    std::int64_t clipped = 0 /* suspected hard clipping or float over full scale (SV-R16) */, duplicateGroups = 0, duplicateFiles = 0, userEdited = 0;
    /** SV-R44: files of online libraries found through a Finder alias or folder link whose target is
        not available now (its drive is not connected, or it was not found); kept, not missing. */
    std::int64_t behindUnavailableLinks = 0;
    std::vector<std::pair<std::string, std::string>> librariesOffline;      // name, last path
    std::vector<std::pair<std::string, std::string>> recentErrors;          // path, error
    std::string text() const;
};
HealthReport healthReport (db::Database& db);

} // namespace sv::library
