#pragma once
// Export in the integrated app (target sv_export_app; D-51): the one place that joins Stream F's export
// engine to the other streams' real providers for the application, without any GUI code.
//  - C3 collections: Stream B's database store (packs, collections, folders, smart folders), or a scope of
//    its own for a selection of samples or a library folder;
//  - the item catalogue: DatabaseCatalogue (sample_files, virtual_samples, attributes, measurements);
//  - C1: sv_audio_io's PcmReader; C4: Stream C's FileRenderer; recipes: Stream C's RecipeStore;
//  - C6: Stream F's RenderCache, one per application, which this service owns (renderStore() is the hook
//    for the app's audition and the editor's render and drag-out);
//  - the job rows (export_jobs, export_items) and the render cache's mirror (cache_entries, cache_pins).
//
// Threads. prepare() and run() open their own connections to the library database (prepare: read-only,
// run: read-write and non-interactive, so it yields to the interface, SV-R26) and are meant for a worker
// thread; nothing here touches the interface's connection. The render cache is thread-safe; one renderer
// is made per run. Cancellation is C4's token, shared by the export and the renders it starts.
//
// Rules held here: sources are only read (rule 1): every destination is checked against every registered
// library before anything is written, and the exporter refuses one inside a library; renders are pure
// functions of (source, recipe, settings) and the recipe exported is the one pinned when the export was
// planned (rule 2); hardware compatibility is never claimed: every device profile export and every MPC
// program carries an `hardware-compatibility-unverified` warning in the plan, the manifest and the report.
#include "sv/export/CacheMirror.h"
#include "sv/export/DatabaseCatalogue.h"
#include "sv/export/Exporter.h"
#include "sv/export/Kit.h"
#include "sv/export/PackBuilder.h"
#include "sv/export/PackQa.h"
#include "sv/export/Preview.h"
#include "sv/export/Programs.h"
#include "sv/export/RenderCache.h"
#include "sv/export/Verify.h"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace sv::recipe { struct Recipe; }

namespace sv::exp {

/** What is exported. */
struct ExportScope
{
    enum class Kind { items, node, libraryFolder, kit };
    Kind kind = Kind::items;
    std::vector<ItemRef> items;          // items: originals and virtual samples, in this order, as one folder
    NodeId node;                          // node: a pack project, collection, folder, group or smart folder (C3);
                                          // items: the one they were picked in, if any (only for suggestedPackName)
    std::int64_t libraryId = 0;          // libraryFolder: a folder of a registered library, with its sub-folders;
                                          // items: the one they were picked in, if any (only for suggestedPackName)
    std::string relPath;                 // libraryFolder: '/'-separated, relative to the library; empty: all of it
    std::string label;                   // the pack's default name ("Selection", the node's or the folder's name)
    KitSpec kit;                         // kit: pads, layers and the program format (F-20); the kit's name is the pack's
    std::vector<ExtraFile> alongside;    // kit: further files written with it, their content fixed now (a break's MIDI file; D-74)
    std::map<std::int64_t, UnsavedItem> unsaved;   // edited sounds that are not in the library, by the negative ids the kit uses for them (D-74)
    bool neverReplace = false;           // what is already at the target is refused, also with a replace confirmation (Break Out)
};

/** A device or format profile shipped with the app (schema/export-profiles, embedded). */
struct ProfileChoice
{
    std::string id, name, version, kind, status, compatibility;   // compatibility: compatibility.status ("untested")
    std::size_t facts = 0, factsToVerify = 0;
    std::string json;
    bool device() const { return kind == "device"; }
    /** "Untested on the device" and so on: never "compatible" unless the owner's test says so. */
    bool verified() const { return compatibility == "verified"; }
};
/** The profiles, "generic-folder" first, then the others by name. */
/** What a profile is labelled with until the owner's test says it works (D-51, D-52): empty only for a verified
 *  profile and for the generic folder (plain WAV files for a computer; no device, no player format).
 *  The screen label is the badge; the issue is the plan warning that reaches the manifest and the job report. */
std::string profileScreenLabel (const ProfileChoice&);
std::string profileUnverifiedIssueCode (const ProfileChoice&);
std::string profileUnverifiedNote (const ProfileChoice&);

/** Mono conversion needs the renderer's channel method (tg.channels/1), which is proposed and not validated.
 *  Until the reviewer accepts it, an export that asks for mono is refused, and nothing claims mono output. */
inline constexpr bool monoConversionValidated = false;
inline constexpr const char* monoNotAvailableReason =
    "mono conversion is not available: its channel method (tg.channels/1) is not validated yet";

const std::vector<ProfileChoice>& builtInProfiles();
const ProfileChoice* findProfile (const std::string& id);

struct ExportOptions
{
    std::string profileId = "generic-folder";
    ExportSettings settings;                 // the profile's, with the person's changes
    /** The pack's name as the person typed it in the export window (D-59): names the folder or ZIP (made safe for the
     *  target, checkPackName) and goes unchanged into the manifest. Set and unusable (empty, or nothing of it can be
     *  used): the export is refused, never given another name. Unset: settings.pack.name, else the scope's label. */
    std::optional<std::string> packName;
    TargetKind kind = TargetKind::folder;
    std::filesystem::path destination;       // the folder the pack goes into (chosen by the person)
    std::vector<ProgramFormat> programs;     // written beside the samples
    std::optional<ReplaceConfirmation> replace;
    QaOptions qa;                            // content limits: none set (owner question F-3)
    /** Owner question F-4 (provisional answer, easy to change): pack-QA errors block the export. */
    bool qaErrorsBlock = true;
    /** D-62: samples whose file cannot be read now (PreparedExport::unavailable) refuse the export. True, by the person's own choice:
     *  they are left out instead, and the plan, the manifest and the report say so. */
    bool leaveOutUnavailable = false;
    /** False: plan and pack QA only, no pre-flight (nothing at any destination is touched, not even the case
     *  probe); the kit builder plans this way while the kit is edited. Such a preparation cannot be run. */
    bool preflightChecks = true;
};

/** What a typed pack name becomes on the target: shown while it is typed, before anything is planned or written. The
 *  name an export with ExportOptions::packName gets is this one. Whether something of that name is already at the
 *  destination is the pre-flight's question (PreparedExport::preflight). */
struct PackNameCheck
{
    std::string typed;
    std::string outputName;                  // "Jungle Vol 01.zip", or the folder's name; empty when refused
    std::vector<std::string> notes;          // what was changed to make it safe
    std::string problem;                     // why it is refused; empty when it can be used
    bool ok() const { return problem.empty(); }
};
PackNameCheck checkPackName (const std::string& typed, const NameRules&, TargetKind);

/** Settings for a profile: its export block applied to `base` (the pack metadata is kept). */
Result<ExportSettings> settingsForProfile (const std::string& profileId, const ExportSettings& base);

/** Planned, checked, nothing written yet (the destination's case probe excepted, which it removes). */
struct PreparedExport
{
    ExportScope scope;
    ExportOptions options;
    ExportPlan plan;
    Preflight preflight;
    QaReport qa;
    std::vector<std::string> programPaths;                // planned program files, relative to the pack
    std::vector<std::filesystem::path> libraryRoots;      // every registered library (the guard)
    std::map<std::int64_t, std::shared_ptr<const recipe::Recipe>> recipes;   // virtual sample id -> the recipe pinned now
    std::optional<std::int64_t> sourceNodeId;             // export_jobs.source_node_id
    std::optional<KitPlan> kit;                           // a kit's plan (pads to plan items) and its issues
    std::string packProjectUuid;                          // the pack project's node uuid when the scope is one (previews are kept for it)
    std::size_t copies = 0, conversions = 0, renders = 0, skipped = 0;
    std::size_t writtenOnce = 0;                          // of the skipped: further places of a sample that is written once (identicalOnce)
    /** Samples whose file is not there now: the item's index, and why in plain words. Looked for on the disk, not only in the
     *  library's last scan. They refuse the export (as pack QA errors), or are left out (ExportOptions::leaveOutUnavailable). */
    std::map<std::size_t, std::string> unavailable;
    std::string profileName;                              // as shown
    /** Why the export cannot start, one line each (plan errors, pre-flight refusals, QA errors when they
     *  block); empty when it can. */
    std::vector<std::string> blockers;
    bool canExport() const { return blockers.empty(); }
};

/** Progress of a running export, written by the worker, read by the interface's timer. */
struct ExportProgress
{
    enum Stage { idle, preparing, writing, verifying, recording, finished };
    std::atomic<int> stage { idle };
    std::atomic<std::size_t> done { 0 }, total { 0 };
    std::atomic<int> renders { 0 };
};

struct ExportOutcome
{
    std::string jobUuid;
    ExportReport report;
    VerifyReport verify;
    int renders = 0;
    std::optional<CacheMirrorReport> mirror;
    std::string mirrorError, recordError;    // empty when the database was updated
    double seconds = 0;
};

/** Audio decoded by C1 for a preview: at most previewMaxSeconds of it (the audition's part). */
inline constexpr double previewMaxSeconds = 120;
struct PreviewAudio
{
    double sampleRate = 0;
    std::vector<std::vector<float>> channels;
    std::int64_t frames = 0;        // decoded
    std::int64_t totalFrames = 0;   // in the file
    double rms = 0;                 // over every decoded sample of every channel (0: silence)
};

/** One item heard as the export will write it (screen 04; F-22), with its source for the A/B comparison. */
struct PreviewResult
{
    std::size_t item = 0;
    Preview preview;                // the file (the source itself for a copy; the render store's file otherwise) and its format
    bool madeNow = false;           // rendered by this call (false: a copy, or the render store had it)
    PreviewAudio source, exported;
    /** Level matching (owner question F-8, provisional: on by default): the gain in dB that makes "as exported"
     *  as loud as the source by RMS, limited to +-24 dB; 0 for a copy, or when either is silent. */
    double levelMatchDb = 0;
};

struct PreviewStats
{
    std::size_t entries = 0;        // render-store entries pinned for the owner
    std::uint64_t bytes = 0;
};

struct ExportServiceConfig
{
    std::filesystem::path database;           // the library database
    std::filesystem::path cacheRoot;          // C6 cache area (disposable)
    std::filesystem::path keptRoot;           // C6 kept area (D-10's Rendered folder)
    std::filesystem::path indexDir;           // C6 index (app data)
    std::string appVersion;
    std::uint64_t cacheBudgetBytes = 2ull << 30;
    /** The file system exports are written through. Unset: the real one. Tests set it to inject faults at a
     *  chosen stage of the export transaction. */
    std::function<std::unique_ptr<ExportFs>()> makeFs;
};

/** An export the app was writing when it stopped, as start-up recovery left it (export-transaction/1). The job is
 *  recorded as failed, never as completed: nothing had read it back. */
struct RecoveredJob
{
    std::string jobUuid;
    std::filesystem::path destination;
    std::string outcome;             // removed_incomplete, rolled_back, committed, left, none_found, pending
    std::string detail;              // for people
};

class ExportService
{
public:
    /** Opens the render store (C6) in the configured folders, outside every registered library. */
    static Result<std::unique_ptr<ExportService>> open (ExportServiceConfig);
    ~ExportService();

    /** The application's render store (C6). For the app's audition and the editor (render, drag-out). */
    RenderCache& renderStore() { return *cache_; }
    const ExportServiceConfig& config() const { return config_; }

    /** The name to put into the pack-name field when the export window opens (D-59): the pack project's, else the
     *  collection's or the library folder's (for a selection: of the one it was picked in), a kit's own; empty when
     *  there is none, and the person is asked. Reads the database only. */
    Result<std::string> suggestedPackName (const ExportScope&) const;

    /** Plans the scope with the options, then the pre-flight and pack QA (F-21, plan checks). Any thread. */
    Result<PreparedExport> prepare (const ExportScope&, const ExportOptions&) const;
    /** Writes the prepared export: renders through C4 into C6 (pinned for the job), writes the pack,
     *  programs and manifest. Every source is looked for again first, and compared as it is read; one that went away or changed since
     *  prepare() ends the job (failed, with the reason of each) and nothing is left at the destination (D-63). Then it reads every written file back (verifyExport, C1's decoder), records the job
     *  (export_jobs, export_items) and mirrors the render store into the database. Refuses a preparation
     *  that cannot export. Any thread; one run at a time per preparation. */
    Result<ExportOutcome> run (const PreparedExport&, const contracts::CancelToken&, ExportProgress&);

    /** Previews (F-22, screen 04): renders an item into the render store as the export would (the same key,
     *  so the export reuses it), pinned for `owner` (PinOwner::Kind::packProject: the pack project's node uuid,
     *  or the caller's own id for a selection), and decodes it and its source through C1. A copy is its source.
     *  Nothing is written outside the render store. Any thread. */
    Result<PreviewResult> preview (const PreparedExport&, std::size_t item, const std::string& owner, const contracts::CancelToken&,
                                   bool decode = true);
    /** Releases `owner`'s preview pins; the renders stay in the store until it needs the space. */
    std::size_t releasePreviews (const std::string& owner);
    /** The sheet that owned `owner` closed: its pins are released, and a preview still being rendered for it on
        a worker is refused when it arrives (cancelled) and leaves no pin behind. A pack project's uuid can be
        ended too (its previews are then simply released); only owners made by sessionPreviewOwner() stay
        closed, because a project's sheet can be opened again. */
    std::size_t endPreviewSession (const std::string& owner);
    /** A preview owner for previews that belong to no pack project (a selection, a folder): its pins are
     *  released when the sheet closes, and by open() at the next start if the app stopped first. */
    static std::string sessionPreviewOwner();
    /** The exports that were still "running" in the library database when this service opened, and what
        recovery did for each. Empty when none was. */
    const std::vector<RecoveredJob>& recoveredAtOpen() const { return recovered_; }
    PreviewStats previewStats (const std::string& owner) const;

    /** The pack folder of a finished export, for pack QA after writing (checkPack). */
    static QaReport checkWritten (const PreparedExport&, const ExportOutcome&);

private:
    explicit ExportService (ExportServiceConfig);
    ExportServiceConfig config_;
    std::unique_ptr<RenderCache> cache_;
    std::vector<RecoveredJob> recovered_;
    std::unique_ptr<ExportFs> newFs() const;
    void recoverInterruptedExports();
    mutable std::mutex sessionsMutex_;
    std::set<std::string> endedSessions_;      // session owners whose sheet closed
};

/** A one-line description of an item's method in the plan: "copied as it is", "converted 48 -> 44.1 kHz,
 *  24 -> 16-bit", "rendered from its recipe". */
std::string methodText (const PlannedItem&, const AudioTarget&);

/** The recipe of one pitched variation (PackBuilder.h, planVariations) of `base`: the variation's semitones are
 *  added to the recipe's transposition (its target note follows, when it has one), and the pitch mode is
 *  repitch, or pitch shift when the length is kept. Everything else is `base`'s. An error (invalid_argument)
 *  when the result is not a valid recipe, for example a transposition beyond the recipe's limit. */
Result<recipe::Recipe> variationRecipe (const recipe::Recipe& base, const Variation&, bool keepLength);

} // namespace sv::exp
