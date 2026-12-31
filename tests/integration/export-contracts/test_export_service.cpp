// Integration branch only (D-51; INTEGRATION-TESTS.md row "Export"). Export as the integrated app runs it
// (sv_export_app's ExportService), on a real library at the newest schema (13): sources scanned by Phase 1,
// virtual samples saved by Stream C's RecipeStore, pack projects made by Stream B's Organiser, renders by
// Stream C's FileRenderer through Stream F's render store (C6). Each export is read back by the service's
// own validation (verifyExport with C1's PcmReader) and, where Python is configured, by Stream F's
// independent validator (prototypes/export/validate_export.py). The library is hashed before and after:
// nothing may be written inside it (rule 1, INV-01). The export runs on a worker thread while this thread
// reads its progress, as the app does (TSan runs this test).
#include "IntegrationLibrary.h"
#include "ExportTestSupport.h"
#include "RunProgram.h"
#include "SmplReader.h"
#include "sv/audio_io/AudioReader.h"
#include "sv/render/Render.h"
#include "sv/render/Renderer.h"
#include "sv/audio_io/PcmReader.h"
#include "sv/core/Json.h"
#include "sv/db/Database.h"
#include "sv/editor/RecipeStore.h"
#include "sv/export/ExportService.h"
#include "sv/export/Rendering.h"
#include "sv/recipe/Recipe.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/virtual/Organiser.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <fstream>
#include <iterator>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <set>
#include <chrono>
#include <functional>
#include <optional>
#include <thread>
#include <vector>

using namespace svtest;
using namespace svtest::integration;
namespace ex = sv::exp;
namespace c = sv::contracts;
namespace rc = sv::recipe;

namespace {

std::vector<SourceSpec> serviceSources()
{
    WavOptions smpl;  smpl.smplRoot = 36;
    WavOptions b24;   b24.bits = 24;
    return {
        { "Drums/Kick 44k1 16 mono.wav", sine (55, 0.8, 0.3, 44100), 44100, 1, smpl },
        { "Drums/Snare 48k 24 mono.wav", noise (0.5, 0.25, 48000, 3), 48000, 1, b24 },
        { "Breaks/Amen 32k 16 mono.wav", sine (110, 0.5, 0.5, 32000), 32000, 1, WavOptions {} },
        { "Tones/Pad 96k 24 stereo.wav", sine (220, 0.5, 0.4, 96000, 2), 96000, 2, b24 },
    };
}

struct App
{
    IntegrationLibrary lib;
    std::unique_ptr<ex::ExportService> service;
    /** Faults injected into every file system the service makes from now on (none by default: FaultFs then only
        refuses, as Windows does, to remove a folder that holds an open file). */
    std::shared_ptr<svtest::exp::Faults> faults = std::make_shared<svtest::exp::Faults>();
    fs::path out;
    std::uint64_t cacheBudget = 2ull << 30;     // the render store's; a test that lowers it calls reopen()

    explicit App (const std::vector<SourceSpec>& sources = serviceSources()) : lib (LibraryOrigin::fresh, sources)
    {
        out = lib.tmp.path / "Exports";
        fs::create_directories (out);
        reopen();
    }
    /** Opens the service (again: as at the next start of the app). */
    void reopen()
    {
        service.reset();
        ex::ExportServiceConfig cfg;
        cfg.database = lib.dbFile;
        cfg.cacheRoot = lib.tmp.path / "Caches";
        cfg.keptRoot = lib.tmp.path / "Rendered";
        cfg.indexDir = lib.tmp.path / "AppData";
        cfg.appVersion = "integration-test";
        cfg.cacheBudgetBytes = cacheBudget;
        cfg.makeFs = [faults = faults]
        {
            auto f = *faults;
            f.refuseWhileOpen = false;   // only the faults a test asks for: otherwise exactly the real file system
            return std::unique_ptr<ex::ExportFs> (new svtest::exp::FaultFs (f));
        };
        auto s = ex::ExportService::open (cfg);
        INFO ((s.ok() ? std::string ("ok") : s.error().code + ": " + s.error().message));
        REQUIRE (s.ok());
        service = std::move (*s);
    }
    ex::ItemRef sample (const std::string& rel) { return { ex::ItemRef::Kind::sample, lib.sampleId (rel) }; }
    ex::ItemRef addVirtual (const std::string& rel, const std::string& name, const std::function<void (rc::Recipe&)>& edit)
    {
        const auto id = lib.sampleId (rel);
        auto st = lib.db->prepare ("SELECT uuid, lower(hex(audio_hash)), sample_rate, channels, frames FROM sample_files WHERE id = ?1");
        st.bind (1, id);
        REQUIRE (st.step());
        auto r = rc::makeNeutral ({ st.text (0), c::hashText (st.text (1)), st.int64 (2), st.int64 (3), st.int64 (4) });
        edit (r);
        auto made = sv::editor::RecipeStore (*lib.db).create (id, name, r);
        REQUIRE (made.ok());
        return { ex::ItemRef::Kind::virtualSample, made->id };
    }
    /** Prepares, then runs on a worker while this thread polls the progress (as the app's timer does). */
    ex::ExportOutcome exportOnWorker (const ex::PreparedExport& p, c::CancelToken& cancel, bool cancelAtOnce = false)
    {
        ex::ExportProgress progress;
        std::optional<sv::Result<ex::ExportOutcome>> result;
        std::atomic<bool> finished { false };
        if (cancelAtOnce) cancel.cancel();
        std::thread worker ([&] { result.emplace (service->run (p, cancel, progress)); finished.store (true); });
        std::size_t seenDone = 0;
        while (! finished.load())   // the app's timer reads the progress the same way
        {
            seenDone = std::max (seenDone, progress.done.load());
            std::this_thread::sleep_for (std::chrono::milliseconds (2));
        }
        worker.join();
        REQUIRE (result.has_value());
        INFO ((result->ok() ? std::string ("ok") : result->error().code + ": " + result->error().message));
        REQUIRE (result->ok());
        CHECK (seenDone <= progress.total.load());
        return std::move (**result);
    }
};

std::string fileBytes (const fs::path& p)
{
    std::ifstream f (p, std::ios::binary);
    return std::string ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>());
}

std::string blockers (const ex::PreparedExport& p)
{
    std::string s;
    for (const auto& b : p.blockers) s += b + "\n";
    return s;
}

std::string verifyText (const ex::VerifyReport& v)
{
    std::string s = v.summary();
    for (const auto& f : v.files)
        for (const auto& ck : f.checks)
            if (ck.outcome != ex::VerifyOutcome::pass) s += "\n  " + f.path + " " + ck.check + ": expected " + ck.expected + ", found " + ck.found;
    return s;
}

int validate (const fs::path& exportPath)
{
    const std::string python = svtest::exp::configuredPython();
    if (python.empty()) return -1;
    return svtest::exp::runProgram ({ python, "-I", sv::pathToUtf8 (sourceDir() / "prototypes" / "export" / "validate_export.py"), sv::pathToUtf8 (exportPath) });
}

} // namespace

TEST_CASE ("integration, export in the app: a selection of an original and a virtual sample, exported on a worker, read back, recorded",
           "[integration][export][app]")
{
    App app;
    const auto kick = app.sample ("Drums/Kick 44k1 16 mono.wav");
    const auto reversed = app.addVirtual ("Drums/Kick 44k1 16 mono.wav", "Kick reversed", [] (rc::Recipe& r) { r.region.reverse = true; r.level.gainDb = -3; });
    ex::ExportScope scope;
    scope.items = { kick, reversed };
    scope.label = "Selection";
    ex::ExportOptions o;
    o.destination = app.out;
    auto prepared = app.service->prepare (scope, o);
    REQUIRE (prepared.ok());
    INFO (blockers (*prepared));
    REQUIRE (prepared->canExport());
    CHECK (prepared->copies == 1);
    CHECK (prepared->renders == 1);
    CHECK (prepared->plan.rootName == "Selection");
    CHECK (ex::methodText (prepared->plan.items[0], prepared->plan.settings.audio) == "copied as it is");
    CHECK (ex::methodText (prepared->plan.items[1], prepared->plan.settings.audio) == "rendered from its recipe, TPDF dither");   // D-55: each integer file says what is done about dither

    c::CancelToken cancel;
    const auto outcome = app.exportOnWorker (*prepared, cancel);
    INFO (verifyText (outcome.verify));
    REQUIRE (outcome.report.state == ex::JobState::completed);
    CHECK (outcome.renders == 1);
    CHECK (outcome.verify.passed());
    CHECK (outcome.verify.files.size() == 3);                       // two samples and the manifest
    CHECK (outcome.recordError.empty());
    CHECK (outcome.mirrorError.empty());
    // The copy is its source, byte for byte; the render is the reversed kick, at the source's format.
    const auto copy = outcome.report.target / "Kick 44k1 16 mono.wav";
    CHECK (sv::sha256Hex (fileBytes (copy)) == sv::sha256Hex (fileBytes (app.lib.root / "Drums" / "Kick 44k1 16 mono.wav")));
    auto rendered = sv::audio::PcmReader::open (outcome.report.target / "Kick reversed.wav");
    REQUIRE (rendered.ok());
    CHECK ((*rendered)->info().sampleRate == 44100);
    CHECK ((*rendered)->info().frames == 13230);                    // 0.3 s, reversed (same length)

    // The job and its items are in the library database, with the validation in the job's report.
    auto db = sv::db::Database::open (app.lib.dbFile, sv::db::Database::Mode::readOnly);
    auto job = db->prepare ("SELECT state, json_extract (report_json, '$.verification.passed'), id FROM export_jobs WHERE uuid = ?1");
    job.bind (1, outcome.jobUuid);
    REQUIRE (job.step());
    CHECK (job.text (0) == "completed");
    CHECK (job.int64 (1) == 1);
    auto items = db->prepare ("SELECT count(*), sum (state = 'done'), sum (method = 'render') FROM export_items WHERE job_id = ?1");
    items.bind (1, job.int64 (2));
    REQUIRE (items.step());
    CHECK (items.int64 (0) == 2);
    CHECK (items.int64 (1) == 2);
    CHECK (items.int64 (2) == 1);
    // The render is mirrored into cache_entries for its virtual sample; the job's pins are released (ADR-0028).
    CHECK (db->scalarInt ("SELECT count(*) FROM cache_entries WHERE kind = 'preview_render'") >= 1);
    CHECK (db->scalarInt ("SELECT count(*) FROM cache_pins WHERE owner_kind = 'export_job'") == 0);
    CHECK (app.service->renderStore().stats().pinnedEntries == 0);

    const int rc = validate (outcome.report.target);
    if (rc == -1) WARN ("python3 was not found when configuring: the independent validator did not run");
    else CHECK (rc == 0);
    CHECK (hashTree (app.lib.root) == app.lib.sourcesBefore);
}

TEST_CASE ("integration, export in the app: a pack project for an MPC profile with MPC and SFZ programs; conversions checked by length; "
           "hardware compatibility marked unverified", "[integration][export][app][xpm]")
{
    App app;
    sv::virt::Organiser organiser (*app.lib.db);
    sv::virt::NewNode pack;
    pack.kind = ex::NodeKind::packProject;
    pack.name = "Night Drive Breaks";
    auto root = organiser.create (pack);
    REQUIRE (root.ok());
    sv::virt::NewNode drums;
    drums.kind = ex::NodeKind::collection;
    drums.name = "Drums";
    drums.parent = *root;
    auto drumsNode = organiser.create (drums);
    REQUIRE (drumsNode.ok());
    const auto up = app.addVirtual ("Breaks/Amen 32k 16 mono.wav", "Amen up 3", [] (rc::Recipe& r) { r.pitch.transposeSemitones = 3; });
    REQUIRE (organiser.addItems (*drumsNode, { app.sample ("Drums/Kick 44k1 16 mono.wav"), app.sample ("Drums/Snare 48k 24 mono.wav"),
                                               app.sample ("Breaks/Amen 32k 16 mono.wav"), up }).ok());

    ex::ExportScope scope;
    scope.kind = ex::ExportScope::Kind::node;
    scope.node = *root;
    scope.label = "Night Drive Breaks";
    ex::ExportOptions o;
    o.profileId = "akai-mpc-standalone";
    auto s = ex::settingsForProfile (o.profileId, {});
    REQUIRE (s.ok());
    o.settings = *s;
    o.destination = app.out;
    o.programs = { ex::ProgramFormat::mpcXpm, ex::ProgramFormat::sfz };
    auto prepared = app.service->prepare (scope, o);
    REQUIRE (prepared.ok());
    INFO (blockers (*prepared));
    REQUIRE (prepared->canExport());
    CHECK (prepared->sourceNodeId == root->value);
    // The profile converts to 44.1 kHz, 24-bit: the 16-bit kick, the 48 kHz snare and the 32 kHz break are converted.
    CHECK (prepared->conversions == 3);
    CHECK (prepared->renders == 1);
    std::size_t unverified = 0;
    for (const auto& i : prepared->plan.issues) if (i.code == ex::unverifiedIssueCode) ++unverified;
    CHECK (unverified == 2);                                       // the device profile, and the MPC programs
    CHECK (prepared->programPaths.size() == 2);

    c::CancelToken cancel;
    const auto outcome = app.exportOnWorker (*prepared, cancel);
    INFO (verifyText (outcome.verify));
    REQUIRE (outcome.report.state == ex::JobState::completed);
    CHECK (outcome.verify.passed());
    CHECK (outcome.report.extraFiles.size() == 2);
    // Lengths of the conversions: round half to even of frames x 44100 / source rate.
    std::map<std::string, std::string> frames;
    for (const auto& f : outcome.verify.files)
        for (const auto& ck : f.checks) if (ck.check == "frames") frames[f.path] = ck.found;
    CHECK (frames["Night Drive Breaks/Drums/Amen 32k 16 mono.wav"] == "22050");
    CHECK (frames["Night Drive Breaks/Drums/Snare 48k 24 mono.wav"] == "11025");
    // The manifest (beside the pack, as the profile says) carries the unverified warnings and notes.
    const auto manifest = sv::json::parse (fileBytes (app.out / "Night Drive Breaks.sonic-vault-manifest.json"));
    REQUIRE (manifest.has_value());
    std::size_t warned = 0;
    for (const auto& i : (*manifest)["issues"].items()) if (i["code"].asString() == ex::unverifiedIssueCode) ++warned;
    CHECK (warned == 2);
    bool xpmNoted = false;
    for (const auto& prog : (*manifest)["programs"].items())
        if (prog["kind"].asString() == "xpm") xpmNoted = prog["notes"].items().front().asString() == ex::xpmUnverifiedNote;
    CHECK (xpmNoted);
    CHECK (hashTree (app.lib.root) == app.lib.sourcesBefore);
}

TEST_CASE ("integration, export in the app: a library folder as a ZIP; refusals before anything is written; Stop",
           "[integration][export][app]")
{
    App app;
    ex::ExportScope folder;
    folder.kind = ex::ExportScope::Kind::libraryFolder;
    folder.libraryId = app.lib.libraryId;
    folder.relPath = "Drums";
    ex::ExportOptions o;
    o.destination = app.out;
    o.kind = ex::TargetKind::zip;

    SECTION ("the folder, as a ZIP, read back entry by entry")
    {
        auto prepared = app.service->prepare (folder, o);
        REQUIRE (prepared.ok());
        INFO (blockers (*prepared));
        REQUIRE (prepared->canExport());
        CHECK (prepared->plan.rootName == "Drums");
        CHECK (prepared->plan.items.size() == 2);
        c::CancelToken cancel;
        const auto outcome = app.exportOnWorker (*prepared, cancel);
        INFO (verifyText (outcome.verify));
        REQUIRE (outcome.report.state == ex::JobState::completed);
        CHECK (outcome.report.target.filename() == "Drums.zip");
        CHECK (outcome.verify.passed());
        CHECK (outcome.verify.notRun.size() == 1);                  // ZIP entries are not decoded: said
    }
    SECTION ("a destination inside the library is refused while planning; run refuses it too")
    {
        o.destination = app.lib.root / "Drums";
        auto prepared = app.service->prepare (folder, o);
        REQUIRE (prepared.ok());
        CHECK_FALSE (prepared->canExport());
        CHECK (prepared->preflight.status.code == ex::errc::destinationInsideLibrary);
        ex::ExportProgress progress;
        c::CancelToken cancel;
        CHECK_FALSE (app.service->run (*prepared, cancel, progress).ok());
    }
    SECTION ("no destination, or a relative one, is refused: an export goes only where the person chose")
    {
        for (const auto& d : { fs::path(), fs::path ("Exports") })
        {
            o.destination = d;
            auto prepared = app.service->prepare (folder, o);
            REQUIRE (prepared.ok());
            CHECK_FALSE (prepared->canExport());
            CHECK (prepared->preflight.status.code == ex::errc::destinationMissing);
        }
    }
    SECTION ("an existing pack is not replaced without the person's confirmation")
    {
        o.kind = ex::TargetKind::folder;
        fs::create_directories (app.out / "Drums");
        auto prepared = app.service->prepare (folder, o);
        REQUIRE (prepared.ok());
        CHECK_FALSE (prepared->canExport());
        CHECK (prepared->preflight.status.code == ex::errc::destinationExists);
    }
    SECTION ("Stop before the first file: the job ends cancelled, nothing reaches the destination, and it is recorded")
    {
        o.kind = ex::TargetKind::folder;
        auto prepared = app.service->prepare (folder, o);
        REQUIRE (prepared.ok());
        REQUIRE (prepared->canExport());
        c::CancelToken cancel;
        const auto outcome = app.exportOnWorker (*prepared, cancel, true);
        CHECK (outcome.report.state == ex::JobState::cancelled);
        CHECK_FALSE (fs::exists (app.out / "Drums"));
        CHECK_FALSE (outcome.verify.passed());
        auto db = sv::db::Database::open (app.lib.dbFile, sv::db::Database::Mode::readOnly);
        auto job = db->prepare ("SELECT state FROM export_jobs WHERE uuid = ?1");
        job.bind (1, outcome.jobUuid);
        REQUIRE (job.step());
        CHECK (job.text (0) == "cancelled");
    }
    CHECK (hashTree (app.lib.root) == app.lib.sourcesBefore);
    std::vector<std::string> left;
    for (const auto& e : fs::directory_iterator (app.out))
        if (sv::pathToUtf8 (e.path().filename()).rfind (ex::stagingPrefix, 0) == 0) left.push_back (sv::pathToUtf8 (e.path().filename()));
    CHECK (left.empty());                                           // no staging folder left behind
}

TEST_CASE ("integration, export in the app: previews (screen 04): the render the export will write, kept for the project, level matched, "
           "and reused by the export", "[integration][export][app][preview]")
{
    App app;
    const auto kick = app.sample ("Drums/Kick 44k1 16 mono.wav");
    const auto quieter = app.addVirtual ("Drums/Kick 44k1 16 mono.wav", "Kick quieter", [] (rc::Recipe& r) { r.region.reverse = true; r.level.gainDb = -6.0; });
    ex::ExportScope scope;
    scope.items = { kick, quieter };
    scope.label = "Preview Pack";
    ex::ExportOptions o;
    o.destination = app.out;
    auto prepared = app.service->prepare (scope, o);
    REQUIRE (prepared.ok());
    REQUIRE (prepared->canExport());
    CHECK (prepared->packProjectUuid.empty());                     // a selection: the caller names the previews' owner
    const std::string owner = ex::ExportService::sessionPreviewOwner();
    c::CancelToken cancel;

    // A copy is its source: nothing is rendered, and it is not level-shifted.
    auto copy = app.service->preview (*prepared, 0, owner, cancel);
    REQUIRE (copy.ok());
    CHECK_FALSE (copy->madeNow);
    CHECK (copy->preview.file == prepared->plan.items[0].info.sourcePath);
    CHECK (copy->levelMatchDb == 0.0);

    // The virtual sample: rendered once into the store, pinned for the owner, decoded as the export writes it.
    auto first = app.service->preview (*prepared, 1, owner, cancel);
    REQUIRE (first.ok());
    CHECK (first->madeNow);
    REQUIRE (first->preview.cacheEntry.has_value());
    CHECK (fs::exists (first->preview.file));
    CHECK (first->exported.sampleRate == 44100);
    CHECK (first->exported.frames == first->source.frames);        // reversed: the same length
    // Level matching: -6 dB of gain gives +6.00 dB back, by RMS, within the 16-bit word length's dither.
    CHECK (std::abs (first->levelMatchDb - 20.0 * std::log10 (1.0 / std::pow (10.0, -6.0 / 20.0))) < 0.05);
    const auto stats = app.service->previewStats (owner);
    CHECK (stats.entries == 1);
    CHECK (stats.bytes == first->preview.cacheEntry->bytes);
    auto again = app.service->preview (*prepared, 1, owner, cancel);
    REQUIRE (again.ok());
    CHECK_FALSE (again->madeNow);                                   // the store had it
    CHECK (again->preview.file == first->preview.file);

    // The export reuses the preview's render, and writes exactly the previewed bytes.
    const auto outcome = app.exportOnWorker (*prepared, cancel);
    REQUIRE (outcome.report.state == ex::JobState::completed);
    CHECK (outcome.renders == 0);
    CHECK (outcome.verify.passed());
    CHECK (sv::sha256Hex (fileBytes (outcome.report.target / "Kick quieter.wav")) == first->preview.cacheEntry->outputSha256);

    // Releasing the previews releases the pins; the render stays in the store until it needs the space.
    CHECK (app.service->releasePreviews (owner) == 1);
    CHECK (app.service->previewStats (owner).entries == 0);
    CHECK (fs::exists (first->preview.file));
    CHECK (hashTree (app.lib.root) == app.lib.sourcesBefore);
}

TEST_CASE ("integration, export in the app: previews of a pack project are kept for the project; a skipped or out-of-range item is refused",
           "[integration][export][app][preview]")
{
    App app;
    sv::virt::Organiser organiser (*app.lib.db);
    sv::virt::NewNode pack;
    pack.kind = ex::NodeKind::packProject;
    pack.name = "Project Previews";
    auto root = organiser.create (pack);
    REQUIRE (root.ok());
    const auto up = app.addVirtual ("Breaks/Amen 32k 16 mono.wav", "Amen up 3", [] (rc::Recipe& r) { r.pitch.transposeSemitones = 3; });
    REQUIRE (organiser.addItems (*root, { up }).ok());
    ex::ExportScope scope;
    scope.kind = ex::ExportScope::Kind::node;
    scope.node = *root;
    ex::ExportOptions o;
    o.destination = app.out;
    auto prepared = app.service->prepare (scope, o);
    REQUIRE (prepared.ok());
    const auto info = organiser.node (*root);
    REQUIRE (info.ok());
    CHECK (prepared->packProjectUuid == info->uuid);
    c::CancelToken cancel;
    auto pv = app.service->preview (*prepared, 0, prepared->packProjectUuid, cancel);
    REQUIRE (pv.ok());
    CHECK (pv->madeNow);
    CHECK (app.service->previewStats (prepared->packProjectUuid).entries >= 1);
    CHECK_FALSE (app.service->preview (*prepared, 5, prepared->packProjectUuid, cancel).ok());
    CHECK_FALSE (app.service->preview (*prepared, 0, std::string(), cancel).ok());

    // A sheet's own (session) previews are released at the next start if the app stopped before the sheet
    // closed; a pack project's previews stay pinned for the project.
    const auto session = ex::ExportService::sessionPreviewOwner();
    REQUIRE (app.service->preview (*prepared, 0, session, cancel, false).ok());
    CHECK (app.service->previewStats (session).entries == 1);
    app.reopen();
    CHECK (app.service->previewStats (session).entries == 0);
    CHECK (app.service->previewStats (prepared->packProjectUuid).entries >= 1);
    CHECK (hashTree (app.lib.root) == app.lib.sourcesBefore);
}

TEST_CASE ("integration, export in the app: previews asked for on several workers at once render once, while another thread reads "
           "the counts (as the sheet's play buttons and Make all previews do)", "[integration][export][app][preview][threads]")
{
    App app;
    const auto quieter = app.addVirtual ("Drums/Kick 44k1 16 mono.wav", "Kick quieter", [] (rc::Recipe& r) { r.region.reverse = true; r.level.gainDb = -6.0; });
    ex::ExportScope scope;
    scope.items = { app.sample ("Drums/Snare 48k 24 mono.wav"), quieter };
    scope.label = "Threads";
    ex::ExportOptions o;
    o.destination = app.out;
    auto prepared = app.service->prepare (scope, o);
    REQUIRE (prepared.ok());
    const auto plan = std::make_shared<const ex::PreparedExport> (std::move (*prepared));
    const std::string owner = ex::ExportService::sessionPreviewOwner();
    c::CancelToken cancel;
    constexpr int workers = 4;
    std::vector<std::optional<sv::Result<ex::PreviewResult>>> results (workers);
    std::atomic<bool> go { false }, done { false };
    std::atomic<int> finished { 0 };
    std::vector<std::thread> threads;
    for (int t = 0; t < workers; ++t)
        threads.emplace_back ([&, t]
        {
            while (! go.load()) std::this_thread::yield();
            results[(std::size_t) t].emplace (app.service->preview (*plan, 1, owner, cancel, t % 2 == 0));   // half decode, half only render
            ++finished;
        });
    std::atomic<bool> tooMany { false };
    std::atomic<int> reads { 0 };
    std::thread reader ([&]
    {
        while (! go.load()) std::this_thread::yield();
        do { if (app.service->previewStats (owner).entries > 1) tooMany = true; ++reads; std::this_thread::yield(); } while (! done.load());
    });
    go = true;
    for (auto& th : threads) th.join();
    done = true;
    reader.join();
    REQUIRE (finished.load() == workers);
    CHECK (reads.load() > 0);
    CHECK_FALSE (tooMany.load());                                   // never more than one entry for the owner
    int made = 0;
    std::filesystem::path file;
    for (auto& r : results)
    {
        REQUIRE (r.has_value());
        REQUIRE (r->ok());
        if ((*r)->madeNow) ++made;
        if (file.empty()) file = (*r)->preview.file;
        CHECK ((*r)->preview.file == file);                         // one file in the store for the key
    }
    CHECK (made == 1);                                              // concurrent requests for one key render once (C6)
    CHECK (app.service->previewStats (owner).entries == 1);
    CHECK (app.service->releasePreviews (owner) == 1);
    CHECK (hashTree (app.lib.root) == app.lib.sourcesBefore);
}

// ---- every shipped profile: the written export read back against its documented rules ---------------------------
// The reader is tests/streams/export/profile_readback.py (Python; no code shared with sv_export). Its rules, the
// source of each and the status of that knowledge are in docs/research/export/FORMAT-RULES.md. Every shipped
// profile is a draft whose facts are still to verify and whose compatibility is untested, so every test name
// says so, and nothing here is a device verification.

namespace {

struct ProfileRun
{
    std::string id;
    sv::json::Value result;          // the reader's RESULT.json
    int exitCode = -1;
    std::string output;
    ex::QaReport qa;                 // pack QA of the plan (what the person sees before exporting)
    fs::path pack;
};

/** Exports one pack project with `profileId` (its own program formats, plus `extraPrograms`) and reads it back. */
ProfileRun exportAndReadBack (App& app, const std::string& profileId, std::vector<ex::ProgramFormat> extraPrograms = {})
{
    ProfileRun run;
    run.id = profileId;
    const auto* profile = ex::findProfile (profileId);
    REQUIRE (profile != nullptr);
    // The profile says what it is: a draft, untested, with facts still to verify. Nothing is called compatible.
    CHECK (profile->status == "draft");
    CHECK (profile->compatibility == "untested");
    CHECK_FALSE (profile->verified());
    CHECK (profile->factsToVerify == profile->facts);

    sv::virt::Organiser organiser (*app.lib.db);
    sv::virt::NewNode pack;
    pack.kind = ex::NodeKind::packProject;
    pack.name = "N\xC3\xA4" "chte: Breaks?";                        // "Nächte: Breaks?": non-ASCII, ':' and '?'
    auto root = organiser.create (pack);
    REQUIRE (root.ok());
    sv::virt::NewNode drums;
    drums.kind = ex::NodeKind::folder;
    drums.name = "Drums & Perc.";                                   // a trailing dot (FAT strips it)
    drums.parent = *root;
    auto drumsNode = organiser.create (drums);
    REQUIRE (drumsNode.ok());
    sv::virt::NewNode deep;
    deep.kind = ex::NodeKind::folder;
    deep.name = "Deep*One";
    deep.parent = *drumsNode;
    auto deepNode = organiser.create (deep);
    REQUIRE (deepNode.ok());
    const auto up = app.addVirtual ("Breaks/Amen 32k 16 mono.wav", "R\xC3\xA9" "ese: Dark F#1 (a long descriptive name)",
                                    [] (rc::Recipe& r) { r.pitch.transposeSemitones = 3; });
    REQUIRE (organiser.addItems (*drumsNode, { app.sample ("Drums/Kick 44k1 16 mono.wav"), app.sample ("Drums/Snare 48k 24 mono.wav"), up }).ok());
    REQUIRE (organiser.addItems (*deepNode, { app.sample ("Breaks/Amen 32k 16 mono.wav"), app.sample ("Tones/Pad 96k 24 stereo.wav") }).ok());

    ex::ExportScope scope;
    scope.kind = ex::ExportScope::Kind::node;
    scope.node = *root;
    ex::ExportOptions o;
    o.profileId = profileId;
    auto s = ex::settingsForProfile (profileId, {});
    REQUIRE (s.ok());
    o.settings = *s;
    o.destination = app.out;
    std::string programNames;
    for (const auto& name : s->programFormats)
        if (auto f = ex::programFormatFromName (name)) { o.programs.push_back (*f); programNames += (programNames.empty() ? "" : ",") + name; }
    for (auto f : extraPrograms) { o.programs.push_back (f); programNames += std::string (programNames.empty() ? "" : ",") + ex::programFormatName (f); }
    auto prepared = app.service->prepare (scope, o);
    REQUIRE (prepared.ok());
    if (! prepared->canExport() && prepared->preflight.status.code == ex::errc::nameNotAccepted)
    {
        // This machine's file system does not take the names the profile's rules allow (Windows: the pack's '?',
        // the folders' '*' and trailing dot). The export says so before writing anything, and the person plans with
        // the destination's rules instead. The read-back then checks the same profile rules on the stricter names.
        WARN ("the destination refused the profile's names; planned again with NTFS rules: " << prepared->preflight.status.message);
        CHECK_FALSE (prepared->preflight.unacceptedNames.empty());
        const auto charset = o.settings.rules.charset;
        const auto maxChars = o.settings.rules.maxNameChars;
        const auto countsExtension = o.settings.rules.charLimitIncludesExtension;
        o.settings.rules = ex::NameRules::forFs (ex::TargetFs::ntfs);
        o.settings.rules.charset = charset;
        o.settings.rules.maxNameChars = maxChars;
        o.settings.rules.charLimitIncludesExtension = countsExtension;
        prepared = app.service->prepare (scope, o);
        REQUIRE (prepared.ok());
    }
    INFO (blockers (*prepared));
    REQUIRE (prepared->canExport());
    run.qa = prepared->qa;
    // A device profile's export is marked unverified in the plan, before anything is written.
    std::size_t unverified = 0;
    for (const auto& i : prepared->plan.issues) if (i.code == ex::unverifiedIssueCode) ++unverified;
    if (profile->device()) CHECK (unverified >= 1);

    c::CancelToken cancel;
    const auto outcome = app.exportOnWorker (*prepared, cancel);
    INFO (verifyText (outcome.verify));
    INFO ("job " << ex::jobStateName (outcome.report.state) << "; " << outcome.report.destinationError.code << ": " << outcome.report.destinationError.message);
    for (const auto& item : outcome.report.items)
        if (! item.code.empty()) UNSCOPED_INFO ("item " << item.index << ": " << item.code << ": " << item.detail);
    REQUIRE (outcome.report.state == ex::JobState::completed);
    CHECK (outcome.verify.passed());
    run.pack = outcome.report.target;

    const std::string python = svtest::exp::configuredPython();
    if (python.empty()) SKIP ("no Python interpreter was configured: the read-back did not run (never a pass)");
    const auto resultFile = app.out / sv::utf8ToPath (profileId + ".readback.json");
    std::vector<std::string> argv { python, "-I", sv::pathToUtf8 (sourceDir() / "tests" / "streams" / "export" / "profile_readback.py"),
                                    sv::pathToUtf8 (sourceDir() / "schema" / "export-profiles" / sv::utf8ToPath (profileId + ".json")),
                                    sv::pathToUtf8 (run.pack), sv::pathToUtf8 (resultFile) };
    if (! programNames.empty()) { argv.push_back ("--programs"); argv.push_back (programNames); }
    run.exitCode = svtest::exp::runProgram (argv);                 // its table goes to the test's output
    REQUIRE (fs::exists (resultFile));
    auto parsed = sv::json::parse (fileBytes (resultFile));
    REQUIRE (parsed.has_value());
    run.result = *parsed;
    for (const auto& r : run.result["rules"].items())
        if (r["outcome"].asString() == "fail") run.output += r["id"].asString() + " (" + r["source"].asString() + "): " + r["detail"].asString() + "\n";
    INFO ("failed rules:\n" << run.output);
    CHECK (run.result["profile"].asString() == profileId);
    CHECK (run.result["device_verified"].isBool());
    CHECK_FALSE (run.result["device_verified"].asBool (true));     // the reader never claims a device was tested
    CHECK (run.result["compatibility"].asString() == "untested");
    CHECK (run.result["facts_verified"].items().empty());
    CHECK (run.exitCode == 0);
    CHECK (run.result["failed"].items().empty());
    CHECK (hashTree (app.lib.root) == app.lib.sourcesBefore);
    return run;
}

std::string outcomeOf (const ProfileRun& run, const std::string& rule)
{
    for (const auto& r : run.result["rules"].items()) if (r["id"].asString() == rule) return r["outcome"].asString();
    return "missing";
}

/** The fact mismatches as "RULE fact file" lines, sorted. */
std::vector<std::string> mismatches (const ProfileRun& run)
{
    std::vector<std::string> out;
    for (const auto& m : run.result["mismatches"].items())
        out.push_back (m["id"].asString() + " " + m["fact"].asString() + " " + m["file"].asString());
    std::sort (out.begin(), out.end());
    return out;
}

/** Every fact mismatch the reader found was told to the person by pack QA, as a warning (the fact is unverified). */
void checkMismatchesWereReported (const ProfileRun& run)
{
    const std::string rootName = sv::pathToUtf8 (run.pack.filename());
    for (const auto& m : run.result["mismatches"].items())
    {
        const std::string path = rootName + "/" + m["file"].asString();
        bool told = false;
        for (const auto& f : run.qa.findings)
            if (f.check == ex::QaCheck::formatNotAccepted && f.path == path) { told = true; CHECK (f.severity == ex::QaFinding::Severity::warning); }
        INFO (m["id"].asString() << " " << path);
        CHECK (told);
    }
}

void checkEveryRuleIsDocumented (const ProfileRun& run)
{
    const auto doc = fileBytes (sourceDir() / "docs" / "research" / "export" / "FORMAT-RULES.md");
    REQUIRE_FALSE (doc.empty());
    REQUIRE (run.result["rules"].items().size() >= 30);
    for (const auto& r : run.result["rules"].items())
    {
        INFO (r["id"].asString());
        CHECK (doc.find ("| `" + r["id"].asString() + "` | " + r["status"].asString() + " |") != std::string::npos);
        CHECK_FALSE (r["source"].asString().empty());
    }
}

} // namespace

TEST_CASE ("profile read-back, generic-folder (draft profile; no device involved): manifest, names, layout and kept audio follow the "
           "documented rules", "[integration][export][app][readback]")
{
    App app;
    const auto run = exportAndReadBack (app, "generic-folder");
    CHECK (outcomeOf (run, "MAN-PLACE") == "pass");
    CHECK (outcomeOf (run, "MAN-FILES") == "pass");
    CHECK (outcomeOf (run, "AUDIO-KEEP") == "pass");
    CHECK (outcomeOf (run, "LAYOUT") == "pass");
    CHECK (outcomeOf (run, "MAN-UNVERIFIED") == "not-applicable");
    CHECK (mismatches (run).empty());
    checkEveryRuleIsDocumented (run);
}

TEST_CASE ("profile read-back, sfz (FORMAT KNOWLEDGE UNVERIFIED: written from the author's knowledge of the SFZ documentation, not loaded "
           "in a player): the programs parse and follow the profile's headers, opcodes, ranges and sample paths",
           "[integration][export][app][readback][unverified]")
{
    App app;
    const auto run = exportAndReadBack (app, "sfz");
    for (const char* rule : { "SFZ-TEXT", "SFZ-HEADERS", "SFZ-OPCODES", "SFZ-RANGES", "SFZ-SAMPLES", "AUDIO-KEEP" })
    {
        INFO (rule);
        CHECK (outcomeOf (run, rule) == "pass");
    }
    CHECK (mismatches (run).empty());
}

TEST_CASE ("profile read-back, decent-sampler (FORMAT KNOWLEDGE UNVERIFIED: written from the author's knowledge of the Decent Sampler "
           "documentation, not loaded in the player): the presets are well-formed and follow the profile's structure",
           "[integration][export][app][readback][unverified]")
{
    App app;
    const auto run = exportAndReadBack (app, "decent-sampler");
    for (const char* rule : { "DS-STRUCTURE", "DS-ATTRIBUTES", "DS-SAMPLES", "AUDIO-KEEP" })
    {
        INFO (rule);
        CHECK (outcomeOf (run, rule) == "pass");
    }
    CHECK (mismatches (run).empty());
}

TEST_CASE ("profile read-back, akai-mpc-standalone with MPC programs (HARDWARE COMPATIBILITY UNVERIFIED; .xpm FORMAT KNOWLEDGE UNVERIFIED: "
           "public sources only, no reference file, not loaded on an MPC): 44.1 kHz 24-bit WAV, exFAT ASCII names, sections, .xpm structure",
           "[integration][export][app][readback][unverified][xpm]")
{
    App app;
    const auto run = exportAndReadBack (app, "akai-mpc-standalone", { ex::ProgramFormat::mpcXpm });
    for (const char* rule : { "MAN-UNVERIFIED", "NAME-CHARSET", "NAME-FORBIDDEN", "NAME-CASE", "LAYOUT", "AUDIO-RIFF", "AUDIO-CONVERT",
                              "XPM-NOTICE", "XPM-ROOT", "XPM-PROGRAM", "XPM-INSTRUMENTS", "XPM-LAYERS", "XPM-SAMPLES",
                              "FACT-CONTAINERS", "FACT-RATES", "FACT-DEPTHS", "FACT-CHANNELS" })
    {
        INFO (rule);
        CHECK (outcomeOf (run, rule) == "pass");
    }
    CHECK (mismatches (run).empty());
}

TEST_CASE ("profile read-back, polyend-tracker (HARDWARE COMPATIBILITY UNVERIFIED; device facts to verify): 44.1 kHz 16-bit WAV, FAT32 "
           "ASCII names, sections; the stereo file differs from the profile's mono fact and pack QA says so",
           "[integration][export][app][readback][unverified]")
{
    App app;
    const auto run = exportAndReadBack (app, "polyend-tracker");
    for (const char* rule : { "MAN-UNVERIFIED", "NAME-CHARSET", "NAME-FORBIDDEN", "LAYOUT", "AUDIO-RIFF", "AUDIO-CONVERT", "FACT-RATES", "FACT-DEPTHS" })
    {
        INFO (rule);
        CHECK (outcomeOf (run, rule) == "pass");
    }
    // The profile keeps channels (mono conversion waits for tg.channels/1), and its fact, still to verify, lists mono
    // only: the stereo pad is written in stereo. That is a difference from the fact, reported, not hidden.
    const auto m = mismatches (run);
    REQUIRE (m.size() == 1);
    CHECK (m[0].rfind ("FACT-CHANNELS audio.channels ", 0) == 0);
    CHECK (m[0].find ("Pad 96k 24 stereo.wav") != std::string::npos);
    checkMismatchesWereReported (run);
}

TEST_CASE ("profile read-back, dirtywave-m8 (HARDWARE COMPATIBILITY UNVERIFIED; device facts to verify): 44.1 kHz WAV with the word "
           "length kept, FAT32 ASCII names, sections", "[integration][export][app][readback][unverified]")
{
    App app;
    const auto run = exportAndReadBack (app, "dirtywave-m8");
    for (const char* rule : { "MAN-UNVERIFIED", "NAME-CHARSET", "NAME-FORBIDDEN", "LAYOUT", "AUDIO-RIFF", "AUDIO-CONVERT", "FACT-CONTAINERS",
                              "FACT-DEPTHS", "FACT-CHANNELS", "FACT-NAME-CHARSET" })
    {
        INFO (rule);
        CHECK (outcomeOf (run, rule) == "pass");
    }
    CHECK (mismatches (run).empty());
}

TEST_CASE ("profile read-back, roland-mc-707-mc-101 (HARDWARE COMPATIBILITY UNVERIFIED; device facts to verify): 44.1 kHz 16-bit WAV, "
           "flat, names of at most 16 characters", "[integration][export][app][readback][unverified]")
{
    App app;
    const auto run = exportAndReadBack (app, "roland-mc-707-mc-101");
    for (const char* rule : { "MAN-UNVERIFIED", "NAME-CHARSET", "NAME-LENGTH-DEVICE", "NAME-FORBIDDEN", "LAYOUT", "AUDIO-RIFF", "AUDIO-CONVERT",
                              "FACT-RATES", "FACT-DEPTHS", "FACT-CHANNELS", "FACT-NAME-LENGTH", "FACT-NAME-CHARSET" })
    {
        INFO (rule);
        CHECK (outcomeOf (run, rule) == "pass");
    }
    CHECK (mismatches (run).empty());
}

TEST_CASE ("profile read-back, roland-p-6 (HARDWARE COMPATIBILITY UNVERIFIED; device facts to verify): 44.1 kHz 16-bit WAV, flat, "
           "numbered names", "[integration][export][app][readback][unverified]")
{
    App app;
    const auto run = exportAndReadBack (app, "roland-p-6");
    for (const char* rule : { "MAN-UNVERIFIED", "NAME-CHARSET", "NAME-FORBIDDEN", "LAYOUT", "AUDIO-RIFF", "AUDIO-CONVERT", "FACT-RATES", "FACT-DEPTHS" })
    {
        INFO (rule);
        CHECK (outcomeOf (run, rule) == "pass");
    }
    CHECK (mismatches (run).empty());
    // The profile's template numbers the files across the pack: "01_", "02_", ...
    std::size_t numbered = 0;
    for (const auto& e : fs::directory_iterator (run.pack))
    {
        const auto name = sv::pathToUtf8 (e.path().filename());
        if (e.path().extension() == ".wav") { ++numbered; CHECK ((name.size() > 3 && std::isdigit ((unsigned char) name[0]) && std::isdigit ((unsigned char) name[1]) && name[2] == '_')); }
    }
    CHECK (numbered == 5);
}

TEST_CASE ("profile read-back, ableton-push-3 (HARDWARE COMPATIBILITY UNVERIFIED; device facts to verify): files kept as they are, "
           "the manifest beside the pack", "[integration][export][app][readback][unverified]")
{
    App app;
    const auto run = exportAndReadBack (app, "ableton-push-3");
    for (const char* rule : { "MAN-PLACE", "MAN-UNVERIFIED", "AUDIO-RIFF", "AUDIO-KEEP", "FACT-CONTAINERS", "FACT-DEPTHS", "FACT-CHANNELS" })
    {
        INFO (rule);
        CHECK (outcomeOf (run, rule) == "pass");
    }
    // The path is built through the UTF-8 helper: on Windows a path joined with a narrow std::string reads it in
    // the ANSI code page, and the pack's name has an "ä" (run 50962910116: the file was there, this check looked
    // for another name).
    const auto besideManifest = app.out / sv::utf8ToPath (ex::besideManifestName (sv::pathToUtf8 (run.pack.filename())));
    INFO (sv::pathToUtf8 (besideManifest));
    CHECK (fs::exists (besideManifest));
    CHECK (run.pack.filename() == sv::utf8ToPath (sv::pathToUtf8 (run.pack.filename())));   // the name survives the round trip
    CHECK (sv::pathToUtf8 (run.pack.filename()).find ("N\xC3\xA4" "chte") == 0);             // and is the pack's, with its "ä"
    CHECK (mismatches (run).empty());
}

TEST_CASE ("profile read-back: every shipped profile has its read-back test, and each is a draft with untested compatibility",
           "[integration][export][app][readback]")
{
    // The tests above, by profile id. A profile added to schema/export-profiles without a read-back test fails here.
    const std::set<std::string> tested { "generic-folder", "sfz", "decent-sampler", "akai-mpc-standalone", "polyend-tracker", "dirtywave-m8",
                                         "roland-mc-707-mc-101", "roland-p-6", "ableton-push-3" };
    std::set<std::string> shipped, onDisk;
    for (const auto& p : ex::builtInProfiles())
    {
        shipped.insert (p.id);
        INFO (p.id);
        CHECK (p.status == "draft");
        CHECK (p.compatibility == "untested");
        CHECK_FALSE (p.verified());
    }
    for (const auto& e : fs::directory_iterator (sourceDir() / "schema" / "export-profiles"))
        if (e.path().extension() == ".json" && e.path().filename() != "export-profile.schema.json") onDisk.insert (sv::pathToUtf8 (e.path().stem()));
    CHECK (shipped == tested);
    CHECK (onDisk == tested);
}

// ---- the pack builder's model with the real recipe model and renderer (D-51 §2; no screen) ------------------------

TEST_CASE ("integration, pack builder: pitched variations of one sound are valid recipes, each its own, and render at their pitch",
           "[integration][export][app][packbuilder]")
{
    App app;
    const auto id = app.lib.sampleId ("Drums/Kick 44k1 16 mono.wav");     // 0.3 s at 44.1 kHz: 13230 frames; root 36
    auto st = app.lib.db->prepare ("SELECT uuid, lower(hex(audio_hash)), sample_rate, channels, frames FROM sample_files WHERE id = ?1");
    st.bind (1, id);
    REQUIRE (st.step());
    const std::int64_t sourceFrames = st.int64 (4);
    const auto base = rc::makeNeutral ({ st.text (0), c::hashText (st.text (1)), st.int64 (2), st.int64 (3), sourceFrames });

    ex::VariationSpec spec;
    spec.sourceRootMidi = 36;
    spec.steps = ex::VariationSpec::Steps::pick;
    spec.notes = { 24, 36, 48 };
    spec.nameTemplate = "{name} {root}";
    const auto plan = ex::planVariations ("Kick", spec);
    REQUIRE (plan.ok());
    REQUIRE (plan->size() == 3);

    std::set<std::string> hashes;
    std::vector<ex::ItemRef> made;
    for (const auto& v : *plan)
    {
        INFO (v.name);
        auto recipe = ex::variationRecipe (base, v, false);
        REQUIRE (recipe.ok());
        CHECK (rc::validate (*recipe).empty());
        CHECK (recipe->pitch.transposeSemitones == v.semitones);
        CHECK (recipe->pitch.mode == rc::PitchMode::repitch);
        CHECK (hashes.insert (rc::recipeHash (*recipe)).second);           // each variation is its own recipe
        auto saved = sv::editor::RecipeStore (*app.lib.db).create (id, v.name, *recipe);
        REQUIRE (saved.ok());
        made.push_back ({ ex::ItemRef::Kind::virtualSample, saved->id });
    }
    CHECK ((*plan)[1].semitones == 0);
    CHECK (rc::recipeHash (*ex::variationRecipe (base, (*plan)[1], false)) == rc::recipeHash (base));   // the source's note: the recipe itself

    // Keeping the length is the recipe's pitch-shift mode; a transposition beyond the recipe's limit is refused.
    auto kept = ex::variationRecipe (base, (*plan)[2], true);
    REQUIRE (kept.ok());
    CHECK (kept->pitch.mode == rc::PitchMode::shift);
    auto far = base;
    far.pitch.transposeSemitones = 40;
    auto refused = ex::variationRecipe (far, (*plan)[2], false);
    REQUIRE_FALSE (refused.ok());
    CHECK (refused.error().code == ex::errc::invalidArgument);

    // Rendered by Stream C's renderer through the export: an octave down is twice as long, an octave up half.
    ex::ExportScope scope;
    scope.items = made;
    scope.label = "Variations";
    ex::ExportOptions o;
    o.destination = app.out;
    auto prepared = app.service->prepare (scope, o);
    REQUIRE (prepared.ok());
    INFO (blockers (*prepared));
    REQUIRE (prepared->canExport());
    c::CancelToken cancel;
    const auto outcome = app.exportOnWorker (*prepared, cancel);
    INFO (verifyText (outcome.verify));
    REQUIRE (outcome.report.state == ex::JobState::completed);
    CHECK (outcome.verify.passed());
    std::map<std::string, std::int64_t> frames;
    for (const auto& f : outcome.verify.files)
        for (const auto& ck : f.checks) if (ck.check == "frames") frames[f.path] = std::stoll (ck.found);
    REQUIRE (frames.count ("Variations/Kick C0.wav") == 1);
    REQUIRE (frames.count ("Variations/Kick C1.wav") == 1);
    REQUIRE (frames.count ("Variations/Kick C2.wav") == 1);
    CHECK (frames["Variations/Kick C1.wav"] == sourceFrames);
    CHECK (std::llabs (frames["Variations/Kick C0.wav"] - 2 * sourceFrames) <= 2);
    CHECK (std::llabs (frames["Variations/Kick C2.wav"] - sourceFrames / 2) <= 2);
    CHECK (hashTree (app.lib.root) == app.lib.sourcesBefore);
}

// ---- the previews page's service calls, as the sheet makes them, on several threads (for ThreadSanitizer) ---------

TEST_CASE ("integration, export in the app: the previews sheet's calls on its workers and its message thread (play buttons, the level-match "
           "switch asking again, Make all previews, the counts, Release, and closing while a render runs) leave no pin behind",
           "[integration][export][app][preview][threads]")
{
    App app;
    std::vector<ex::ItemRef> items { app.sample ("Drums/Kick 44k1 16 mono.wav") };
    for (int i = 0; i < 6; ++i)
        items.push_back (app.addVirtual (i % 2 ? "Tones/Pad 96k 24 stereo.wav" : "Breaks/Amen 32k 16 mono.wav", "Preview " + std::to_string (i),
                                         [i] (rc::Recipe& r) { r.level.gainDb = -1.0 - i; r.region.reverse = i % 3 == 0; }));
    ex::ExportScope scope;
    scope.items = items;
    scope.label = "Sheet";
    ex::ExportOptions o;
    o.destination = app.out;
    auto prepared = app.service->prepare (scope, o);
    REQUIRE (prepared.ok());
    const auto plan = std::make_shared<const ex::PreparedExport> (std::move (*prepared));
    const std::size_t count = plan->plan.items.size();
    REQUIRE (count == 7);

    for (int round = 0; round < 3; ++round)
    {
        // One sheet: its own owner and cancel token, as ExportSheet has them.
        const std::string owner = ex::ExportService::sessionPreviewOwner();
        auto cancel = std::make_shared<c::CancelToken>();
        std::atomic<bool> go { false };
        std::atomic<int> unexpected { 0 }, served { 0 };
        auto note = [&] (const sv::Result<ex::PreviewResult>& r)
        {
            if (r.ok()) ++served;
            else if (r.error().code != ex::errc::cancelled) ++unexpected;   // after closing, only "cancelled" is right
        };
        std::vector<std::thread> workers;
        // The play buttons: each press is one worker job that renders and decodes one file.
        for (std::size_t i = 1; i <= 3; ++i)
            workers.emplace_back ([&, i] { while (! go.load()) std::this_thread::yield(); note (app.service->preview (*plan, i, owner, *cancel)); });
        // The level-match switch asks for the shown file again (the render is in the store by then, or still running).
        workers.emplace_back ([&] { while (! go.load()) std::this_thread::yield(); note (app.service->preview (*plan, 1, owner, *cancel)); });
        // Make all previews: one job, every file, renders only, stopping when the sheet cancels.
        workers.emplace_back ([&]
        {
            while (! go.load()) std::this_thread::yield();
            for (std::size_t i = 0; i < count; ++i) { if (cancel->cancelled()) break; note (app.service->preview (*plan, i, owner, *cancel, false)); }
        });
        go = true;
        // The message thread: the counts on every repaint, Release previews, then the sheet closes.
        std::size_t most = 0;
        for (int i = 0; i < 20; ++i) { most = std::max (most, app.service->previewStats (owner).entries); std::this_thread::yield(); }
        (void) app.service->releasePreviews (owner);                       // the Release previews button, while jobs run
        if (round == 0) for (auto& w : workers) w.join();                  // round 0: the sheet stays open until its jobs end
        cancel->cancel();                                                  // ExportSheet::close()
        (void) app.service->endPreviewSession (owner);
        for (auto& w : workers) if (w.joinable()) w.join();
        INFO ("round " << round << ": " << served.load() << " previews served, at most " << most << " entries seen");
        CHECK (unexpected.load() == 0);
        if (round == 0) CHECK (served.load() == 4 + (int) count);          // nothing was cancelled: every call was served
        // Closed: nothing stays pinned for the sheet, whatever was still rendering, and a late call is refused.
        CHECK (app.service->previewStats (owner).entries == 0);
        auto late = app.service->preview (*plan, 2, owner, c::CancelToken {}, false);
        REQUIRE_FALSE (late.ok());
        CHECK (late.error().code == ex::errc::cancelled);
        CHECK (app.service->previewStats (owner).entries == 0);
    }
    // The renders themselves are still in the store (released, not deleted), and an export still works and reuses them.
    c::CancelToken cancel;
    const auto outcome = app.exportOnWorker (*plan, cancel);
    REQUIRE (outcome.report.state == ex::JobState::completed);
    CHECK (outcome.verify.passed());
    CHECK (outcome.renders == 0);
    CHECK (hashTree (app.lib.root) == app.lib.sourcesBefore);
}

// ---- labels (D-52): everything not tested on a device, or in a player, says so; nothing claims mono -----------------

namespace {

bool hasIssue (const sv::json::Value& issues, const std::string& code, const std::string& detail)
{
    for (const auto& i : issues.items())
        if (i["code"].asString() == code && i["detail"].asString() == detail) return true;
    return false;
}

} // namespace

TEST_CASE ("labels: every profile and every program format that is not verified is labelled in the plan, the manifest, the job report "
           "and the screens' label text; a missing label fails", "[integration][export][app][labels]")
{
    // Every program format has its label, its code and its note; the list is the whole enumeration.
    std::set<std::string> formatNames;
    for (auto f : ex::allProgramFormats())
    {
        INFO (ex::programFormatName (f));
        formatNames.insert (ex::programFormatName (f));
        REQUIRE_FALSE (ex::programFormatVerified (f));              // none is verified: when one is, its evidence comes with the change
        CHECK_FALSE (std::string (ex::programScreenLabel (f)).empty());
        CHECK_FALSE (std::string (ex::programUnverifiedNote (f)).empty());
        CHECK_FALSE (std::string (ex::programUnverifiedIssueCode (f)).empty());
        CHECK (std::string (ex::programUnverifiedNote (f)).find ("unverified") != std::string::npos);
        const std::string label = ex::programScreenLabel (f);
        CHECK ((label.find ("unverified") != std::string::npos || label.find ("untested") != std::string::npos));
    }
    CHECK (formatNames == std::set<std::string> { "sfz", "dspreset", "xpm" });
    for (const char* name : { "sfz", "dspreset", "xpm" })
    {
        const auto f = ex::programFormatFromName (name);
        REQUIRE (f.has_value());
        const auto all = ex::allProgramFormats();
        CHECK (std::find (all.begin(), all.end(), *f) != all.end());   // nothing can be written that the list leaves out
    }

    REQUIRE (ex::builtInProfiles().size() == 9);
    for (const auto& profile : ex::builtInProfiles())
    {
        DYNAMIC_SECTION (profile.id)
        {
            const bool plainFolder = profile.kind == "generic";
            REQUIRE_FALSE (profile.verified());
            const auto label = ex::profileScreenLabel (profile);
            const auto code = ex::profileUnverifiedIssueCode (profile);
            const auto note = ex::profileUnverifiedNote (profile);
            if (plainFolder)
            {
                CHECK (label.empty());                              // WAV files in a folder, for a computer: no device, no player format
                CHECK (code.empty());
            }
            else
            {
                CHECK (label == (profile.device() ? "Untested on the device" : "Untested in a player"));
                CHECK (code == (profile.device() ? ex::unverifiedIssueCode : ex::formatUnverifiedIssueCode));
                CHECK (note.find (profile.name) != std::string::npos);
                CHECK (note.find ("untested") != std::string::npos);
                CHECK (note.find ("does not claim") != std::string::npos);
            }

            App app;
            ex::ExportScope scope;
            scope.items = { app.sample ("Drums/Kick 44k1 16 mono.wav"), app.sample ("Drums/Snare 48k 24 mono.wav") };
            scope.label = "Label Pack";
            ex::ExportOptions o;
            o.profileId = profile.id;
            auto s = ex::settingsForProfile (profile.id, {});
            REQUIRE (s.ok());
            o.settings = *s;
            o.destination = app.out;
            o.programs = ex::allProgramFormats();
            auto prepared = app.service->prepare (scope, o);
            REQUIRE (prepared.ok());
            INFO (blockers (*prepared));
            REQUIRE (prepared->canExport());
            auto inPlan = [&] (const std::string& c, const std::string& d)
            {
                return std::any_of (prepared->plan.issues.begin(), prepared->plan.issues.end(), [&] (const ex::PlanIssue& i) { return i.code == c && i.detail == d; });
            };
            if (! plainFolder) CHECK (inPlan (code, note));
            for (auto f : ex::allProgramFormats()) { INFO (ex::programFormatName (f)); CHECK (inPlan (ex::programUnverifiedIssueCode (f), ex::programUnverifiedNote (f))); }

            c::CancelToken cancel;
            const auto outcome = app.exportOnWorker (*prepared, cancel);
            INFO (verifyText (outcome.verify));
            REQUIRE (outcome.report.state == ex::JobState::completed);
            const auto manifest = sv::json::parse (outcome.report.manifestJson);
            REQUIRE (manifest.has_value());
            const auto reportText = app.lib.db->scalarText ("SELECT report_json FROM export_jobs ORDER BY id DESC LIMIT 1");
            const auto report = sv::json::parse (reportText);
            REQUIRE (report.has_value());
            if (! plainFolder)
            {
                CHECK (hasIssue ((*manifest)["issues"], code, note));          // the manifest says it
                CHECK (hasIssue ((*report)["plan_issues"], code, note));            // the job report says it
            }
            std::set<std::string> written;
            for (const auto& prog : (*manifest)["programs"].items()) written.insert (prog["kind"].asString());
            CHECK (written == formatNames);                                    // every format was really written here
            for (auto f : ex::allProgramFormats())
            {
                INFO (ex::programFormatName (f));
                CHECK (hasIssue ((*manifest)["issues"], ex::programUnverifiedIssueCode (f), ex::programUnverifiedNote (f)));
                CHECK (hasIssue ((*report)["plan_issues"], ex::programUnverifiedIssueCode (f), ex::programUnverifiedNote (f)));
            }
            CHECK (hashTree (app.lib.root) == app.lib.sourcesBefore);
        }
    }
}

TEST_CASE ("labels: a kit's program format is labelled too, whichever it is", "[integration][export][app][labels]")
{
    for (auto f : ex::allProgramFormats())
    {
        DYNAMIC_SECTION (ex::programFormatName (f))
        {
            App app;
            ex::ExportScope scope;
            scope.kind = ex::ExportScope::Kind::kit;
            scope.kit.name = "Label Kit";
            scope.kit.format = f;
            ex::KitPad pad;
            pad.note = 36;
            pad.layers.push_back ({ app.sample ("Drums/Kick 44k1 16 mono.wav"), 1, 127, 0 });
            scope.kit.pads.push_back (pad);
            scope.label = scope.kit.name;
            ex::ExportOptions o;
            o.destination = app.out;
            auto prepared = app.service->prepare (scope, o);
            REQUIRE (prepared.ok());
            INFO (blockers (*prepared));
            CHECK (std::any_of (prepared->plan.issues.begin(), prepared->plan.issues.end(), [&] (const ex::PlanIssue& i)
                                { return i.code == ex::programUnverifiedIssueCode (f) && i.detail == ex::programUnverifiedNote (f); }));
            CHECK (hashTree (app.lib.root) == app.lib.sourcesBefore);
        }
    }
}

TEST_CASE ("labels: nothing writes or claims mono until its channel method is validated", "[integration][export][app][labels][mono]")
{
    // When Stream C's tg.channels/1 is accepted by the reviewer, this flag changes with its evidence, and this test with it.
    REQUIRE_FALSE (ex::monoConversionValidated);

    // No shipped profile asks for mono.
    for (const auto& profile : ex::builtInProfiles())
    {
        INFO (profile.id);
        auto s = ex::settingsForProfile (profile.id, {});
        REQUIRE (s.ok());
        CHECK (s->audio.channels != 1);
    }
    // An export that asks for mono is refused, with the reason, whoever asks.
    {
        App app;
        ex::ExportScope scope;
        scope.items = { app.sample ("Tones/Pad 96k 24 stereo.wav") };
        scope.label = "Mono Pack";
        ex::ExportOptions o;
        o.destination = app.out;
        o.settings.audio.mode = ex::AudioTarget::Mode::convert;
        o.settings.audio.sampleRate = 44100;
        o.settings.audio.bitDepth = 16;
        o.settings.audio.channels = 1;
        auto prepared = app.service->prepare (scope, o);
        REQUIRE (prepared.ok());
        CHECK_FALSE (prepared->canExport());
        CHECK (std::find (prepared->blockers.begin(), prepared->blockers.end(), std::string (ex::monoNotAvailableReason)) != prepared->blockers.end());
        c::CancelToken cancel;
        ex::ExportProgress progress;
        CHECK_FALSE (app.service->run (*prepared, cancel, progress).ok());
        CHECK (fs::is_empty (app.out));
        CHECK (hashTree (app.lib.root) == app.lib.sourcesBefore);
    }
    // The words on the screens, in the app's "What works" text, in the profiles and in the format rules: a line that
    // speaks of mono together with converting, summing, supporting or compatibility must say that it is not so yet.
    const std::vector<fs::path> files {
        sourceDir() / "app" / "gui" / "ExportSheets.cpp", sourceDir() / "app" / "Main.cpp",
        sourceDir() / "docs" / "research" / "export" / "FORMAT-RULES.md",
        sourceDir() / "schema" / "export-profiles" / "polyend-tracker.json", sourceDir() / "schema" / "export-profiles" / "roland-p-6.json",
        sourceDir() / "schema" / "export-profiles" / "akai-mpc-standalone.json", sourceDir() / "schema" / "export-profiles" / "dirtywave-m8.json",
        sourceDir() / "schema" / "export-profiles" / "ableton-push-3.json", sourceDir() / "schema" / "export-profiles" / "roland-mc-707-mc-101.json",
    };
    auto lower = [] (std::string t) { for (auto& ch : t) ch = (char) std::tolower ((unsigned char) ch); return t; };
    auto has = [] (const std::string& text, std::initializer_list<const char*> words)
    {
        for (const char* w : words) if (text.find (w) != std::string::npos) return true;
        return false;
    };
    std::size_t monoLines = 0;
    for (const auto& file : files)
    {
        const auto text = fileBytes (file);
        REQUIRE_FALSE (text.empty());
        std::size_t start = 0, number = 0;
        while (start < text.size())
        {
            auto end = text.find ('\n', start);
            if (end == std::string::npos) end = text.size();
            const auto line = lower (text.substr (start, end - start));
            start = end + 1;
            ++number;
            if (line.find ("mono") == std::string::npos || line.find ("monospace") != std::string::npos) continue;
            if (! has (line, { "convert", "conversion", "sum", "compatib", "support", "available", "offered" })) continue;
            ++monoLines;
            INFO (sv::pathToUtf8 (file.filename()) << ":" << number << ": " << line);
            CHECK (has (line, { "not ", "unavailable", "until", "waits", "needs", "unknown", "to verify", "to-verify", "decision", "expected", "never" }));
        }
    }
    CHECK (monoLines >= 3);                                          // the scan really found the lines it is about
}

TEST_CASE ("failure safety in the app: an export that fails is recorded as failed, with its reason, and leaves no pack",
           "[integration][export][app][safety]")
{
    App app;
    ex::ExportScope scope;
    scope.items = { app.sample ("Drums/Kick 44k1 16 mono.wav"), app.sample ("Drums/Snare 48k 24 mono.wav") };
    scope.label = "Failing Pack";
    ex::ExportOptions o;
    o.destination = app.out / "card";
    fs::create_directories (o.destination);
    o.programs = { ex::ProgramFormat::sfz };
    auto prepared = app.service->prepare (scope, o);
    REQUIRE (prepared.ok());
    REQUIRE (prepared->canExport());

    SECTION ("the destination is gone when the export starts (a card pulled out after planning)")
    {
        fs::remove_all (o.destination);
        c::CancelToken cancel;
        const auto outcome = app.exportOnWorker (*prepared, cancel);
        CHECK (outcome.report.state == ex::JobState::failed);
        CHECK (outcome.report.destinationError.code == ex::errc::destinationMissing);
        CHECK (outcome.report.manifestJson.empty());
        CHECK_FALSE (outcome.verify.passed());                      // nothing to read back is never a pass
        CHECK_FALSE (fs::exists (o.destination));
        CHECK (app.lib.db->scalarText ("SELECT state FROM export_jobs ORDER BY id DESC LIMIT 1") == "failed");
        const auto report = sv::json::parse (app.lib.db->scalarText ("SELECT report_json FROM export_jobs ORDER BY id DESC LIMIT 1"));
        REQUIRE (report.has_value());
        CHECK ((*report)["state"].asString() == "failed");
        CHECK ((*report)["destination_error"]["code"].asString() == ex::errc::destinationMissing);
        CHECK (app.lib.db->scalarInt ("SELECT count(*) FROM export_items WHERE state = 'done'") == 0);
    }
    SECTION ("stopped by the person before it starts")
    {
        c::CancelToken cancel;
        const auto outcome = app.exportOnWorker (*prepared, cancel, true);
        CHECK (outcome.report.state == ex::JobState::cancelled);
        CHECK (outcome.report.manifestJson.empty());
        CHECK (fs::is_empty (o.destination));                       // no pack, no staging folder
        CHECK (app.lib.db->scalarText ("SELECT state FROM export_jobs ORDER BY id DESC LIMIT 1") == "cancelled");
        CHECK (app.lib.db->scalarInt ("SELECT count(*) FROM export_items WHERE state = 'done'") == 0);
    }
    CHECK (hashTree (app.lib.root) == app.lib.sourcesBefore);
}

// ---- the export transaction in the app (export-transaction/1; D-55): what the library database says ---------------

TEST_CASE ("export transaction in the app: an export interrupted at any stage of its commit is recorded as failed; at the next start the "
           "destination is put right and the job is never recorded as completed", "[integration][export][app][transaction]")
{
    struct Stage { const char* name; int rename; bool after; bool pastCommit; };
    // Manifest beside the pack: rename 1 puts the manifest beside, rename 2 puts the pack in place (the commit point).
    const Stage stages[] = {
        { "the volume removed as the manifest is put beside", 1, false, false },
        { "the volume removed after the manifest is beside, before the pack", 1, true, false },
        { "the volume removed as the pack is put in place", 2, false, false },
        { "the volume removed just after the pack is in place", 2, true, true },
    };
    for (const auto& stage : stages)
    {
        DYNAMIC_SECTION (stage.name)
        {
            App app;
            const fs::path card = app.out / "card";
            fs::create_directories (card);
            ex::ExportScope scope;
            scope.items = { app.sample ("Drums/Kick 44k1 16 mono.wav"), app.sample ("Drums/Snare 48k 24 mono.wav") };
            scope.label = "Card Pack";
            ex::ExportOptions o;
            o.destination = card;
            o.settings.manifest = ex::ManifestPlacement::beside;
            auto prepared = app.service->prepare (scope, o);
            REQUIRE (prepared.ok());
            INFO (blockers (*prepared));
            REQUIRE (prepared->canExport());

            if (stage.after) app.faults->volumeGoneAfterRename = stage.rename; else app.faults->volumeGoneAtRename = stage.rename;
            c::CancelToken cancel;
            const auto outcome = app.exportOnWorker (*prepared, cancel);
            *app.faults = {};
            const fs::path pack = card / "Card Pack", manifest = card / "Card Pack.sonic-vault-manifest.json";
            auto state = [&] { return app.lib.db->scalarText ("SELECT state FROM export_jobs ORDER BY id DESC LIMIT 1"); };
            if (stage.pastCommit)
            {
                // Every required file was put in place before the volume went, but the flush after the pack's rename
                // failed: the pack is there, and the export is not reported as plainly completed.
                CHECK (outcome.report.state == ex::JobState::completedWithErrors);
                CHECK (outcome.report.destinationError.code == "commit_not_flushed");
                CHECK (state() != "completed");
                CHECK (fs::is_directory (pack));
                CHECK (fs::is_regular_file (manifest));
            }
            else
            {
                CHECK (outcome.report.state == ex::JobState::failed);
                CHECK (state() == "failed");
                CHECK_FALSE (fs::exists (pack));                   // no pack is in place at any stage before the commit point
                CHECK_FALSE (outcome.verify.passed());
            }
            REQUIRE_FALSE (outcome.report.leftover.empty());        // the staging folder could not be removed: the volume was gone

            // As if the app had stopped at that moment instead: the job is still "running" in the library database.
            app.lib.db->exec ("UPDATE export_jobs SET state = 'running', finished_at = NULL, report_json = NULL WHERE id = (SELECT max(id) FROM export_jobs)");
            app.lib.db->exec ("UPDATE export_items SET state = 'pending' WHERE job_id = (SELECT max(id) FROM export_jobs)");
            app.reopen();                                           // the next start
            REQUIRE (app.service->recoveredAtOpen().size() == 1);
            const auto& rec = app.service->recoveredAtOpen().front();
            INFO (rec.outcome << ": " << rec.detail);
            CHECK (rec.outcome == (stage.pastCommit ? "committed" : "rolled_back"));
            CHECK (state() == "failed");                            // never "completed": nothing read it back
            const auto report = sv::json::parse (app.lib.db->scalarText ("SELECT report_json FROM export_jobs ORDER BY id DESC LIMIT 1"));
            REQUIRE (report.has_value());
            CHECK ((*report)["state"].asString() == "failed");
            CHECK ((*report)["destination_error"]["code"].asString() == "interrupted");
            CHECK ((*report)["recovery"].asString() == rec.outcome);
            CHECK (app.lib.db->scalarInt ("SELECT count(*) FROM export_items WHERE state IN ('pending', 'done')") == 0);
            CHECK (app.lib.db->scalarInt ("SELECT count(*) FROM export_jobs WHERE state = 'running'") == 0);
            std::vector<std::string> left;
            for (const auto& e : fs::directory_iterator (card)) left.push_back (sv::pathToUtf8 (e.path().filename()));
            std::sort (left.begin(), left.end());
            if (stage.pastCommit) CHECK (left == std::vector<std::string> { "Card Pack", "Card Pack.sonic-vault-manifest.json" });
            else CHECK (left.empty());                              // the destination is as it was before the export

            // A second start finds nothing more to do.
            app.reopen();
            CHECK (app.service->recoveredAtOpen().empty());
            CHECK (hashTree (app.lib.root) == app.lib.sourcesBefore);
        }
    }
}

TEST_CASE ("export transaction in the app: an interrupted export whose destination is not there at the next start stays pending, and is put "
           "right when the destination is seen again", "[integration][export][app][transaction]")
{
    App app;
    const fs::path card = app.out / "card", away = app.out / "card (unplugged)";
    fs::create_directories (card);
    ex::ExportScope scope;
    scope.items = { app.sample ("Drums/Kick 44k1 16 mono.wav") };
    scope.label = "Card Pack";
    ex::ExportOptions o;
    o.destination = card;
    o.settings.manifest = ex::ManifestPlacement::beside;
    auto prepared = app.service->prepare (scope, o);
    REQUIRE (prepared.ok());
    REQUIRE (prepared->canExport());
    app.faults->volumeGoneAtRename = 2;                             // the manifest is beside; the pack is not in place
    c::CancelToken cancel;
    REQUIRE (app.exportOnWorker (*prepared, cancel).report.state == ex::JobState::failed);
    *app.faults = {};
    REQUIRE (fs::exists (card / "Card Pack.sonic-vault-manifest.json"));   // the state the reviewer asked about, mirrored: a manifest, no pack
    REQUIRE_FALSE (fs::exists (card / "Card Pack"));
    app.lib.db->exec ("UPDATE export_jobs SET state = 'running', finished_at = NULL, report_json = NULL");

    fs::rename (card, away);                                        // the card is not plugged in at the next start
    app.reopen();
    REQUIRE (app.service->recoveredAtOpen().size() == 1);
    CHECK (app.service->recoveredAtOpen().front().outcome == "pending");
    CHECK (app.lib.db->scalarText ("SELECT state FROM export_jobs") == "failed");
    CHECK (fs::exists (away / "Card Pack.sonic-vault-manifest.json"));   // untouched while away

    fs::rename (away, card);                                        // plugged in again
    app.reopen();
    REQUIRE (app.service->recoveredAtOpen().size() == 1);
    CHECK (app.service->recoveredAtOpen().front().outcome == "rolled_back");
    CHECK (fs::is_empty (card));
    CHECK (app.lib.db->scalarText ("SELECT state FROM export_jobs") == "failed");
    app.reopen();
    CHECK (app.service->recoveredAtOpen().empty());
    CHECK (hashTree (app.lib.root) == app.lib.sourcesBefore);
}


// ---- SV-ENG-001: loop points and root note in rendered files -------------------------------------------------
// The expected frames are worked out by hand here (region offset, reversal, 2^(semitones/12), 160/147), never taken
// from the renderer's mapping functions. The files are read by Python (SmplReader.h). As a second check, the source has
// a click on the first and on the last frame of the loop, so the audio itself shows where the loop lies.
namespace {

constexpr int clickFrames = 20000, loopFirst = 3000, loopLast = 8999;   // the loop [3000, 9000)

std::vector<SourceSpec> clickSources()
{
    std::vector<float> x ((std::size_t) clickFrames, 0.0f);
    x[loopFirst] = 0.5f;
    x[loopLast] = 0.25f;
    return { { "Loops/Clicks 44k1 16 mono.wav", x, 44100, 1, WavOptions {} } };
}
const char* const clicks = "Loops/Clicks 44k1 16 mono.wav";

void loopAt (rc::Recipe& r, std::int64_t start, std::int64_t end, rc::LoopMode mode = rc::LoopMode::forward)
{
    r.loop = { true, start, end, mode, 0, rc::Curve::linear };
}

/** One virtual sample exported through the service; the written file. */
fs::path exportOne (App& app, const ex::ItemRef& item, const std::string& name, double rate, const std::string& label, int* renders = nullptr)
{
    ex::ExportScope scope;
    scope.items = { item };
    scope.label = label;
    ex::ExportOptions o;
    o.destination = app.out;
    if (rate > 0)
    {
        o.settings.audio.mode = ex::AudioTarget::Mode::convert;
        o.settings.audio.sampleRate = rate;
        o.settings.audio.bitDepth = 16;
    }
    auto prepared = app.service->prepare (scope, o);
    REQUIRE (prepared.ok());
    INFO (blockers (*prepared));
    REQUIRE (prepared->canExport());
    c::CancelToken cancel;
    const auto outcome = app.exportOnWorker (*prepared, cancel);
    INFO (verifyText (outcome.verify));
    REQUIRE (outcome.report.state == ex::JobState::completed);
    CHECK (outcome.verify.passed());
    if (renders) *renders = outcome.renders;
    return outcome.report.target / sv::utf8ToPath (name + ".wav");
}

std::vector<float> samplesOf (const fs::path& file)
{
    auto r = sv::audio::PcmReader::open (file);
    REQUIRE (r.ok());
    std::vector<float> v ((std::size_t) (*r)->info().frames);
    float* p[] = { v.data() };
    REQUIRE ((*r)->read (0, (std::int64_t) v.size(), p).ok());
    return v;
}

} // namespace

TEST_CASE ("integration, SV-ENG-001: an exported edited sound carries its loop in a smpl chunk, in the frames of the file written",
           "[integration][export][app][smpl]")
{
    if (svtest::exp::configuredPython().empty()) SKIP ("python3 was not found when configuring; the independent reader did not run");
    struct Row { const char* name; double rate; std::function<void (rc::Recipe&)> edit; const char* expected; std::int64_t strongClick, weakClick; };
    const Row rows[] = {
        { "as recorded", 0, [] (rc::Recipe& r) { loopAt (r, 3000, 9000); }, "60 SVNR 0 1 0 3000 8999 frames 20000 after data", 3000, 8999 },
        { "whole sound", 0, [] (rc::Recipe& r) { loopAt (r, 0, 20000); }, "60 SVNR 0 1 0 0 19999 frames 20000 after data", 3000, 8999 },
        { "first frame only", 0, [] (rc::Recipe& r) { loopAt (r, 0, 1); }, "60 SVNR 0 1 0 0 0 frames 20000 after data", 3000, 8999 },
        { "last frame only", 0, [] (rc::Recipe& r) { loopAt (r, 19999, 20000); }, "60 SVNR 0 1 0 19999 19999 frames 20000 after data", 3000, 8999 },
        { "region one frame in", 0, [] (rc::Recipe& r) { r.region.startFrame = 1; loopAt (r, 3000, 9000); }, "60 SVNR 0 1 0 2999 8998 frames 19999 after data", 2999, 8998 },
        { "reversed", 0, [] (rc::Recipe& r) { r.region.reverse = true; loopAt (r, 3000, 9000); }, "60 SVNR 0 1 0 11000 16999 frames 20000 after data", 16999, 11000 },
        { "an octave up", 0, [] (rc::Recipe& r) { r.pitch.transposeSemitones = 12; loopAt (r, 3000, 9000); }, "60 SVNR 0 1 0 1500 4499 frames 10000 after data", 1500, 4499 },
        // 2^(-5/12) = 0.7491535: 3000 -> 4004.52, 9000 -> 12013.56, 20000 -> 26696.80
        { "five down", 0, [] (rc::Recipe& r) { r.pitch.transposeSemitones = -5; loopAt (r, 3000, 9000); }, "60 SVNR 0 1 0 4005 12013 frames 26697 after data", 4005, 12012 },
        // 160/147: 3000 -> 3265.31, 9000 -> 9795.92, 20000 -> 21768.71
        { "at 48 kHz", 48000, [] (rc::Recipe& r) { loopAt (r, 3000, 9000); }, "60 SVNR 0 1 0 3265 9795 frames 21769 after data", 3265, 9795 },
        { "whole at 48 kHz", 48000, [] (rc::Recipe& r) { loopAt (r, 0, 20000); }, "60 SVNR 0 1 0 0 21768 frames 21769 after data", 3265, 9795 },
        // region [1, 19999) reversed: [10999, 16999); an octave up: 5499.5 and 8499.5, to even 5500 and 8500; 160/147: 5986.39, 9251.70
        { "everything at once", 48000, [] (rc::Recipe& r) { r.region = { 1, 19999, true, false }; r.pitch.transposeSemitones = 12; loopAt (r, 3000, 9000); },
          "60 SVNR 0 1 0 5986 9251 frames 10883 after data", 9251, 5986 },
        { "ping-pong", 0, [] (rc::Recipe& r) { loopAt (r, 3000, 9000, rc::LoopMode::pingPong); }, "60 SVNR 0 1 1 3000 8999 frames 20000 after data", 3000, 8999 },
        { "root and loop", 0, [] (rc::Recipe& r) { r.pitch.rootNote = rc::Nullable<rc::RootNote>::of ({ 48, rc::RootSource::user }); r.pitch.transposeSemitones = 12; loopAt (r, 3000, 9000); },
          "60 0 0 1 0 1500 4499 frames 10000 after data", 1500, 4499 },                       // a real note 60: not marked
        { "root and loop at 48 kHz", 48000, [] (rc::Recipe& r) { r.pitch.rootNote = rc::Nullable<rc::RootNote>::of ({ 45, rc::RootSource::user }); loopAt (r, 3000, 9000); },
          "45 0 0 1 0 3265 9795 frames 21769 after data", 3265, 9795 },
        { "root only, three up", 0, [] (rc::Recipe& r) { r.pitch.rootNote = rc::Nullable<rc::RootNote>::of ({ 40, rc::RootSource::user }); r.pitch.transposeSemitones = 12; },
          "52 0 0 0 frames 10000 after data", 1500, 4499 },
        { "root above the range", 0, [] (rc::Recipe& r) { r.pitch.rootNote = rc::Nullable<rc::RootNote>::of ({ 120, rc::RootSource::user }); r.pitch.transposeSemitones = 12; }, "none", 1500, 4499 },
        { "neither", 0, [] (rc::Recipe& r) { r.region.reverse = true; }, "none", 16999, 11000 },
        { "not asked for", 0, [] (rc::Recipe& r) { r.pitch.rootNote = rc::Nullable<rc::RootNote>::of ({ 48, rc::RootSource::user }); loopAt (r, 3000, 9000); r.metadataOut = rc::MetadataOut { false, false, false }; },
          "none", 3000, 8999 },
    };
    App app (clickSources());
    int n = 0;
    for (const auto& row : rows)
    {
        INFO (row.name);
        const auto item = app.addVirtual (clicks, row.name, row.edit);
        const auto file = exportOne (app, item, row.name, row.rate, "Loop " + std::to_string (++n));
        CHECK (svtest::exp::readSmplFully (file, app.lib.tmp.path / "smpl.txt") == row.expected);

        // The audio agrees: the clicks of the loop's first and last frame are where they should be, within a frame
        // where the sound was resampled (a click there falls between frames).
        const auto x = samplesOf (file);
        auto peakNear = [&] (std::int64_t centre)
        {
            std::int64_t best = centre - 40;
            for (auto i = centre - 40; i <= centre + 40; ++i) if (std::fabs (x[(std::size_t) i]) > std::fabs (x[(std::size_t) best])) best = i;
            return best;
        };
        CHECK (std::abs (peakNear (row.strongClick) - row.strongClick) <= 1);
        CHECK (std::abs (peakNear (row.weakClick) - row.weakClick) <= 1);

        // The app's own reader: a loop without a known root does not become a root note (SV-BETA-008).
        std::string error;
        const auto read = sv::audio::openFile (file, &error);
        REQUIRE (read);
        const std::string expected = row.expected;
        if (expected == "none") { CHECK_FALSE (read->info().embeddedRootMidi); CHECK_FALSE (read->info().embeddedLoopJson); }
        else if (expected.find ("SVNR") != std::string::npos) { CHECK_FALSE (read->info().embeddedRootMidi); CHECK (read->info().embeddedLoopJson); }
        else CHECK (read->info().embeddedRootMidi == std::stoi (expected));
    }
    CHECK (hashTree (app.lib.root) == app.lib.sourcesBefore);
}

TEST_CASE ("integration, SV-ENG-001: the audio is the same with and without the chunk, and a file without loop or root is byte for byte as before",
           "[integration][export][smpl][render]")
{
    IntegrationLibrary lib (LibraryOrigin::fresh, { { "Tone.wav", sine (220, 0.5, 0.2, 44100, 2), 44100, 2, WavOptions {} } });
    auto source = sv::audio::PcmReader::open (lib.root / "Tone.wav");
    REQUIRE (source.ok());
    const auto& info = (*source)->info();
    const auto out = lib.tmp.path / "out";
    fs::create_directories (out);
    sv::render::FileRenderer renderer ({ lib.root });
    c::CancelToken go;
    auto recipe = rc::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", info.pcmHash, 44100, 2, info.frames });
    recipe.level.gainDb = -3;
    auto render = [&] (const rc::Recipe& r, c::RenderSettings s, bool metadata)
    {
        s.writeRecipeMetadata = metadata;
        const auto key = renderer.keyFor (info, r, s);
        REQUIRE (key.ok());
        auto made = renderer.render (**source, r, s, out, go);
        REQUIRE (made.ok());
        CHECK (made->key == *key);
        CHECK (made->key.recipeHash == rc::recipeHash (r));
        CHECK (made->key.rendererVersion == "0.3.0");
        CHECK (made->metadataNotWritten == (! metadata && r.loop.enabled));   // a caller that did not ask can see it
        return std::move (*made);
    };
    for (const auto& [bits, isFloat, dither] : { std::tuple { 16, false, "tpdf" }, std::tuple { 24, false, "tpdf" }, std::tuple { 24, false, "none" }, std::tuple { 32, true, "none" } })
    {
        INFO (bits << (isFloat ? " float " : " ") << dither);
        c::RenderSettings s;
        s.bitDepth = bits; s.floatOutput = isFloat; s.ditherMode = dither;
        // Neither a loop nor a root: the same key and the same file as a render that never heard of metadata.
        const auto plain = render (recipe, s, false), asked = render (recipe, s, true);
        CHECK (asked.key == plain.key);
        CHECK (asked.outputSha256 == plain.outputSha256);
        CHECK (fileBytes (asked.file).find ("smpl") == std::string::npos);
        // With a loop: another key, and the file is the one without, plus the chunk at its end (only the RIFF size differs).
        auto looped = recipe;
        looped.loop = { true, 100, 5000, rc::LoopMode::forward, 0, rc::Curve::linear };
        const auto without = render (looped, s, false), with = render (looped, s, true);
        CHECK (with.key.settingsHash != without.key.settingsHash);
        CHECK (with.key.recipeHash == without.key.recipeHash);
        const auto a = fileBytes (without.file), b = fileBytes (with.file);
        REQUIRE (b.size() == a.size() + 8 + 36 + 24);
        CHECK (b.substr (8, a.size() - 8) == a.substr (8));          // every sample, dither included
        CHECK (b.substr (a.size(), 4) == "smpl");
    }
    // Two different loops, or roots, are two files.
    auto one = recipe, two = recipe;
    one.loop = { true, 100, 5000, rc::LoopMode::forward, 0, rc::Curve::linear };
    two.loop = { true, 100, 5001, rc::LoopMode::forward, 0, rc::Curve::linear };
    CHECK (render (one, {}, true).key.settingsHash != render (two, {}, true).key.settingsHash);
    // convert(): a loop that is not inside the source is refused, not cut.
    c::RenderSettings bad;
    bad.metadata.loop = std::make_pair<std::int64_t, std::int64_t> (0, info.frames + 1);
    const auto refused = renderer.convert (**source, bad, out, go);
    REQUIRE_FALSE (refused.ok());
    CHECK (refused.error().code == "unsupported_settings");
}

TEST_CASE ("integration, SV-ENG-001: a render cached before the change is not served for a sound with a loop; one without a loop still is",
           "[integration][export][app][smpl][cache]")
{
    if (svtest::exp::configuredPython().empty()) SKIP ("python3 was not found when configuring; the independent reader did not run");
    App app (clickSources());
    const auto looped = app.addVirtual (clicks, "Looped", [] (rc::Recipe& r) { loopAt (r, 3000, 9000); });
    const auto plain = app.addVirtual (clicks, "Plain", [] (rc::Recipe& r) { r.level.gainDb = -6; });
    // The store as the earlier build left it: both sounds rendered with the settings it used (no metadata member).
    auto store = [&] (const ex::ItemRef& item)
    {
        auto st = app.lib.db->prepare ("SELECT recipe_id FROM virtual_samples WHERE id = ?1");
        st.bind (1, item.id);
        REQUIRE (st.step());
        const auto recipe = sv::editor::RecipeStore (*app.lib.db).recipe (st.int64 (0));
        REQUIRE (recipe.ok());
        auto source = sv::audio::PcmReader::open (app.lib.root / sv::utf8ToPath (clicks));
        REQUIRE (source.ok());
        sv::render::FileRenderer renderer ({ app.lib.root });
        c::RenderSettings s;
        s.sampleRate = 44100; s.bitDepth = 16; s.channels = 1; s.ditherMode = "tpdf";
        const auto key = renderer.keyFor ((*source)->info(), *recipe, s);
        REQUIRE (key.ok());
        c::CancelToken go;
        const c::PinOwner owner { c::PinOwner::Kind::exportJob, "an earlier build" };
        auto entry = app.service->renderStore().acquire (*key, c::CacheArea::cache, owner, [&] (const fs::path& dir) { return renderer.render (**source, *recipe, s, dir, go); });
        REQUIRE (entry.ok());
        CHECK (svtest::exp::readSmplFully (entry->file, app.lib.tmp.path / "old.txt") == "none");
        app.service->renderStore().releaseOwner (owner);
    };
    store (looped);
    store (plain);
    int renders = -1;
    const auto file = exportOne (app, looped, "Looped", 0, "New", &renders);
    CHECK (renders == 1);                                                           // made again
    CHECK (svtest::exp::readSmplFully (file, app.lib.tmp.path / "new.txt") == "60 SVNR 0 1 0 3000 8999 frames 20000 after data");
    (void) exportOne (app, looped, "Looped", 0, "New again", &renders);
    CHECK (renders == 0);                                                           // and kept from then on
    (void) exportOne (app, plain, "Plain", 0, "Plain", &renders);
    CHECK (renders == 0);                                                           // nothing to write: the earlier render is still right
}

TEST_CASE ("integration, SV-ENG-001: a stored recipe that lacks metadata_out, or its fields, still exports its loop; only an explicit false does not",
           "[integration][export][app][smpl][recipe]")
{
    if (svtest::exp::configuredPython().empty()) SKIP ("python3 was not found when configuring; the independent reader did not run");
    App app (clickSources());
    struct Form { const char* name; std::optional<rc::MetadataOut> metadata; const char* inText; const char* expected; };
    const char* both = "48 0 0 1 0 3000 8999 frames 20000 after data";
    const Form forms[] = {
        { "no metadata", std::nullopt, "", both },
        { "empty metadata", rc::MetadataOut {}, "\"metadata_out\":{}", both },
        { "loop field missing", rc::MetadataOut { true, std::nullopt, std::nullopt }, "\"metadata_out\":{\"write_root_note\":true}", both },
        { "both true", rc::MetadataOut { true, true, false }, "\"write_loop_points\":true", both },
        { "loop false", rc::MetadataOut { std::nullopt, false, std::nullopt }, "\"metadata_out\":{\"write_loop_points\":false}", "48 0 0 0 frames 20000 after data" },
        { "root false", rc::MetadataOut { false, std::nullopt, std::nullopt }, "\"metadata_out\":{\"write_root_note\":false}", "60 SVNR 0 1 0 3000 8999 frames 20000 after data" },
    };
    int n = 0;
    for (const auto& f : forms)
    {
        INFO (f.name);
        const auto item = app.addVirtual (clicks, f.name, [&] (rc::Recipe& r)
        {
            r.pitch.rootNote = rc::Nullable<rc::RootNote>::of ({ 48, rc::RootSource::user });
            loopAt (r, 3000, 9000);
            r.metadataOut = f.metadata;
        });
        auto stored = [&]
        {
            auto st = app.lib.db->prepare ("SELECT r.json, lower(hex(r.hash)) FROM virtual_samples v JOIN recipes r ON r.id = v.recipe_id WHERE v.id = ?1");
            st.bind (1, item.id);
            REQUIRE (st.step());
            return std::pair { st.text (0), st.text (1) };
        };
        const auto before = stored();
        CHECK (before.first.find (f.inText) != std::string::npos);                       // stored as it was made ...
        if (! f.metadata) CHECK (before.first.find ("metadata_out") == std::string::npos);   // ... the absence too
        const auto file = exportOne (app, item, f.name, 0, "Form " + std::to_string (++n));
        CHECK (svtest::exp::readSmplFully (file, app.lib.tmp.path / "smpl.txt") == f.expected);
        CHECK (stored() == before);
    }
}

TEST_CASE ("integration, SV-ENG-001: every way the app writes a rendered file asks for the loop: pack export, its preview, and the editor's Export Audio settings",
           "[integration][export][app][smpl][callers]")
{
    if (svtest::exp::configuredPython().empty()) SKIP ("python3 was not found when configuring; the independent reader did not run");
    App app (clickSources());
    const auto item = app.addVirtual (clicks, "Looped", [] (rc::Recipe& r) { loopAt (r, 3000, 9000); });
    for (const double rate : { 0.0, 48000.0 })
    {
        INFO (rate);
        const std::string expected = rate > 0 ? "60 SVNR 0 1 0 3265 9795 frames 21769 after data" : "60 SVNR 0 1 0 3000 8999 frames 20000 after data";
        ex::ExportScope scope;
        scope.items = { item };
        scope.label = rate > 0 ? "Converted" : "Kept";
        ex::ExportOptions o;
        o.destination = app.out;
        if (rate > 0) { o.settings.audio.mode = ex::AudioTarget::Mode::convert; o.settings.audio.sampleRate = rate; o.settings.audio.bitDepth = 16; }
        auto prepared = app.service->prepare (scope, o);
        REQUIRE (prepared.ok());
        c::CancelToken cancel;
        const auto preview = app.service->preview (*prepared, 0, ex::ExportService::sessionPreviewOwner(), cancel, false);   // ExportService::preview
        REQUIRE (preview.ok());
        CHECK (svtest::exp::readSmplFully (preview->preview.file, app.lib.tmp.path / "preview.txt") == expected);
        const auto bytes = fileBytes (preview->preview.file);
        const auto outcome = app.exportOnWorker (*prepared, cancel);                                                          // ExportService::run
        REQUIRE (outcome.report.state == ex::JobState::completed);
        CHECK (outcome.renders == 0);                                                                                         // the previewed file
        CHECK (fileBytes (outcome.report.target / "Looped.wav") == bytes);
    }

    // The editor's Export Audio (app/gui/EditorAudioExport.cpp on fix-B): the same calls in the same order, on a source in
    // memory. It takes its settings from renderSettingsFor(), which asks.
    auto reader = sv::audio::PcmReader::open (app.lib.root / sv::utf8ToPath (clicks));
    REQUIRE (reader.ok());
    auto pcm = sv::render::readAll (**reader, clickFrames);
    REQUIRE (pcm.ok());
    const sv::render::MemoryPcmSource source (*pcm);
    auto recipe = rc::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", source.info().pcmHash, 44100, 1, clickFrames });
    loopAt (recipe, 3000, 9000);
    ex::PlannedItem planned;
    planned.method = ex::PlannedItem::Method::render;
    planned.info.ref.kind = ex::ItemRef::Kind::virtualSample;
    planned.info.sampleRate = 44100;
    planned.info.channels = 1;
    ex::AudioTarget audio;
    audio.mode = ex::AudioTarget::Mode::convert;
    audio.bitDepth = 24;
    auto settings = ex::renderSettingsFor (ex::outputFormatFor (planned, audio));
    settings.sampleRate = 0;
    settings.channels = 0;
    CHECK (settings.writeRecipeMetadata);
    const auto dir = app.lib.tmp.path / "editor";
    fs::create_directories (dir);
    sv::render::FileRenderer renderer ({ app.lib.root });
    c::CancelToken go;
    const auto made = renderer.render (source, recipe, settings, dir, go);
    REQUIRE (made.ok());
    CHECK_FALSE (made->metadataNotWritten);
    CHECK (svtest::exp::readSmplFully (made->file, app.lib.tmp.path / "editor.txt") == "60 SVNR 0 1 0 3000 8999 frames 20000 after data");
}


// ---- SV-ENG-002: an unedited sample that is only converted keeps what its own file states ----------------------
namespace {

struct RawLoop { std::uint32_t type, first, last, times = 0; };

/** A smpl chunk written out here, number by number, as another program would have left it in a sample. */
std::string rawSmpl (std::uint32_t note, const std::vector<RawLoop>& loops, std::uint32_t product = 0, std::uint32_t fraction = 0)
{
    std::string b = "smpl";
    put32 (b, (std::uint32_t) (36 + 24 * loops.size()));
    for (const std::uint32_t v : { 0u, product, 22676u, note, fraction, 0u, 0u, (std::uint32_t) loops.size(), 0u }) put32 (b, v);
    std::uint32_t id = 0;
    for (const auto& l : loops) for (const std::uint32_t v : { id++, l.type, l.first, l.last, 0u, l.times }) put32 (b, v);
    return b;
}
constexpr std::uint32_t svnr = 'S' | 'V' << 8 | 'N' << 16 | (std::uint32_t) 'R' << 24;

std::vector<float> clickAudio()
{
    std::vector<float> x ((std::size_t) clickFrames, 0.0f);
    for (int i = 0; i < clickFrames; ++i) x[(std::size_t) i] = 0.01f * std::sin (0.02f * (float) i);
    x[loopFirst] = 0.5f;
    x[loopLast] = 0.25f;
    return x;
}

SourceSpec clickFile (const char* rel, int rate, int bits, std::string chunk)
{
    WavOptions o;
    o.bits = bits;
    return { rel, clickAudio(), rate, 1, o, std::move (chunk) };
}

ex::ExportOutcome exportTo (App& app, const std::vector<ex::ItemRef>& items, double rate, int bits, const std::string& label)
{
    ex::ExportScope scope;
    scope.items = items;
    scope.label = label;
    ex::ExportOptions o;
    o.destination = app.out;
    o.settings.audio.mode = ex::AudioTarget::Mode::convert;
    o.settings.audio.sampleRate = rate;
    o.settings.audio.bitDepth = bits;
    auto prepared = app.service->prepare (scope, o);
    REQUIRE (prepared.ok());
    INFO (blockers (*prepared));
    REQUIRE (prepared->canExport());
    c::CancelToken cancel;
    return app.exportOnWorker (*prepared, cancel);
}

} // namespace

TEST_CASE ("integration, SV-ENG-002: a sample that is only converted keeps the loop and note its own file states, mapped to the new rate; "
           "what is left out is said in the report", "[integration][export][app][smpl][source]")
{
    if (svtest::exp::configuredPython().empty()) SKIP ("python3 was not found when configuring; the independent reader did not run");
    const std::string two = "The original has 2 loops; only the first was written.";
    const std::string twoBad = "The original has 2 loops; none was written: the first lies outside its audio.";
    const std::string outside = "The original's loop lies outside its audio, so it was not written.";
    struct Row { const char* file; std::string chunk, at48, at16; std::string note; };
    // By hand: 160/147 gives 3000 -> 3265.31, 9000 -> 9795.92, 20000 -> 21768.71 (last frame included: 9795).
    const std::string f48 = " frames 21769 after data", f16 = " frames 20000 after data";
    const std::vector<Row> rows = {
        { "Forward.wav", rawSmpl (48, { { 0, 3000, 8999 } }), "48 0 0 1 0 3265 9795" + f48, "48 0 0 1 0 3000 8999" + f16, "" },
        { "Alternating.wav", rawSmpl (60, { { 1, 3000, 8999 } }), "60 0 0 1 1 3265 9795" + f48, "60 0 0 1 1 3000 8999" + f16, "" },
        { "Backward.wav", rawSmpl (48, { { 2, 3000, 8999 } }), "48 0 0 1 2 3265 9795" + f48, "48 0 0 1 2 3000 8999" + f16, "" },
        { "Whole.wav", rawSmpl (48, { { 0, 0, 19999 } }), "48 0 0 1 0 0 21768" + f48, "48 0 0 1 0 0 19999" + f16, "" },
        { "Three times.wav", rawSmpl (48, { { 0, 3000, 8999, 3 } }), "48 0 0 1 0 3265 9795 times 3" + f48, "48 0 0 1 0 3000 8999 times 3" + f16, "" },
        { "Two loops.wav", rawSmpl (48, { { 0, 3000, 8999 }, { 1, 10, 20 } }), "48 0 0 1 0 3265 9795" + f48, "48 0 0 1 0 3000 8999" + f16, two },
        { "Loop past the end.wav", rawSmpl (48, { { 0, 3000, 20000 } }), "48 0 0 0" + f48, "48 0 0 0" + f16, outside },
        { "Loop backwards in time.wav", rawSmpl (48, { { 0, 8999, 3000 } }), "48 0 0 0" + f48, "48 0 0 0" + f16, outside },
        { "Two, first bad.wav", rawSmpl (48, { { 0, 3000, 90000 }, { 0, 10, 20 } }), "48 0 0 0" + f48, "48 0 0 0" + f16, twoBad },
        { "Root only.wav", rawSmpl (52, {}, 0, 0x80000000u), "52 0 2147483648 0" + f48, "52 0 2147483648 0" + f16, "" },
        { "Note zero.wav", rawSmpl (0, { { 0, 3000, 8999 } }), "0 0 0 1 0 3265 9795" + f48, "0 0 0 1 0 3000 8999" + f16, "" },
        { "Marked.wav", rawSmpl (60, { { 0, 3000, 8999 } }, svnr), "60 SVNR 0 1 0 3265 9795" + f48, "60 SVNR 0 1 0 3000 8999" + f16, "" },   // loop only
        { "Marked, bad loop.wav", rawSmpl (60, { { 0, 3000, 20000 } }, svnr), "none", "none", outside },
        { "Plain C3.wav", "", "none", "none", "" },                                    // a note in the name is not in the file: nothing is written
    };
    std::vector<SourceSpec> sources;
    for (const auto& r : rows) sources.push_back (clickFile (r.file, 44100, 24, r.chunk));
    App app (sources);
    std::vector<ex::ItemRef> items;
    for (const auto& r : rows) items.push_back (app.sample (r.file));
    for (const bool to48 : { true, false })
    {
        INFO ((to48 ? "44.1 to 48 kHz, 24 to 16 bit" : "24 to 16 bit"));
        const auto outcome = exportTo (app, items, to48 ? 48000 : 44100, 16, to48 ? "At 48" : "At 16 bit");
        INFO (verifyText (outcome.verify));
        REQUIRE (outcome.report.state == ex::JobState::completed);
        CHECK (outcome.verify.passed());
        const auto manifest = sv::json::parse (outcome.report.manifestJson);
        REQUIRE (manifest.has_value());
        std::map<std::string, std::string> inManifest, inReport;
        for (const auto& i : (*manifest)["issues"].items())
            if (i["code"].asString() == ex::loopLeftOutIssueCode)
                inManifest[(*manifest)["items"].items()[(std::size_t) i["item"].asNumber()]["path"].asString()] += i["detail"].asString();
        const auto report = sv::json::parse (app.lib.db->scalarText ("SELECT report_json FROM export_jobs ORDER BY id DESC LIMIT 1"));
        REQUIRE (report.has_value());
        for (const auto& n : (*report)["file_notes"].items()) inReport[n["path"].asString()] += n["note"].asString();
        std::size_t noted = 0;
        for (std::size_t i = 0; i < rows.size(); ++i)
        {
            const auto& r = rows[i];
            INFO (r.file);
            const auto file = outcome.report.target / sv::utf8ToPath (r.file);
            REQUIRE (fs::exists (file));
            CHECK (svtest::exp::readSmplFully (file, app.lib.tmp.path / "smpl.txt") == (to48 ? r.at48 : r.at16));
            CHECK (inManifest[r.file] == r.note);
            CHECK (inReport[r.file] == r.note);
            CHECK (outcome.report.items[i].notes == (r.note.empty() ? std::vector<std::string>() : std::vector<std::string> { r.note }));
            noted += r.note.empty() ? 0 : 1;
            const auto x = samplesOf (file);                                          // the clicks: where the numbers say
            const std::size_t first = to48 ? 3265 : 3000, last = to48 ? 9795 : 8999;
            std::size_t a = 0, b = 5000;
            for (std::size_t k = 0; k < 5000; ++k) if (std::fabs (x[k]) > std::fabs (x[a])) a = k;
            for (std::size_t k = 5000; k < x.size(); ++k) if (std::fabs (x[k]) > std::fabs (x[b])) b = k;
            CHECK (std::max (a, first) - std::min (a, first) <= 1);
            CHECK (std::max (b, last) - std::min (b, last) <= 1);
        }
        CHECK (noted == 5);
        const int rc = validate (outcome.report.target);
        CHECK (rc == 0);
    }
    // An edited sound states its recipe, not its source's loop (SV-ENG-001). Its root note is the one established in the source's own
    // file (D-59, ADR-0037), here not moved by the edit; before, an edit stated no note.
    const auto edited = app.addVirtual ("Forward.wav", "Edited", [] (rc::Recipe& r) { r.level.gainDb = -6; });
    const auto o = exportTo (app, { edited }, 48000, 16, "Edited");
    CHECK (svtest::exp::readSmplFully (o.report.target / "Edited.wav", app.lib.tmp.path / "smpl.txt") == "48 0 0 0" + f48);
    CHECK (hashTree (app.lib.root) == app.lib.sourcesBefore);
}

TEST_CASE ("integration, SV-ENG-002: other rates; a copied file is untouched; the audio is the same with and without the chunk; an old cached "
           "conversion is not served", "[integration][export][app][smpl][source][cache]")
{
    if (svtest::exp::configuredPython().empty()) SKIP ("python3 was not found when configuring; the independent reader did not run");
    const auto loop = rawSmpl (48, { { 0, 3000, 8999 }, { 0, 1, 2 } });
    App app ({ clickFile ("Low 22k05.wav", 22050, 16, loop), clickFile ("High 96k.wav", 96000, 24, loop), clickFile ("CD.wav", 44100, 16, loop),
               clickFile ("With.wav", 44100, 24, loop), clickFile ("Without.wav", 44100, 24, "") });
    const auto smplOf = [&] (const fs::path& f) { return svtest::exp::readSmplFully (f, app.lib.tmp.path / "smpl.txt"); };

    SECTION ("22.05 to 44.1 kHz doubles the frames, 96 to 48 kHz halves them")
    {
        const auto up = exportTo (app, { app.sample ("Low 22k05.wav") }, 44100, 16, "Up");
        CHECK (smplOf (up.report.target / "Low 22k05.wav") == "48 0 0 1 0 6000 17999 frames 40000 after data");
        const auto down = exportTo (app, { app.sample ("High 96k.wav") }, 48000, 16, "Down");
        CHECK (smplOf (down.report.target / "High 96k.wav") == "48 0 0 1 0 1500 4499 frames 10000 after data");
    }
    SECTION ("to 22.05 kHz: the converter does not offer it: refused before the export (D-59), and by the renderer for a caller that skips the check")
    {
        ex::ExportScope scope;
        scope.items = { app.sample ("With.wav") };
        scope.label = "Low";
        ex::ExportOptions opts;
        opts.destination = app.out;
        opts.settings.audio.mode = ex::AudioTarget::Mode::convert;
        opts.settings.audio.sampleRate = 22050;
        opts.settings.audio.bitDepth = 16;
        auto p = app.service->prepare (scope, opts);
        REQUIRE (p.ok());
        CHECK_FALSE (p->canExport());
        REQUIRE (p->blockers.size() == 1);
        CHECK (p->blockers[0] == "'With': it is 44.1 kHz and cannot be converted to 22.05 kHz; choose 44.1, 48 or 96 kHz, or keep its sample rate");
        p->blockers.clear();                                        // a caller that skips the check
        p->plan.issues.clear();
        c::CancelToken cancel;
        const auto o = app.exportOnWorker (*p, cancel);
        CHECK (o.report.state == ex::JobState::failed);
        REQUIRE (o.report.items.size() == 1);
        CHECK (o.report.items[0].code == "unsupported_settings");
        CHECK (o.report.items[0].notes.empty());
    }
    SECTION ("a file that already fits is copied byte for byte, both loops with it, and there is nothing to say")
    {
        const auto o = exportTo (app, { app.sample ("CD.wav") }, 44100, 16, "Copy");
        REQUIRE (o.report.state == ex::JobState::completed);
        CHECK (o.renders == 0);
        CHECK (fileBytes (o.report.target / "CD.wav") == fileBytes (app.lib.root / "CD.wav"));
        CHECK (o.report.items[0].notes.empty());
    }
    SECTION ("24 to 16 bit with dither: the same audio, sample for sample; the earlier build's conversion serves only the file without a chunk")
    {
        // The store as the earlier build left it: this audio converted with settings that carry no metadata.
        auto source = sv::audio::PcmReader::open (app.lib.root / "With.wav");
        REQUIRE (source.ok());
        sv::render::FileRenderer renderer ({ app.lib.root });
        c::RenderSettings s;
        s.sampleRate = 44100; s.bitDepth = 16; s.channels = 1; s.ditherMode = "tpdf";
        const auto key = renderer.conversionKeyFor ((*source)->info(), s);
        REQUIRE (key.ok());
        c::CancelToken go;
        const c::PinOwner owner { c::PinOwner::Kind::exportJob, "an earlier build" };
        auto old = app.service->renderStore().acquire (*key, c::CacheArea::cache, owner, [&] (const fs::path& dir) { return renderer.convert (**source, s, dir, go); });
        REQUIRE (old.ok());
        CHECK (smplOf (old->file) == "none");                                         // the defect
        app.service->renderStore().releaseOwner (owner);

        const auto o = exportTo (app, { app.sample ("With.wav"), app.sample ("Without.wav") }, 44100, 16, "Dithered");
        REQUIRE (o.report.state == ex::JobState::completed);
        CHECK (o.renders == 1);                                                       // With.wav; Without.wav has the earlier key
        const auto with = fileBytes (o.report.target / "With.wav"), without = fileBytes (o.report.target / "Without.wav");
        CHECK (smplOf (o.report.target / "With.wav") == "48 0 0 1 0 3000 8999 frames 20000 after data");
        CHECK (smplOf (o.report.target / "Without.wav") == "none");
        REQUIRE (with.size() == without.size() + 8 + 36 + 24);
        CHECK (with.substr (8, without.size() - 8) == without.substr (8));
        CHECK (o.report.items[0].notes.size() == 1);
        const auto again = exportTo (app, { app.sample ("With.wav") }, 44100, 16, "Again");
        CHECK (again.renders == 0);                                                   // cached now ...
        CHECK (again.report.items[0].notes.size() == 1);                              // ... and still said
    }
    CHECK (hashTree (app.lib.root) == app.lib.sourcesBefore);
}

// ---- D-59, sections 5.6 and 6: mixed packs, what cannot be rendered is said before the export --------------------

namespace {
bool anyBlocker (const ex::PreparedExport& p, const std::string& name, const std::string& what)
{
    return std::any_of (p.blockers.begin(), p.blockers.end(), [&] (const std::string& b) { return b.find (name) != std::string::npos && b.find (what) != std::string::npos; });
}
bool emptyFolder (const fs::path& p) { return fs::directory_iterator (p) == fs::directory_iterator(); }
} // namespace

TEST_CASE ("integration, D-59 mixed pack: one source as the original and as two variations: names, length, pitch, crop, effect, loop and root in the files",
           "[integration][export][app][mixed]")
{
    if (svtest::exp::configuredPython().empty()) SKIP ("python3 was not found when configuring; the independent reader did not run");
    App app (clickSources());
    // The recipe of the owner's scenario: cropped to its first half, an octave up, with a loop and a root note.
    const auto cropped = app.addVirtual (clicks, "Break, two bars", [] (rc::Recipe& r)
    {
        r.region.endFrame = 10000;
        r.pitch.transposeSemitones = 12;
        r.pitch.rootNote = rc::Nullable<rc::RootNote>::of ({ 50, rc::RootSource::user });
        loopAt (r, 3000, 9000);
    });
    // A second-order low-pass: its gain at 0 Hz is 1, so a click keeps its sum and loses its peak.
    const auto dark = app.addVirtual (clicks, "Break, dark", [] (rc::Recipe& r)
    {
        rc::Effect e;
        e.id = "0f5b0c8e-1d0b-4b4e-9a53-1b7d2c3e4f50";
        e.algorithm = "tg.eq.biquad/1";
        e.params = rc::EqParams { std::nullopt, { { rc::EqBandKind::lowpass, 1000, 0, 0.7071 } } };
        r.effects = { e };
    });
    ex::ExportScope scope;
    scope.items = { app.sample (clicks), cropped, dark };
    scope.label = "Mixed";
    ex::ExportOptions o;
    o.destination = app.out;
    const bool convert = GENERATE (false, true);
    INFO ((convert ? "converted to 48 kHz" : "kept as recorded"));
    if (convert)
    {
        o.settings.audio.mode = ex::AudioTarget::Mode::convert;
        o.settings.audio.sampleRate = 48000;
        o.settings.audio.bitDepth = 16;
    }
    const auto prepared = app.service->prepare (scope, o);
    REQUIRE (prepared.ok());
    INFO (blockers (*prepared));
    REQUIRE (prepared->canExport());
    CHECK (prepared->copies == (convert ? 0u : 1u));
    CHECK (prepared->conversions == (convert ? 1u : 0u));
    CHECK (prepared->renders == 2);
    c::CancelToken cancel;
    const auto outcome = app.exportOnWorker (*prepared, cancel);
    INFO (verifyText (outcome.verify));
    REQUIRE (outcome.report.state == ex::JobState::completed);
    CHECK (outcome.verify.passed());
    const auto dir = outcome.report.target;
    const auto original = dir / "Clicks 44k1 16 mono.wav", first = dir / "Break, two bars.wav", second = dir / "Break, dark.wav";
    const auto smpl = [&] (const fs::path& f) { return svtest::exp::readSmplFully (f, app.lib.tmp.path / "smpl.txt"); };
    if (! convert) CHECK (fileBytes (original) == fileBytes (app.lib.root / sv::utf8ToPath (clicks)));
    else CHECK (samplesOf (original).size() == 21769);            // 20000 x 160/147 = 21768.71
    // 10000 frames an octave up are 5000; the loop [3000, 9000) is [1500, 4500); the root 50 sounds as 62.
    // At 48 kHz, x 160/147: 5442.18, 1632.65 and 4897.96.
    CHECK (smpl (first) == (convert ? "62 0 0 1 0 1633 4897 frames 5442 after data" : "62 0 0 1 0 1500 4499 frames 5000 after data"));
    CHECK (smpl (second) == "none");
    const auto x = samplesOf (second);
    CHECK (x.size() == (convert ? 21769u : 20000u));
    const std::size_t middle = convert ? 6500 : 6000;              // between the clicks at 3000 and 8999
    double sum = 0, peak = 0;
    for (std::size_t i = 0; i < middle; ++i) { sum += x[i]; peak = std::max (peak, (double) std::abs (x[i])); }
    // The click's 0.5 is one frame of 1/44100 s; at 48 kHz the same area is spread over 160/147 as many frames.
    CHECK (std::abs (sum - 0.5 * (convert ? 160.0 / 147.0 : 1.0)) < 0.01);
    CHECK (peak < 0.1);                                             // not the unprocessed click (0.5)
    // The manifest tells the original from the variations.
    const auto manifest = sv::json::parse (fileBytes (dir / "sonic-vault-manifest.json"));
    REQUIRE (manifest.has_value());
    std::vector<std::string> kinds;
    for (const auto& i : (*manifest)["items"].items()) kinds.push_back (i["kind"].asString() + "/" + i["method"].asString());
    REQUIRE (kinds.size() == 3);
    CHECK (kinds[0] != kinds[1]);
    CHECK (kinds[1] == kinds[2]);
    CHECK (validate (dir) == 0);
    CHECK (hashTree (app.lib.root) == app.lib.sourcesBefore);
}

TEST_CASE ("integration, D-59: a variation that cannot be rendered, or whose source is gone or was replaced, is named by the check before the export",
           "[integration][export][app][mixed][refused]")
{
    App app (clickSources());
    ex::ExportScope scope;
    scope.label = "Refused";
    ex::ExportOptions o;
    o.destination = app.out;
    const auto fine = app.addVirtual (clicks, "Fine", [] (rc::Recipe& r) { r.level.gainDb = -6; });
    const auto source = app.lib.root / sv::utf8ToPath (clicks);

    SECTION ("two stages this renderer does not have: each is named, with the variation's name; nothing is written")
    {
        const auto keepsLength = app.addVirtual (clicks, "Keeps its length", [] (rc::Recipe& r)
        {
            r.pitch.transposeSemitones = 3;
            r.pitch.mode = rc::PitchMode::shift;
            r.region.dcRemove = true;
        });
        scope.items = { app.sample (clicks), fine, keepsLength };
        const auto p = app.service->prepare (scope, o);
        REQUIRE (p.ok());
        INFO (blockers (*p));
        CHECK_FALSE (p->canExport());
        CHECK (anyBlocker (*p, "Keeps its length", "pitch shift"));
        CHECK (anyBlocker (*p, "Keeps its length", "DC removal"));
        CHECK_FALSE (anyBlocker (*p, "Fine", ""));
        std::size_t rows = 0;
        for (const auto& i : p->plan.issues) if (i.item && *i.item == 2 && i.severity == ex::PlanIssue::Severity::error) ++rows;
        CHECK (rows == 2);                                          // rows of the item, for a window to show
        ex::ExportProgress progress;
        c::CancelToken cancel;
        CHECK_FALSE (app.service->run (*p, cancel, progress).ok());
    }
    SECTION ("the source is gone")
    {
        fs::remove (source);
        app.lib.sourcesBefore = hashTree (app.lib.root);
        scope.items = { fine };
        const auto p = app.service->prepare (scope, o);
        REQUIRE (p.ok());
        INFO (blockers (*p));
        CHECK_FALSE (p->canExport());
        CHECK (anyBlocker (*p, "Fine", "source"));
    }
    SECTION ("the source was replaced by other audio of the same length and scanned again")
    {
        writeWav (source, sine (440, 0.5, 20000.0 / 44100, 44100), 44100, 1, WavOptions {});
        fs::last_write_time (source, fs::last_write_time (source) + std::chrono::seconds (5));
        app.lib.sourcesBefore = hashTree (app.lib.root);
        { sv::library::Scanner s (app.lib.dbFile, {}); s.start(); s.wait(); }
        scope.items = { app.sample (clicks), fine };
        const auto p = app.service->prepare (scope, o);
        REQUIRE (p.ok());
        INFO (blockers (*p));
        CHECK_FALSE (p->canExport());
        CHECK (anyBlocker (*p, "Fine", "made on another version of \"Clicks 44k1 16 mono.wav\""));
    }
    CHECK (emptyFolder (app.out));
}

TEST_CASE ("integration, D-59 pack name: the name shown while it is typed: what it becomes on each target, and when it is refused", "[integration][export][app][packname]")
{
    const auto apfs = ex::NameRules::forFs (ex::TargetFs::apfs), exfat = ex::NameRules::forFs (ex::TargetFs::exfat);
    auto ascii = exfat;
    ascii.charset = ex::Charset::ascii;
    const auto folder = ex::TargetKind::folder, zip = ex::TargetKind::zip;
    auto name = [] (const std::string& typed, const ex::NameRules& r, ex::TargetKind k) { const auto c = ex::checkPackName (typed, r, k); CHECK (c.typed == typed); return c.outputName; };
    CHECK (name ("Twisted Genetics Jungle Vol 01", apfs, zip) == "Twisted Genetics Jungle Vol 01.zip");     // the owner's example
    CHECK (name ("Twisted Genetics Jungle Vol 01", apfs, folder) == "Twisted Genetics Jungle Vol 01");
    CHECK (ex::checkPackName ("Jungle Vol 01", apfs, zip).notes.empty());
    CHECK (name ("Jungle: 90/91?", apfs, folder) == "Jungle_ 90_91?");
    CHECK (name ("Jungle: 90/91?", exfat, folder) == "Jungle_ 90_91_");
    CHECK_FALSE (ex::checkPackName ("Jungle: 90/91?", exfat, folder).notes.empty());
    CHECK (name ("Vol. 1...", exfat, zip) == "Vol. 1.zip");
    CHECK (name ("CON", exfat, folder) == "CON_");
    CHECK (name ("untitled", apfs, folder) == "untitled");           // a name like any other when it is typed
    CHECK (name ("___", apfs, folder) == "___");
    // Longer than the target allows: shortened, with room for ".zip" in both kinds, and said.
    const auto longest = ex::checkPackName (std::string (300, 'a'), apfs, zip);
    CHECK (longest.outputName == std::string (251, 'a') + ".zip");
    REQUIRE (longest.notes.size() == 1);
    CHECK (longest.notes[0].find ("shortened") != std::string::npos);

    for (const char* impossible : { "", "   ", "\t\n", "///", "...", ". .", "\x01\x02" })
    {
        INFO ("typed: '" << impossible << "'");
        const auto c = ex::checkPackName (impossible, apfs, zip);
        CHECK_FALSE (c.ok());
        CHECK_FALSE (c.problem.empty());
        CHECK (c.outputName.empty());
    }
    CHECK_FALSE (ex::checkPackName ("\xE3\x82\xB8\xE3\x83\xA3", ascii, zip).ok());        // Japanese, on a target with ASCII names only
    CHECK (ex::checkPackName ("\xE3\x82\xB8\xE3\x83\xA3", apfs, zip).ok());
    auto tiny = apfs;
    tiny.maxNameChars = 4;
    CHECK_FALSE (ex::checkPackName ("Jungle", tiny, zip).ok());
}

TEST_CASE ("integration, D-59 pack name: the typed name names the folder and the ZIP, is in the manifest as typed, and never replaces a pack or changes a sample's name",
           "[integration][export][app][packname]")
{
    App app;
    ex::ExportScope scope;
    scope.items = { app.sample ("Drums/Kick 44k1 16 mono.wav"), app.addVirtual ("Drums/Kick 44k1 16 mono.wav", "Kick quieter", [] (rc::Recipe& r) { r.level.gainDb = -6; }) };
    scope.label = "2 samples";
    ex::ExportOptions o;
    o.destination = app.out;
    o.kind = GENERATE (ex::TargetKind::folder, ex::TargetKind::zip);
    const bool zip = o.kind == ex::TargetKind::zip;
    const std::string typed = "Jungle: Vol 01/02";                  // two characters a file name cannot hold
    o.packName = typed;
    const std::string shown = ex::checkPackName (typed, o.settings.rules, o.kind).outputName;
    CHECK (shown == (zip ? "Jungle_ Vol 01_02.zip" : "Jungle_ Vol 01_02"));

    SECTION ("written under the name that was shown; the same name again is refused until the replacement is confirmed")
    {
        const auto p = app.service->prepare (scope, o);
        REQUIRE (p.ok());
        INFO (blockers (*p));
        REQUIRE (p->canExport());
        CHECK (sv::pathToUtf8 (p->preflight.target.filename()) == shown);
        CHECK (emptyFolder (app.out));                              // shown and checked: nothing written yet
        c::CancelToken cancel;
        const auto outcome = app.exportOnWorker (*p, cancel);
        INFO (verifyText (outcome.verify));
        REQUIRE (outcome.report.state == ex::JobState::completed);
        CHECK (outcome.verify.passed());
        CHECK (sv::pathToUtf8 (outcome.report.target.filename()) == shown);
        const auto manifest = ex::buildManifest (p->plan, outcome.report.items, {}, {});
        const auto m = sv::json::parse (manifest);
        REQUIRE (m.has_value());
        CHECK ((*m)["pack"]["name"].asString() == typed);
        CHECK ((*m)["root"].asString() == "Jungle_ Vol 01_02");
        if (! zip)
        {
            const auto written = sv::json::parse (fileBytes (outcome.report.target / "sonic-vault-manifest.json"));
            REQUIRE (written.has_value());
            CHECK ((*written)["pack"]["name"].asString() == typed);
        }
        CHECK (p->plan.items[0].fileName == "Kick 44k1 16 mono.wav");
        CHECK (p->plan.items[1].fileName == "Kick quieter.wav");
        if (const int rc = validate (outcome.report.target); rc != -1) CHECK (rc == 0);
        const auto before = hashTree (app.out);
        const auto again = app.service->prepare (scope, o);
        REQUIRE (again.ok());
        CHECK_FALSE (again->canExport());
        CHECK (again->preflight.status.code == ex::errc::destinationExists);
        CHECK (hashTree (app.out) == before);
    }
    SECTION ("cancelled before the start: nothing is left, not even a folder of that name")
    {
        const auto p = app.service->prepare (scope, o);
        REQUIRE (p.ok());
        REQUIRE (p->canExport());
        c::CancelToken cancel;
        CHECK (app.exportOnWorker (*p, cancel, true).report.state == ex::JobState::cancelled);
        CHECK (emptyFolder (app.out));
    }
    SECTION ("an empty or impossible name is refused with the reason, never replaced by another name")
    {
        for (const char* bad : { "", "  ", "///" })
        {
            INFO ("typed: '" << bad << "'");
            o.packName = bad;
            const auto p = app.service->prepare (scope, o);
            REQUIRE (p.ok());
            CHECK_FALSE (p->canExport());
            CHECK (p->blockers.front() == ex::checkPackName (bad, o.settings.rules, o.kind).problem);
            ex::ExportProgress progress;
            c::CancelToken cancel;
            CHECK_FALSE (app.service->run (*p, cancel, progress).ok());
        }
        CHECK (emptyFolder (app.out));
    }
    CHECK (hashTree (app.lib.root) == app.lib.sourcesBefore);
}

TEST_CASE ("integration, D-59 pack name: the field starts with the pack project's, collection's or folder's name, else empty", "[integration][export][app][packname]")
{
    App app;
    sv::virt::Organiser organiser (*app.lib.db);
    sv::virt::NewNode n;
    n.kind = ex::NodeKind::packProject;
    n.name = "Night Drive: Breaks";
    const auto project = organiser.create (n);
    REQUIRE (project.ok());
    n.kind = ex::NodeKind::collection;
    n.name = "Rollers";
    n.parent = *project;
    const auto collection = organiser.create (n);
    REQUIRE (collection.ok());
    auto suggested = [&] (const ex::ExportScope& s) { const auto r = app.service->suggestedPackName (s); REQUIRE (r.ok()); return *r; };
    ex::ExportScope node;
    node.kind = ex::ExportScope::Kind::node;
    node.node = *project;
    CHECK (suggested (node) == "Night Drive: Breaks");              // as it is named, not as a file name
    node.node = *collection;
    CHECK (suggested (node) == "Rollers");
    ex::ExportScope folder;
    folder.kind = ex::ExportScope::Kind::libraryFolder;
    folder.libraryId = app.lib.libraryId;
    CHECK (suggested (folder) == "Integration Samples");
    {   // the folder's own subfolders are folders of the pack (the generic profile's layout, as before D-59)
        ex::ExportOptions o;
        o.destination = app.out;
        const auto p = app.service->prepare (folder, o);
        REQUIRE (p.ok());
        std::set<std::string> paths;
        for (const auto& i : p->plan.items) paths.insert (i.relativePath);
        CHECK (paths == std::set<std::string> { "Breaks/Amen 32k 16 mono.wav", "Drums/Kick 44k1 16 mono.wav", "Drums/Snare 48k 24 mono.wav", "Tones/Pad 96k 24 stereo.wav" });
    }
    folder.relPath = "Drums/";
    CHECK (suggested (folder) == "Drums");
    ex::ExportScope items;
    items.items = { app.sample ("Drums/Kick 44k1 16 mono.wav") };
    items.label = "1 sample";
    CHECK (suggested (items).empty());                              // a count is not a name: the person is asked
    items.node = *collection;                                       // picked in a collection
    CHECK (suggested (items) == "Rollers");
    items.node = {};
    items.libraryId = app.lib.libraryId;
    items.relPath = "Tones";
    CHECK (suggested (items) == "Tones");
    ex::ExportScope gone;
    gone.kind = ex::ExportScope::Kind::node;
    gone.node = { 9999 };
    CHECK_FALSE (app.service->suggestedPackName (gone).ok());
}

TEST_CASE ("integration, D-59: what the converter does not take is said before the export, with what would work; the same files are copied when every file is kept",
           "[integration][export][app][refused][formats]")
{
    WavOptions b8;  b8.bits = 8;
    // Old sampler sounds: 22.05 kHz and 8 bits are common; 4 kHz is outside what the converter takes.
    App app ({ { "Low 22k05.wav", sine (110, 0.5, 0.3, 22050), 22050, 1, WavOptions {} }, { "Old 8 bit.wav", sine (110, 0.5, 0.3, 22050), 22050, 1, b8 },
               { "Very low.wav", sine (110, 0.5, 0.5, 4000), 4000, 1, WavOptions {} }, { "CD.wav", sine (110, 0.5, 0.3, 44100), 44100, 1, WavOptions {} } });
    ex::ExportScope scope;
    scope.items = { app.sample ("Low 22k05.wav"), app.sample ("Old 8 bit.wav"), app.sample ("Very low.wav"), app.sample ("CD.wav") };
    scope.label = "Old";
    ex::ExportOptions o;
    o.destination = app.out;
    auto prepared = [&] (double rate, int bits)
    {
        o.settings.audio.mode = ex::AudioTarget::Mode::convert;
        o.settings.audio.sampleRate = rate;
        o.settings.audio.bitDepth = bits;
        auto p = app.service->prepare (scope, o);
        REQUIRE (p.ok());
        return std::move (*p);
    };
    SECTION ("kept exactly as they are: every one is copied byte for byte")
    {
        const auto p = app.service->prepare (scope, o);
        REQUIRE (p.ok());
        INFO (blockers (*p));
        REQUIRE (p->canExport());
        CHECK (p->copies == 4);
        c::CancelToken cancel;
        const auto outcome = app.exportOnWorker (*p, cancel);
        REQUIRE (outcome.report.state == ex::JobState::completed);
        for (const char* f : { "Low 22k05.wav", "Old 8 bit.wav", "Very low.wav", "CD.wav" }) CHECK (fileBytes (outcome.report.target / f) == fileBytes (app.lib.root / f));
    }
    SECTION ("to 44.1 kHz, 16 bit: 22.05 kHz and 8 bits are converted; only the 4 kHz file is refused")
    {
        const auto p = prepared (44100, 16);
        REQUIRE (p.blockers.size() == 1);
        CHECK (p.blockers[0] == "'Very low': it is 4 kHz, and only files of 8 to 192 kHz can be converted to another rate; keep its sample rate, or keep every file exactly as it is");
        scope.items.erase (scope.items.begin() + 2);
        const auto rest = prepared (44100, 16);
        INFO (blockers (rest));
        REQUIRE (rest.canExport());
        c::CancelToken cancel;
        const auto outcome = app.exportOnWorker (rest, cancel);
        CHECK (outcome.report.state == ex::JobState::completed);    // the check and the converter agree
        CHECK (outcome.verify.passed());
    }
    SECTION ("another rate at the file's own word length (the M8 profile): 8 bits are written as 16, and it is said")
    {
        scope.items = { app.sample ("Old 8 bit.wav"), app.sample ("Low 22k05.wav") };
        const auto p = prepared (44100, 0);
        INFO (blockers (p));
        REQUIRE (p.canExport());
        CHECK (ex::methodText (p.plan.items[0], p.plan.settings.audio) == "converted 22.05 \xE2\x86\x92 44.1 kHz, 8-bit source, written as 16-bit, TPDF dither");
        CHECK (ex::methodText (p.plan.items[1], p.plan.settings.audio) == "converted 22.05 \xE2\x86\x92 44.1 kHz, TPDF dither");
    }
}

namespace {
/** `x` (mono) as an IMA ADPCM WAV (format 0x11), 256-byte blocks of 505 frames: a source without a word length. */
void writeImaAdpcm (const fs::path& file, const std::vector<float>& x, int rate)
{
    static const int steps[89] = { 7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209,
        230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428,
        4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767 };
    static const int change[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };
    std::string data;
    int index = 0;
    const std::size_t blocks = x.size() / 505;
    for (std::size_t b = 0; b < blocks; ++b)
    {
        const float* f = x.data() + b * 505;
        int at = (int) std::lround (f[0] * 32767);
        put16 (data, (std::uint16_t) (std::int16_t) at);
        data += (char) index; data += '\0';
        int low = 0;
        for (int i = 1; i < 505; ++i)
        {
            const int want = (int) std::lround (f[i] * 32767);
            int step = steps[index], diff = want - at, code = 0, made = step >> 3;
            if (diff < 0) { code = 8; diff = -diff; }
            for (int bit = 4; bit; bit >>= 1, step >>= 1) if (diff >= step) { code |= bit; diff -= step; made += step; }
            at = std::clamp (at + ((code & 8) ? -made : made), -32768, 32767);
            index = std::clamp (index + change[code & 7], 0, 88);
            if (i % 2) low = code; else data += (char) (low | (code << 4));
        }
    }
    std::string w = "RIFF";
    put32 (w, (std::uint32_t) (4 + 8 + 20 + 12 + 8 + data.size())); w += "WAVEfmt "; put32 (w, 20); put16 (w, 0x11); put16 (w, 1); put32 (w, (std::uint32_t) rate);
    put32 (w, (std::uint32_t) (rate * 256 / 505)); put16 (w, 256); put16 (w, 4); put16 (w, 2); put16 (w, 505);
    w += "fact"; put32 (w, 4); put32 (w, (std::uint32_t) (blocks * 505)); w += "data"; put32 (w, (std::uint32_t) data.size()); w += data;
    std::ofstream (file, std::ios::binary).write (w.data(), (std::streamsize) w.size());
}
} // namespace

TEST_CASE ("integration, D-59: variations of 8-bit, MP3, OGG and ADPCM sounds are written at a word length that holds them, said in words; the originals are copied; a 16-bit target gets 16",
           "[integration][export][app][formats][wordlength]")
{
    WavOptions b8;  b8.bits = 8;
    App app ({ { "Old 8 bit.wav", sine (110, 0.5, 0.3, 22050), 22050, 1, b8 }, { "CD.wav", sine (110, 0.5, 0.3, 44100), 44100, 1, WavOptions {} } });
    const auto enc = sourceDir() / "tests" / "fixtures" / "encoded";
    fs::copy_file (enc / "tone440.mp3", app.lib.root / "Tone mp3.mp3");
    fs::copy_file (enc / "tone440.ogg", app.lib.root / "Tone ogg.ogg");
    writeImaAdpcm (app.lib.root / "Tone adpcm.wav", sine (440, 0.5, 0.5, 22050), 22050);
    app.lib.sourcesBefore = hashTree (app.lib.root);
    { sv::library::Scanner s (app.lib.dbFile, {}); s.start(); s.wait(); }
    struct Row { const char* source; int keep; const char* note; };
    const Row rows[] = { { "Old 8 bit.wav", 16, "8-bit source, written as 16-bit" }, { "Tone mp3.mp3", 24, "MP3 source, written as 24-bit" },
                         { "Tone ogg.ogg", 24, "OGG source, written as 24-bit" }, { "CD.wav", 16, "" }, { "Tone adpcm.wav", 24, "Compressed source, written as 24-bit" } };
    const std::size_t originals = std::size (rows) - 1;             // the ADPCM one on its own, at the end of this test
    ex::ExportScope scope;
    for (const auto& r : rows)
    {
        INFO (r.source);
        REQUIRE (app.lib.db->scalarText ("SELECT status FROM sample_files WHERE rel_path = '" + std::string (r.source) + "'") == "analysed");
        scope.items.push_back (app.addVirtual (r.source, std::string ("Edit of ") + r.source, [] (rc::Recipe& x) { x.level.gainDb = -6; }));
    }
    for (std::size_t k = 0; k < originals; ++k) scope.items.push_back (app.sample (rows[k].source));
    ex::ExportOptions o;
    o.destination = app.out;
    const bool device16 = GENERATE (false, true);
    INFO ((device16 ? "a 16-bit target" : "every file kept as it is"));
    scope.label = "Words";
    if (device16) { o.settings.audio.mode = ex::AudioTarget::Mode::convert; o.settings.audio.bitDepth = 16; }
    const auto p = app.service->prepare (scope, o);
    REQUIRE (p.ok());
    INFO (blockers (*p));
    REQUIRE (p->canExport());
    c::CancelToken cancel;
    const auto outcome = app.exportOnWorker (*p, cancel);
    INFO (verifyText (outcome.verify));
    REQUIRE (outcome.report.state == ex::JobState::completed);
    CHECK (outcome.verify.passed());
    const auto manifest = sv::json::parse (outcome.report.manifestJson);
    REQUIRE (manifest.has_value());
    std::map<std::int64_t, std::string> said;
    for (const auto& i : (*manifest)["issues"].items())
        if (i["code"].asString() == ex::wordLengthIssueCode) said[(std::int64_t) i["item"].asNumber()] = i["detail"].asString();
    for (std::size_t k = 0; k < std::size (rows); ++k)
    {
        INFO (rows[k].source);
        const auto& edit = p->plan.items[k];
        const std::string file = fileBytes (outcome.report.target / sv::utf8ToPath (edit.relativePath));
        // The word length the file itself states: "fmt " is its first chunk, bits per sample at byte 34.
        REQUIRE (file.size() > 44);
        CHECK (file.substr (12, 4) == "fmt ");
        CHECK ((int) (unsigned char) file[34] == (device16 ? 16 : rows[k].keep));
        const std::string note = device16 ? "" : rows[k].note;
        CHECK (said[(std::int64_t) k] == note);
        if (! note.empty()) CHECK (ex::methodText (edit, p->plan.settings.audio).find (note) != std::string::npos);
        if (! device16 && k < originals)
        {
            const auto& original = p->plan.items[k + std::size (rows)];
            CHECK (original.method == ex::PlannedItem::Method::copy);
            CHECK (fileBytes (outcome.report.target / sv::utf8ToPath (original.relativePath)) == fileBytes (app.lib.root / rows[k].source));
        }
    }
    if (const int rc = validate (outcome.report.target); rc != -1) CHECK (rc == 0);
    if (device16) return;
    // The ADPCM original is copied byte for byte too; its format is not read, which is said and is no failure.
    scope.items = { app.sample ("Tone adpcm.wav") };
    scope.label = "ADPCM original";
    const auto alone = app.service->prepare (scope, o);
    REQUIRE (alone.ok());
    REQUIRE (alone->canExport());
    const auto copied = app.exportOnWorker (*alone, cancel);
    REQUIRE (copied.report.state == ex::JobState::completed);
    CHECK (fileBytes (copied.report.target / "Tone adpcm.wav") == fileBytes (app.lib.root / "Tone adpcm.wav"));
    INFO (verifyText (copied.verify));
    CHECK (copied.verify.passed());
    CHECK (std::count_if (copied.verify.notRun.begin(), copied.verify.notRun.end(), [] (const std::string& n) { return n.find ("copied exactly; its format is not checked") != std::string::npos; }) == 1);
    if (const int rc = validate (copied.report.target); rc != -1) CHECK (rc == 0);
}

// Until the editor fitted the fades to a pitch change (integration-work/d59-save-add), a person could save this: a fade out
// of 15000 frames, then an octave up, which leaves 10000. Stored recipes and restored backups can still hold it.
TEST_CASE ("integration, D-59: a stored edit whose fade is longer than its sound is refused by the check in the editor's own words",
           "[integration][export][app][refused][reachable]")
{
    App app (clickSources());
    rc::Recipe stored;
    const auto item = app.addVirtual (clicks, "Fade too long", [&] (rc::Recipe& r)
    {
        r.envelope.fadeOut.frames = 15000;
        r.pitch.transposeSemitones = 12;
        stored = r;
    });
    const auto refusals = sv::render::checkRenderable (stored);    // what the editor shows
    REQUIRE (refusals.size() == 1);
    CHECK (refusals[0].message.find ("fade_out") != std::string::npos);
    ex::ExportScope scope;
    scope.items = { item };
    ex::ExportOptions o;
    o.destination = app.out;
    const auto p = app.service->prepare (scope, o);
    REQUIRE (p.ok());
    CHECK_FALSE (p->canExport());
    REQUIRE (p->blockers.size() == 1);
    // The check says it as the editor does, in seconds; the technical text is kept beside it, for the log.
    CHECK (p->blockers[0] == "'Fade too long': The fade out (0.34 s) is longer than the sound (0.23 s).");
    CHECK (p->blockers[0] == "'Fade too long': " + sv::render::inPlainWords (refusals[0], stored));
    REQUIRE (p->plan.issues[0].code == "fade-too-long");
    CHECK (p->plan.issues[0].technical == refusals[0].message);
}

// ---- D-62: a divider or a folder of Groups as a pack ------------------------------------------------------------

namespace {
/** "Jungle Samples": Breaks (an original, an edit) > Amen (an original, an edit with the name of the first original) > Deep (the first
    original again, a stereo one); Empty; a second Breaks (an original). */
struct GroupPack
{
    App app;
    sv::virt::Organiser organiser { *app.lib.db };
    std::int64_t divider = 0, breaks = 0, amen = 0;
    ex::ItemRef half, same;
    const std::string kick = "Drums/Kick 44k1 16 mono.wav", snare = "Drums/Snare 48k 24 mono.wav", loop = "Breaks/Amen 32k 16 mono.wav", pad = "Tones/Pad 96k 24 stereo.wav";
    std::string organisation;                       // the tree as stored, to see that an export changes none of it
    GroupPack()
    {
        divider = node (ex::NodeKind::group, "Jungle Samples", 0);
        breaks = node (ex::NodeKind::folder, "Breaks", divider);
        amen = node (ex::NodeKind::folder, "Amen", breaks);
        const auto deep = node (ex::NodeKind::folder, "Deep", amen);
        (void) node (ex::NodeKind::folder, "Empty", divider);
        const auto second = node (ex::NodeKind::folder, "Breaks", divider);
        half = app.addVirtual (loop, "Amen, half", [] (rc::Recipe& r) { r.region.endFrame = r.source.frames / 2; r.pitch.transposeSemitones = 3; });
        same = app.addVirtual (pad, "Kick 44k1 16 mono", [] (rc::Recipe& r) { r.region.reverse = true; r.level.gainDb = -6; });
        put (breaks, { app.sample (kick), half });
        put (amen, { app.sample (loop), same });
        put (deep, { app.sample (kick), app.sample (pad) });
        put (second, { app.sample (snare) });
        organisation = tree();
    }
    std::int64_t node (ex::NodeKind kind, const std::string& name, std::int64_t parent)
    {
        sv::virt::NewNode n;
        n.kind = kind; n.name = name;
        if (parent) n.parent = sv::virt::NodeId { parent };
        const auto r = organiser.create (n);
        REQUIRE (r.ok());
        return r->value;
    }
    void put (std::int64_t where, const std::vector<ex::ItemRef>& refs) { REQUIRE (organiser.addItems (sv::virt::NodeId { where }, refs).ok()); }
    std::string tree()
    {
        return app.lib.db->scalarText ("SELECT group_concat(x, '|') FROM (SELECT id || ':' || COALESCE(parent_id, 0) || ':' || name || ':' || sort_key AS x FROM collection_nodes ORDER BY id)") + "#"
             + app.lib.db->scalarText ("SELECT group_concat(x, '|') FROM (SELECT node_id || ':' || COALESCE(sample_id, 0) || ':' || COALESCE(virtual_id, 0) || ':' || sort_key AS x FROM collection_items ORDER BY id)") + "#"
             + app.lib.db->scalarText ("SELECT group_concat(x, '|') FROM (SELECT id || ':' || name || ':' || recipe_id AS x FROM virtual_samples ORDER BY id)");
    }
    ex::ExportScope scope (std::int64_t n) const { ex::ExportScope s; s.kind = ex::ExportScope::Kind::node; s.node = { n }; return s; }
    ex::ExportOptions options (ex::Hierarchy h, ex::TargetKind kind = ex::TargetKind::folder) const
    {
        ex::ExportOptions o;
        o.destination = app.out;
        o.settings.hierarchy = h;
        o.kind = kind;
        return o;
    }
    ex::PreparedExport prepare (std::int64_t n, const ex::ExportOptions& o)
    {
        auto p = app.service->prepare (scope (n), o);
        REQUIRE (p.ok());
        return std::move (*p);
    }
    /** The written edit is its saved recipe's own render, within the word length's rounding and dither. */
    void checkEdit (const fs::path& file, ex::ItemRef edit, const std::string& source, int bits)
    {
        sv::editor::RecipeStore store (*app.lib.db);
        const auto v = store.virtualSample (edit.id);
        REQUIRE (v.ok());
        const auto recipe = store.recipe (v->recipeId);
        REQUIRE (recipe.ok());
        auto in = sv::audio::PcmReader::open (app.lib.root / sv::utf8ToPath (source));
        REQUIRE (in.ok());
        const auto own = sv::render::renderSource (**in, *recipe);
        REQUIRE (own.ok());
        auto out = sv::audio::PcmReader::open (file);
        INFO (sv::pathToUtf8 (file));
        REQUIRE (out.ok());
        const auto info = (*out)->info();
        REQUIRE (info.channels == (int) own->channels.size());
        REQUIRE (info.frames == (std::int64_t) own->channels[0].size());
        std::vector<std::vector<float>> got ((std::size_t) info.channels, std::vector<float> ((std::size_t) info.frames));
        std::vector<float*> to;
        for (auto& ch : got) to.push_back (ch.data());
        REQUIRE ((*out)->read (0, info.frames, to.data()).ok());
        double worst = 0, loudest = 0;
        for (std::size_t ch = 0; ch < got.size(); ++ch)
            for (std::size_t i = 0; i < got[ch].size(); ++i) { worst = std::max (worst, std::abs ((double) got[ch][i] - own->channels[ch][i])); loudest = std::max (loudest, std::abs (own->channels[ch][i])); }
        INFO ("largest difference " << worst << ", " << bits << "-bit, peak " << loudest);
        CHECK (loudest > 0.05);
        CHECK (worst <= 1.6 / std::pow (2.0, bits - 1));
    }
};
std::set<std::string> writtenPaths (const ex::PreparedExport& p, const ex::ExportOutcome& o)
{
    std::set<std::string> s;
    for (const auto& i : o.report.items) if (i.state == ex::ItemState::done) s.insert (p.plan.items[i.index].relativePath);
    return s;
}
std::size_t issuesOf (const ex::PreparedExport& p, const std::string& code)
{ return (std::size_t) std::count_if (p.plan.issues.begin(), p.plan.issues.end(), [&] (const ex::PlanIssue& i) { return i.code == code; }); }
} // namespace

TEST_CASE ("integration, D-62: a divider as a pack: every folder below it, originals byte for byte, edits from their saved recipes", "[integration][export][app][group]")
{
    GroupPack g;
    REQUIRE (g.app.service->suggestedPackName (g.scope (g.divider)).ok());
    CHECK (*g.app.service->suggestedPackName (g.scope (g.divider)) == "Jungle Samples");
    const std::set<std::string> kept { "Breaks/Kick 44k1 16 mono.wav", "Breaks/Amen, half.wav", "Breaks/Amen/Amen 32k 16 mono.wav", "Breaks/Amen/Kick 44k1 16 mono.wav",
                                       "Breaks/Amen/Deep/Kick 44k1 16 mono.wav", "Breaks/Amen/Deep/Pad 96k 24 stereo.wav", "Breaks_2/Snare 48k 24 mono.wav" };
    // Together: the first original keeps its name; the edit of the same name and the original's second place get the next ones.
    const std::set<std::string> flat { "Kick 44k1 16 mono.wav", "Amen, half.wav", "Amen 32k 16 mono.wav", "Kick 44k1 16 mono_2.wav", "Kick 44k1 16 mono_3.wav", "Pad 96k 24 stereo.wav", "Snare 48k 24 mono.wav" };
    const bool zip = GENERATE (false, true), together = GENERATE (false, true);
    INFO ((zip ? "ZIP, " : "folder, ") << (together ? "all in one folder" : "folders kept"));
    // The destination has files of the person's own, one of them with the name of a file of the pack.
    std::ofstream (g.app.out / "Kick 44k1 16 mono.wav") << "mine";
    fs::create_directories (g.app.out / "Breaks");
    std::ofstream (g.app.out / "Breaks" / "notes.txt") << "mine too";
    const auto mine = hashTree (g.app.out);

    const auto p = g.prepare (g.divider, g.options (together ? ex::Hierarchy::flat : ex::Hierarchy::tree, zip ? ex::TargetKind::zip : ex::TargetKind::folder));
    INFO (blockers (p));
    REQUIRE (p.canExport());
    CHECK (p.plan.items.size() == 7);
    CHECK (p.copies == 5);
    CHECK (p.renders == 2);
    CHECK (issuesOf (p, "collision-renamed") == (together ? 2u : 1u));      // kept: only the second folder "Breaks"
    CHECK (p.plan.emptyFolders == (together ? 0u : 1u));
    CHECK (hashTree (g.app.out) == mine);                                   // planning wrote nothing
    c::CancelToken go;
    const auto o = g.app.exportOnWorker (p, go);
    INFO (verifyText (o.verify));
    REQUIRE (o.report.state == ex::JobState::completed);
    CHECK (o.verify.passed());
    CHECK (writtenPaths (p, o) == (together ? flat : kept));
    CHECK (o.report.target.filename() == (zip ? "Jungle Samples.zip" : "Jungle Samples"));
    if (validate (o.report.target) != -1) CHECK (validate (o.report.target) == 0);
    if (! zip)
    {
        const auto dir = o.report.target;
        const auto source = [&] (const std::string& rel) { return fileBytes (g.app.lib.root / sv::utf8ToPath (rel)); };
        CHECK (fileBytes (dir / (together ? "Kick 44k1 16 mono.wav" : "Breaks/Kick 44k1 16 mono.wav")) == source (g.kick));
        CHECK (fileBytes (dir / (together ? "Kick 44k1 16 mono_3.wav" : "Breaks/Amen/Deep/Kick 44k1 16 mono.wav")) == source (g.kick));
        CHECK (fileBytes (dir / (together ? "Amen 32k 16 mono.wav" : "Breaks/Amen/Amen 32k 16 mono.wav")) == source (g.loop));
        CHECK (fileBytes (dir / (together ? "Pad 96k 24 stereo.wav" : "Breaks/Amen/Deep/Pad 96k 24 stereo.wav")) == source (g.pad));
        CHECK (fileBytes (dir / (together ? "Snare 48k 24 mono.wav" : "Breaks_2/Snare 48k 24 mono.wav")) == source (g.snare));
        g.checkEdit (dir / (together ? "Amen, half.wav" : "Breaks/Amen, half.wav"), g.half, g.loop, 16);
        g.checkEdit (dir / (together ? "Kick 44k1 16 mono_2.wav" : "Breaks/Amen/Kick 44k1 16 mono.wav"), g.same, g.pad, 24);
        CHECK_FALSE (fs::exists (dir / "Empty"));
    }
    // What was there is as it was, and the same name again is refused, not replaced.
    auto after = hashTree (g.app.out);
    const auto top = zip ? std::string ("Jungle Samples.zip") : std::string ("Jungle Samples");
    std::erase_if (after, [&] (const auto& e) { return e.first == top || e.first.rfind (top + "/", 0) == 0; });
    CHECK (after == mine);
    const auto again = g.prepare (g.divider, g.options (together ? ex::Hierarchy::flat : ex::Hierarchy::tree, zip ? ex::TargetKind::zip : ex::TargetKind::folder));
    CHECK_FALSE (again.canExport());
    CHECK (again.preflight.status.code == ex::errc::destinationExists);
    CHECK (g.tree() == g.organisation);
    CHECK (hashTree (g.app.lib.root) == g.app.lib.sourcesBefore);
}

TEST_CASE ("integration, D-62: a folder of a divider as a pack holds what is in it, not the way to it", "[integration][export][app][group]")
{
    GroupPack g;
    CHECK (*g.app.service->suggestedPackName (g.scope (g.amen)) == "Amen");
    const auto p = g.prepare (g.amen, g.options (ex::Hierarchy::tree));
    REQUIRE (p.canExport());
    c::CancelToken go;
    const auto o = g.app.exportOnWorker (p, go);
    REQUIRE (o.report.state == ex::JobState::completed);
    CHECK (writtenPaths (p, o) == std::set<std::string> { "Amen 32k 16 mono.wav", "Kick 44k1 16 mono.wav", "Deep/Kick 44k1 16 mono.wav", "Deep/Pad 96k 24 stereo.wav" });
}

TEST_CASE ("integration, D-62: a divider's pack stopped in the middle leaves nothing of it, and nothing else is touched", "[integration][export][app][group]")
{
    GroupPack g;
    std::ofstream (g.app.out / "mine.txt") << "mine";
    const auto mine = hashTree (g.app.out);
    const bool zip = GENERATE (false, true);
    INFO ((zip ? "ZIP" : "folder"));
    const auto p = g.prepare (g.divider, g.options (ex::Hierarchy::tree, zip ? ex::TargetKind::zip : ex::TargetKind::folder));
    REQUIRE (p.canExport());
    c::CancelToken cancel;
    // A folder: at the third sample's file. An archive is one file: once it is begun.
    ex::ExportProgress progress;
    std::vector<std::string> samples;
    g.app.faults->onCreateFile = [&] (const fs::path& f)
    {
        const auto name = sv::pathToUtf8 (f.filename());
        if (zip ? name.find (".zip") != std::string::npos : name.find (".wav") != std::string::npos) samples.push_back (name);
        if (samples.size() == (zip ? 1u : 3u)) cancel.cancel();
    };
    std::optional<sv::Result<ex::ExportOutcome>> r;
    std::thread worker ([&] { r.emplace (g.app.service->run (p, cancel, progress)); });
    worker.join();
    REQUIRE (r->ok());
    INFO (samples.size() << " file(s) begun, " << ex::jobStateName ((*r)->report.state));
    REQUIRE (cancel.cancelled());
    CHECK ((*r)->report.state == ex::JobState::cancelled);
    CHECK (samples.size() == (zip ? 1u : 3u));
    CHECK (hashTree (g.app.out) == mine);
    CHECK (g.app.lib.db->scalarText ("SELECT state FROM export_jobs ORDER BY id DESC LIMIT 1") == "cancelled");
    CHECK (g.tree() == g.organisation);
    CHECK (hashTree (g.app.lib.root) == g.app.lib.sourcesBefore);
}

TEST_CASE ("integration, D-62: a file that is gone, or a library that is not connected, is said by name before anything is written; it can be left out",
           "[integration][export][app][group][refused]")
{
    GroupPack g;
    const auto away = g.app.lib.tmp.path / "Unplugged";
    const bool wholeLibrary = GENERATE (false, true);
    INFO ((wholeLibrary ? "the library is not connected" : "one file is missing"));
    if (wholeLibrary) fs::rename (g.app.lib.root, away);
    else fs::rename (g.app.lib.root / sv::utf8ToPath (g.loop), g.app.lib.tmp.path / "elsewhere.wav");
    const auto left = g.app.lib.sourcesBefore;
    g.app.lib.sourcesBefore.clear();                                        // checked here: this test moves them itself

    auto o = g.options (ex::Hierarchy::tree);
    const auto p = g.prepare (g.divider, o);                                // the last scan saw every file: it is the disk that is asked
    INFO (blockers (p));
    CHECK_FALSE (p.canExport());
    // The loop itself, and the edit made from it.
    CHECK (p.unavailable.size() == (wholeLibrary ? 7u : 2u));
    for (const auto& [k, why] : p.unavailable) CHECK (why == (wholeLibrary ? "its library is not connected" : "its file is missing"));
    CHECK (anyBlocker (p, "Amen 32k 16 mono", ""));
    CHECK (anyBlocker (p, "Amen, half", ""));
    c::CancelToken go;
    ex::ExportProgress progress;
    CHECK_FALSE (g.app.service->run (p, go, progress).ok());
    CHECK (emptyFolder (g.app.out));

    o.leaveOutUnavailable = true;
    const auto q = g.prepare (g.divider, o);
    INFO (blockers (q));
    CHECK (q.unavailable == p.unavailable);
    CHECK (q.skipped == q.unavailable.size());
    CHECK (q.canExport() == ! wholeLibrary);                                // nothing is left of it otherwise
    if (! wholeLibrary)
    {
        const auto out = g.app.exportOnWorker (q, go);
        INFO (verifyText (out.verify));
        CHECK (out.report.state == ex::JobState::completed);
        CHECK (out.verify.passed());
        CHECK (writtenPaths (q, out) == std::set<std::string> { "Breaks/Kick 44k1 16 mono.wav", "Breaks/Amen/Kick 44k1 16 mono.wav", "Breaks/Amen/Deep/Kick 44k1 16 mono.wav",
                                                           "Breaks/Amen/Deep/Pad 96k 24 stereo.wav", "Breaks_2/Snare 48k 24 mono.wav" });
        CHECK (out.report.count (ex::ItemState::skipped) == 2);
        const auto manifest = fileBytes (out.report.target / ex::manifestFileName);
        CHECK (manifest.find ("its file is missing") != std::string::npos);
        fs::rename (g.app.lib.tmp.path / "elsewhere.wav", g.app.lib.root / sv::utf8ToPath (g.loop));
    }
    else { CHECK (emptyFolder (g.app.out)); fs::rename (away, g.app.lib.root); }
    CHECK (hashTree (g.app.lib.root) == left);
    CHECK (g.tree() == g.organisation);
}

// ---- D-63: sources that go away or change after the check, deep folders, empty folders ------------------------------

namespace {
/** Changes one source of the library for a while; as it goes, everything is put back and the library compared. */
struct Tamper
{
    enum class How { gone, sameSize, longer, libraryGone };
    App& app;
    fs::path file, away;
    std::string bytes;
    std::map<std::string, std::string> before;
    How how;
    bool done = false;
    Tamper (App& a, const std::string& rel, How h) : app (a), file (a.lib.root / sv::utf8ToPath (rel)), away (a.lib.tmp.path / "Unplugged"),
                                                     bytes (fileBytes (file)), before (a.lib.sourcesBefore), how (h) { app.lib.sourcesBefore.clear(); }
    void now()
    {
        if (done) return;
        done = true;
        if (how == How::gone) { fs::remove (file); return; }
        if (how == How::libraryGone) { fs::rename (app.lib.root, away); return; }
        auto other = bytes;
        if (how == How::longer) other += std::string (400, '\0');
        else for (std::size_t i = other.size() - 800; i < other.size() - 400; ++i) other[i] = (char) (other[i] + 5);     // audio, not the header
        std::ofstream (file, std::ios::binary | std::ios::trunc) << other;
        fs::last_write_time (file, fs::last_write_time (file) + std::chrono::seconds (3));
    }
    ~Tamper()
    {
        if (how == How::libraryGone) { if (done) fs::rename (away, app.lib.root); }
        else std::ofstream (file, std::ios::binary | std::ios::trunc) << bytes;
        CHECK (hashTree (app.lib.root) == before);
        app.lib.sourcesBefore = before;
    }
};
} // namespace

TEST_CASE ("integration, D-63: a source that goes away or changes after the check stops the export, which names it and leaves nothing: "
           "before the press on Export, while the first file is written, and just before the last; folder and ZIP; an original and an edited sample",
           "[integration][export][app][recheck]")
{
    using How = Tamper::How;
    const bool zip = GENERATE (false, true), edited = GENERATE (false, true);
    const int moment = GENERATE (0, 1, 2);
    const auto how = GENERATE (How::gone, How::sameSize, How::longer, How::libraryGone);
    INFO ((zip ? "ZIP" : "folder") << ", the last is " << (edited ? "an edited sample" : "an original") << ", "
          << (moment == 0 ? "before the press" : moment == 1 ? "while the first file is written" : "while the second is written") << ", change " << (int) how);
    App app;
    const std::string kick = "Drums/Kick 44k1 16 mono.wav", loop = "Breaks/Amen 32k 16 mono.wav", snare = "Drums/Snare 48k 24 mono.wav";
    ex::ExportScope scope;
    scope.label = "Pack";
    scope.items = { app.sample (kick), app.sample (snare), edited ? app.addVirtual (loop, "Loop up", [] (rc::Recipe& r) { r.pitch.transposeSemitones = 3; }) : app.sample (loop) };
    ex::ExportOptions o;
    o.destination = app.out;
    o.kind = zip ? ex::TargetKind::zip : ex::TargetKind::folder;
    std::ofstream (app.out / "mine.txt") << "mine";
    fs::create_directories (app.out / "Pack before");
    std::ofstream (app.out / "Pack before" / "Kick 44k1 16 mono.wav") << "mine too";
    const auto mine = hashTree (app.out);
    const auto p = app.service->prepare (scope, o);
    REQUIRE (p.ok());
    INFO (blockers (*p));
    REQUIRE (p->canExport());

    std::optional<sv::Result<ex::ExportOutcome>> r;
    {
        Tamper change (app, loop, how);
        int opened = 0;
        if (moment == 0) change.now();
        else app.faults->onOpenRead = [&] (const fs::path&) { if (++opened == moment) change.now(); };
        c::CancelToken go;
        ex::ExportProgress progress;
        r.emplace (app.service->run (*p, go, progress));
        app.faults->onOpenRead = {};
        REQUIRE (change.done);
    }
    CHECK (hashTree (app.out) == mine);                                     // no pack, no temporary file, what was there untouched
    REQUIRE (r->ok());                                                      // a job that failed, recorded with its reasons
    const auto& rep = (**r).report;
    INFO (rep.destinationError.code << ": " << rep.destinationError.message);
    CHECK (rep.state == ex::JobState::failed);
    CHECK (rep.count (ex::ItemState::done) == 0);
    CHECK (rep.leftover.empty());
    CHECK (rep.manifestJson.empty());
    // Without the library the file being opened is the first that is not there; before the press, all of them.
    const std::size_t first = how != How::libraryGone ? 2 : moment == 0 ? 0 : (std::size_t) moment - 1;
    for (std::size_t i = 0; i < 3; ++i) { INFO (i); CHECK (rep.items[i].state == (i == first || (how == How::libraryGone && moment == 0) ? ex::ItemState::failed : ex::ItemState::cancelled)); }
    CHECK (rep.destinationError.message.find (p->plan.items[first].info.name) != std::string::npos);
    CHECK (rep.destinationError.message.find (how == How::gone ? "missing" : how == How::libraryGone ? "not connected" : "changed") != std::string::npos);
    CHECK (app.lib.db->scalarText ("SELECT state FROM export_jobs ORDER BY id DESC LIMIT 1") == "failed");
    CHECK (app.lib.db->scalarInt ("SELECT count(*) FROM export_items WHERE state = 'done'") == 0);
    CHECK (app.service->renderStore().stats().pinnedEntries == 0);
    // The file back as it was: the same choice works.
    const auto again = app.service->prepare (scope, o);
    REQUIRE (again.ok());
    c::CancelToken go;
    CHECK (app.exportOnWorker (*again, go).report.state == ex::JobState::completed);
}

TEST_CASE ("integration, D-63: a kit one of whose samples goes away after the check is not written without it", "[integration][export][app][recheck][kit]")
{
    const int moment = GENERATE (0, 1);
    App app;
    ex::ExportScope scope;
    scope.kind = ex::ExportScope::Kind::kit;
    scope.kit.name = "Kit";
    int note = 36;
    for (const std::string rel : { "Drums/Kick 44k1 16 mono.wav", "Drums/Snare 48k 24 mono.wav" })
    {
        ex::KitPad pad;
        pad.note = note++;
        pad.layers.push_back ({ app.sample (rel), 1, 127, 0 });
        scope.kit.pads.push_back (pad);
    }
    ex::ExportOptions o;
    o.destination = app.out;
    const auto p = app.service->prepare (scope, o);
    REQUIRE (p.ok());
    INFO (blockers (*p));
    REQUIRE (p->canExport());
    {
        Tamper change (app, "Drums/Snare 48k 24 mono.wav", Tamper::How::gone);
        if (moment == 0) change.now(); else app.faults->onOpenRead = [&] (const fs::path&) { change.now(); };
        c::CancelToken go;
        ex::ExportProgress progress;
        const auto r = app.service->run (*p, go, progress);
        app.faults->onOpenRead = {};
        CHECK (emptyFolder (app.out));
        REQUIRE (r.ok());
        CHECK (r->report.state == ex::JobState::failed);
        // Nor when it is planned without the file, whatever is asked: a kit has no "leave it out".
        o.leaveOutUnavailable = true;
        const auto q = app.service->prepare (scope, o);
        REQUIRE (q.ok());
        CHECK_FALSE (q->canExport());
    }
}

namespace {
/** A divider with `folders` folders one inside the other, a sample in the last. */
std::int64_t deepDivider (GroupPack& g, int folders, bool sample)
{
    const auto top = g.node (ex::NodeKind::group, "Deep " + std::to_string (folders), 0);
    auto at = top;
    for (int i = 1; i <= folders; ++i) at = g.node (ex::NodeKind::folder, "F" + std::to_string (i), at);
    if (sample) g.put (at, { g.app.sample (g.kick) });
    return top;
}
} // namespace

TEST_CASE ("integration, D-63: 64 folders one inside the other are written; with 65 the folder is named before anything is written, and all in one folder still works",
           "[integration][export][app][group][deep]")
{
    GroupPack g;
    const bool zip = GENERATE (false, true);
    const auto kind = zip ? ex::TargetKind::zip : ex::TargetKind::folder;
    INFO ((zip ? "ZIP" : "folder"));
    c::CancelToken go;
    SECTION ("64")
    {
        const auto p = g.prepare (deepDivider (g, 64, true), g.options (ex::Hierarchy::tree, kind));
        INFO (blockers (p));
        REQUIRE (p.canExport());
        const auto o = g.app.exportOnWorker (p, go);
        INFO (verifyText (o.verify));
        CHECK (o.report.state == ex::JobState::completed);
        CHECK (o.verify.passed());
        const auto paths = writtenPaths (p, o);
        REQUIRE (paths.size() == 1);
        CHECK (std::count (paths.begin()->begin(), paths.begin()->end(), '/') == 64);
    }
    SECTION ("65")
    {
        const auto node = deepDivider (g, 65, true);
        const auto p = g.prepare (node, g.options (ex::Hierarchy::tree, kind));
        INFO (blockers (p));
        CHECK_FALSE (p.canExport());
        REQUIRE (p.blockers.size() == 1);                                   // said once
        CHECK (p.blockers[0].find ("F65") != std::string::npos);
        CHECK (p.blockers[0].find ("64") != std::string::npos);
        CHECK (p.blockers[0].find ("cycle") == std::string::npos);
        ex::ExportProgress progress;
        CHECK_FALSE (g.app.service->run (p, go, progress).ok());
        CHECK (emptyFolder (g.app.out));
        const auto flat = g.prepare (node, g.options (ex::Hierarchy::flat, kind));
        INFO (blockers (flat));
        REQUIRE (flat.canExport());
        const auto o = g.app.exportOnWorker (flat, go);
        CHECK (o.report.state == ex::JobState::completed);
        CHECK (o.verify.passed());
        CHECK (writtenPaths (flat, o) == std::set<std::string> { "Kick 44k1 16 mono.wav" });
    }
    SECTION ("as deep as Groups goes: all in one folder")
    {
        const auto flat = g.prepare (deepDivider (g, sv::virt::maxDepth - 1, true), g.options (ex::Hierarchy::flat, kind));
        INFO (blockers (flat));
        REQUIRE (flat.canExport());
        CHECK (g.app.exportOnWorker (flat, go).report.state == ex::JobState::completed);
    }
    SECTION ("65 with nothing in them, beside a folder with a sample: the empty ones are left out, as always")
    {
        const auto node = deepDivider (g, 65, false);
        g.put (g.node (ex::NodeKind::folder, "Full", node), { g.app.sample (g.kick) });
        const auto p = g.prepare (node, g.options (ex::Hierarchy::tree, kind));
        INFO (blockers (p));
        CHECK (p.canExport());
        CHECK (p.plan.emptyFolders == 65);
    }
    CHECK (hashTree (g.app.lib.root) == g.app.lib.sourcesBefore);
}

TEST_CASE ("integration, D-63: the folders that are not written because they are empty are named in the manifest and the job's report", "[integration][export][app][group][empty]")
{
    GroupPack g;
    const auto inner = g.node (ex::NodeKind::folder, "Never filled", g.amen);
    (void) g.node (ex::NodeKind::folder, "Nor this", inner);
    const auto p = g.prepare (g.divider, g.options (ex::Hierarchy::tree));
    REQUIRE (p.canExport());
    CHECK (p.plan.emptyFolders == 3);
    c::CancelToken go;
    const auto o = g.app.exportOnWorker (p, go);
    REQUIRE (o.report.state == ex::JobState::completed);
    const auto report = g.app.lib.db->scalarText ("SELECT report_json FROM export_jobs ORDER BY id DESC LIMIT 1");
    for (const auto& text : { fileBytes (o.report.target / ex::manifestFileName), report })
        for (const std::string name : { "Empty", "Breaks/Amen/Never filled", "Breaks/Amen/Never filled/Nor this" }) { INFO (name); CHECK (text.find ("'" + name + "'") != std::string::npos); }
    if (validate (o.report.target) != -1) CHECK (validate (o.report.target) == 0);
}

// ---- D-63 (R06-04): all in one folder, each sample once ----------------------------------------------------------------

TEST_CASE ("integration, D-63: all in one folder, each identical sample once: by what it is in the library, never by its sound or its name; the manifest says where each copy was",
           "[integration][export][app][group][once]")
{
    // "Twin" is another file with the very audio, and bytes, of the kick.
    auto sources = serviceSources();
    sources.push_back ({ "Copies/Twin.wav", sources[0].interleaved, 44100, 1, sources[0].wav });
    App app (sources);
    sv::virt::Organiser organiser (*app.lib.db);
    const auto node = [&] (ex::NodeKind kind, const std::string& name, std::optional<sv::virt::NodeId> parent)
    { sv::virt::NewNode n; n.kind = kind; n.name = name; n.parent = parent; const auto r = organiser.create (n); REQUIRE (r.ok()); return *r; };
    const std::string kickFile = "Drums/Kick 44k1 16 mono.wav", loopFile = "Breaks/Amen 32k 16 mono.wav";
    const auto kick = app.sample (kickFile), twin = app.sample ("Copies/Twin.wav");
    const auto up = app.addVirtual (loopFile, "Loop", [] (rc::Recipe& r) { r.pitch.transposeSemitones = 3; });          // two edits, one name
    const auto down = app.addVirtual (loopFile, "Loop", [] (rc::Recipe& r) { r.pitch.transposeSemitones = -3; });
    const auto sameAgain = app.addVirtual (loopFile, "Loop again", [] (rc::Recipe& r) { r.pitch.transposeSemitones = 3; });   // another edited sample with the recipe of the first
    const auto untouched = app.addVirtual (kickFile, "Kick, not changed", [] (rc::Recipe&) {});
    const auto top = node (ex::NodeKind::group, "Set", {}), a = node (ex::NodeKind::folder, "A", top), b = node (ex::NodeKind::folder, "B", top),
               c1 = node (ex::NodeKind::folder, "C", b), song = node (ex::NodeKind::folder, "Song", top);
    REQUIRE (organiser.addItems (a, { kick, up, down }).ok());
    REQUIRE (organiser.addItems (b, { kick, twin, untouched }).ok());
    REQUIRE (organiser.addItems (c1, { kick, sameAgain }).ok());
    REQUIRE (organiser.addItems (song, { up }).ok());
    ex::ExportScope scope;
    scope.kind = ex::ExportScope::Kind::node;
    scope.node = top;
    const bool zip = GENERATE (false, true);
    INFO ((zip ? "ZIP" : "folder"));
    ex::ExportOptions o;
    o.destination = app.out;
    o.kind = zip ? ex::TargetKind::zip : ex::TargetKind::folder;
    c::CancelToken go;
    const auto planned = [&] { auto p = app.service->prepare (scope, o); REQUIRE (p.ok()); INFO (blockers (*p)); REQUIRE (p->canExport()); return std::move (*p); };

    SECTION ("not asked for, or with folders kept: every place has its file")
    {
        o.settings.hierarchy = ex::Hierarchy::flat;
        auto p = planned();
        CHECK (p.skipped == 0);
        CHECK (issuesOf (p, ex::writtenOnceIssueCode) == 0);
        o.settings.hierarchy = GENERATE (ex::Hierarchy::tree, ex::Hierarchy::sections);
        o.settings.identicalOnce = true;
        p = planned();
        CHECK (p.skipped == 0);
        CHECK (p.writtenOnce == 0);
        CHECK (writtenPaths (p, app.exportOnWorker (p, go)).size() == 9);
    }
    SECTION ("each once")
    {
        o.settings.hierarchy = ex::Hierarchy::flat;
        o.settings.identicalOnce = true;
        const auto p = planned();
        CHECK (p.writtenOnce == 3);                                          // the kick in B and in B/C, the edit in Song
        CHECK (p.skipped == 3);
        CHECK (issuesOf (p, "collision-renamed") == 1);                      // only the two edits called "Loop" are left to keep apart
        const auto out = app.exportOnWorker (p, go);
        INFO (verifyText (out.verify));
        REQUIRE (out.report.state == ex::JobState::completed);
        CHECK (out.verify.passed());
        CHECK (writtenPaths (p, out) == std::set<std::string> { "Kick 44k1 16 mono.wav", "Loop.wav", "Loop_2.wav", "Twin.wav", "Kick, not changed.wav", "Loop again.wav" });
        CHECK (out.report.count (ex::ItemState::skipped) == 3);
        if (validate (out.report.target) != -1) CHECK (validate (out.report.target) == 0);
        const auto manifest = sv::json::parse (out.report.manifestJson);
        REQUIRE (manifest.has_value());
        std::vector<std::string> said;
        for (const auto& i : (*manifest)["issues"].items()) if (i["code"].asString() == ex::writtenOnceIssueCode) said.push_back (i["detail"].asString());
        CHECK (said == std::vector<std::string> { "'Kick 44k1 16 mono' in 'B' is not written again: it is the same sample as 'Kick 44k1 16 mono.wav', from 'A'",
                                                  "'Kick 44k1 16 mono' in 'B/C' is not written again: it is the same sample as 'Kick 44k1 16 mono.wav', from 'A'",
                                                  "'Loop' in 'Song' is not written again: it is the same sample as 'Loop.wav', from 'A'" });
        std::size_t skipped = 0;
        for (const auto& i : (*manifest)["items"].items())
            if (i["state"].asString() == "skipped") { ++skipped; CHECK (i["skip_reason"].asString().rfind ("the same sample is written once, as '", 0) == 0); }
        CHECK (skipped == 3);
        CHECK (app.lib.db->scalarText ("SELECT report_json FROM export_jobs ORDER BY id DESC LIMIT 1").find ("in 'B/C' is not written again") != std::string::npos);
    }
    SECTION ("the file of a sample in three folders is missing: refused once; left out, all three places say why, and nothing claims it was written")
    {
        o.settings.hierarchy = ex::Hierarchy::flat;
        o.settings.identicalOnce = true;
        Tamper change (app, loopFile, Tamper::How::gone);
        change.now();
        auto p = app.service->prepare (scope, o);
        REQUIRE (p.ok());
        CHECK_FALSE (p->canExport());
        CHECK (p->unavailable.size() == 3);                                  // the three edits; the second place of the first is no fourth
        o.leaveOutUnavailable = true;
        p = app.service->prepare (scope, o);
        REQUIRE (p.ok());
        INFO (blockers (*p));
        REQUIRE (p->canExport());
        CHECK (p->writtenOnce == 2);
        CHECK (issuesOf (*p, "left-out") == 4);
        for (const auto& i : p->plan.items) if (i.info.ref == up) CHECK (i.skipReason == "its file is missing (left out)");
        for (const auto& i : p->plan.issues) if (i.code == ex::writtenOnceIssueCode) CHECK (i.detail.find ("Loop") == std::string::npos);
        const auto out = app.exportOnWorker (*p, go);
        CHECK (out.report.state == ex::JobState::completed);
        CHECK (writtenPaths (*p, out) == std::set<std::string> { "Kick 44k1 16 mono.wav", "Twin.wav", "Kick, not changed.wav" });
    }
}

// ADR-0045 (D-73, SV-ENG-053, Review 12 ruling 1): r8brain is compiled without fused arithmetic everywhere now, so a repitch may have other last
// bits than on a Mac before. The older renders get no new bytes under their name, are not served, not changed and not removed.
TEST_CASE ("integration, ADR-0045: renders of the older renderer stay, are told from the new ones, and are served only where the bytes are the same",
           "[integration][export][app][cache][renderer-identity]")
{
    App app (clickSources());
    auto akai = [] (rc::Recipe& r)
    {
        r.pitch.transposeSemitones = -5; r.pitch.fineCents = 37;
        r.time.mode = rc::TimeMode::ratio; r.time.ratio = 1.25; r.time.algorithm = rc::TimeAlgorithm::akaiRevised; r.time.akai = rc::AkaiParams { 1000, std::nullopt };
    };
    auto stretchOnly = [&] (rc::Recipe& r) { akai (r); r.pitch.transposeSemitones = 0; r.pitch.fineCents = 0; };
    const std::vector<std::pair<std::string, bool>> edits = { { "Up", true }, { "Down and longer", true }, { "Longer", false }, { "Quiet", false } };   // second: r8brain touches it
    const std::vector<ex::ItemRef> items = { app.addVirtual (clicks, edits[0].first, [] (rc::Recipe& r) { r.pitch.transposeSemitones = 7; }), app.addVirtual (clicks, edits[1].first, akai),
                                             app.addVirtual (clicks, edits[2].first, stretchOnly), app.addVirtual (clicks, edits[3].first, [] (rc::Recipe& r) { r.level.gainDb = -6; }) };
    const auto recipeOf = [&] (const ex::ItemRef& item)
    {
        auto st = app.lib.db->prepare ("SELECT recipe_id FROM virtual_samples WHERE id = ?1");
        st.bind (1, item.id);
        REQUIRE (st.step());
        auto r = sv::editor::RecipeStore (*app.lib.db).recipe (st.int64 (0));
        REQUIRE (r.ok());
        return *r;
    };
    const auto recipeRows = [&]
    {
        std::string all;
        auto st = app.lib.db->prepare ("SELECT id, hex(hash), schema_version, render_version, json, created_at FROM recipes ORDER BY id");
        while (st.step()) for (int k = 0; k < 6; ++k) all += st.text (k) + "|";
        return all;
    };
    c::RenderSettings s;
    s.sampleRate = 44100; s.bitDepth = 16; s.channels = 1; s.ditherMode = "tpdf"; s.writeRecipeMetadata = true;
    const sv::render::FileRenderer keys ({ app.lib.root });
    const auto source = sv::audio::PcmReader::open (app.lib.root / sv::utf8ToPath (clicks));
    REQUIRE (source.ok());
    std::vector<c::RenderKey> now;
    // The store as an older app on a Mac left it: entries of renderer 0.3.0 in both areas, one 16-bit step away in one sample.
    const c::PinOwner then { c::PinOwner::Kind::exportJob, "an older app" };
    for (const auto& item : items)
    {
        const auto r = recipeOf (item);
        const auto key = keys.keyFor ((*source)->info(), r, s);
        REQUIRE (key.ok());
        now.push_back (*key);
        auto old = *key;
        old.rendererVersion = "0.3.0";
        for (const auto area : { c::CacheArea::cache, c::CacheArea::kept })
        {
            const auto made = app.service->renderStore().acquire (old, area, then, [&] (const fs::path& dir) -> sv::Result<c::RenderResult>
            {
                sv::render::FileRenderer f ({ app.lib.root });
                c::CancelToken go;
                auto out = f.render (**source, r, s, dir, go);
                if (! out) return out;
                auto bytes = fileBytes (out->file);
                bytes[44 + 2 * 1000] = (char) (bytes[44 + 2 * 1000] ^ 1);
                std::ofstream (out->file, std::ios::binary | std::ios::trunc) << bytes;
                out->outputSha256 = sv::sha256Hex (bytes);
                out->key = old;
                return out;
            });
            REQUIRE (made.ok());
        }
    }
    app.service->renderStore().releaseOwner (then);
    app.reopen();                                                    // the new version starts
    const auto oldCache = hashTree (app.lib.tmp.path / "Caches" / "Renders"), oldKept = hashTree (app.lib.tmp.path / "Rendered");
    const auto recipesBefore = recipeRows();
    REQUIRE (oldKept.size() == items.size());

    for (std::size_t i = 0; i < items.size(); ++i)
    {
        INFO (edits[i].first);
        const bool resampled = edits[i].second;
        CHECK (now[i].rendererVersion == (resampled ? "0.3.1" : "0.3.0"));
        auto& store = app.service->renderStore();
        CHECK (store.find (now[i]).has_value() == ! resampled);      // never served for the new key; still valid where no byte can differ
        const auto older = store.otherVersions (now[i]);
        CHECK (older.size() == (resampled ? 2u : 0u));
        for (const auto& e : older) { CHECK (e.key.rendererVersion == "0.3.0"); CHECK (fs::exists (e.file)); }
        int renders = -1;
        const auto file = exportOne (app, items[i], edits[i].first, 0, "First " + std::to_string (i), &renders);
        CHECK (renders == (resampled ? 1 : 0));
        const auto first = fileBytes (file);
        const auto again = exportOne (app, items[i], edits[i].first, 0, "Second " + std::to_string (i), &renders);
        CHECK (renders == 0);
        CHECK (fileBytes (again) == first);
        CHECK (fileBytes (file) == first);                           // an exported file is never touched by a later one
        if (resampled) CHECK (app.service->renderStore().find (now[i])->key.rendererVersion == "0.3.1");
        CHECK (app.service->renderStore().otherVersions (now[i]).size() == (resampled ? 2u : 0u));
    }
    // An original that is only converted: a change of rate is r8brain's work, a change of word length is not.
    c::RenderSettings conv;
    conv.bitDepth = 16;
    CHECK (keys.conversionKeyFor ((*source)->info(), conv)->rendererVersion == "0.3.0");
    conv.sampleRate = 44100;
    CHECK (keys.conversionKeyFor ((*source)->info(), conv)->rendererVersion == "0.3.0");
    conv.sampleRate = 48000;
    CHECK (keys.conversionKeyFor ((*source)->info(), conv)->rendererVersion == "0.3.1");

    // What was there is there, byte for byte, in both areas, also after the next start.
    app.reopen();
    const auto cacheAfter = hashTree (app.lib.tmp.path / "Caches" / "Renders");
    for (const auto& [name, hash] : oldCache) { INFO (name); REQUIRE (cacheAfter.count (name) == 1); CHECK (cacheAfter.at (name) == hash); }
    CHECK (hashTree (app.lib.tmp.path / "Rendered") == oldKept);
    // The database: the version in the mirror tells old from new; recipes and schema are as they were.
    CHECK (app.lib.db->scalarInt ("SELECT count(*) FROM cache_entries WHERE algo_version = '0.3.1'") == 2);
    CHECK (app.lib.db->scalarInt ("SELECT count(*) FROM cache_entries WHERE algo_version = '0.3.0'") == 8);
    CHECK (app.lib.db->scalarInt ("SELECT max(version) FROM schema_migrations") == 14);
    CHECK (recipeRows() == recipesBefore);
    for (const auto& item : items) CHECK (recipeOf (item).engine.renderVersion == "0.3.0");
    CHECK (hashTree (app.lib.root) == app.lib.sourcesBefore);
}

// Review 13, ruling 2 (D-74): the disposable part of the render store may drop what was used longest ago, older renders included. Nothing else
// may go with it, and what is asked for again is made from its own source and recipe, or said to be unavailable: never another key's file.
TEST_CASE ("integration, Review 13 ruling 2: dropping the least recently used renders touches no original, recipe, version, project sound, kept file or export; "
           "a dropped render is made again to the same bytes", "[integration][export][app][cache][eviction]")
{
    App app (clickSources());
    sv::editor::RecipeStore recipes (*app.lib.db);
    const auto up = app.addVirtual (clicks, "Up", [] (rc::Recipe& r) { r.pitch.transposeSemitones = 7; });
    const auto quiet = app.addVirtual (clicks, "Quiet", [] (rc::Recipe& r) { r.level.gainDb = -6; });
    const auto project = app.addVirtual (clicks, "In the project", [] (rc::Recipe& r) { r.pitch.transposeSemitones = -3; });
    // An edit with an older version behind it: both must stay, and both must still give their own sound.
    const auto changed = app.addVirtual (clicks, "Changed", [] (rc::Recipe& r) { r.level.gainDb = -3; });
    auto firstVersion = recipes.versions (changed.id);
    REQUIRE (firstVersion.ok());
    auto older = recipes.recipe (firstVersion->front().recipeId);
    REQUIRE (older.ok());
    auto newer = *older;
    newer.pitch.transposeSemitones = 2;
    REQUIRE (recipes.save (changed.id, newer, "up 2").ok());

    // A pack project that keeps the preview of one edit.
    sv::virt::Organiser organiser (*app.lib.db);
    sv::virt::NewNode pack;
    pack.kind = ex::NodeKind::packProject;
    pack.name = "Kept Pack";
    auto root = organiser.create (pack);
    REQUIRE (root.ok());
    REQUIRE (organiser.addItems (*root, { project }).ok());
    ex::ExportScope scope;
    scope.kind = ex::ExportScope::Kind::node;
    scope.node = *root;
    ex::ExportOptions o;
    o.destination = app.out;
    auto prepared = app.service->prepare (scope, o);
    REQUIRE (prepared.ok());
    c::CancelToken cancel;
    auto pinned = app.service->preview (*prepared, 0, prepared->packProjectUuid, cancel);
    REQUIRE (pinned.ok());
    REQUIRE (pinned->preview.cacheEntry.has_value());

    // First exports, a ZIP among them; a kept render (a file somebody dragged out); and an older renderer's file for the repitched edit.
    std::map<std::string, std::string> first;
    const std::vector<std::pair<std::string, ex::ItemRef>> edits = { { "Up", up }, { "Quiet", quiet }, { "Changed", changed } };
    for (const auto& [name, item] : edits) first[name] = fileBytes (exportOne (app, item, name, 0, "Before " + name));
    {
        ex::ExportScope one;
        one.items = { quiet };
        one.label = "Zipped";
        ex::ExportOptions z;
        z.destination = app.out;
        z.kind = ex::TargetKind::zip;
        auto p = app.service->prepare (one, z);
        REQUIRE (p.ok());
        REQUIRE (p->canExport());
        REQUIRE (app.exportOnWorker (*p, cancel).report.state == ex::JobState::completed);
    }
    auto keyOf = [&] (const std::string& name)
    {
        for (const auto& e : app.service->renderStore().indexed())
        {
            if (! e.subject || e.entry.area != c::CacheArea::cache) continue;
            for (const auto& [n, item] : edits) if (n == name && *e.subject == item) return e.entry.key;
        }
        FAIL ("no render of " << name);
        return c::RenderKey {};
    };
    const auto upKey = keyOf ("Up");
    REQUIRE (upKey.rendererVersion == "0.3.1");
    auto oldKey = upKey;
    oldKey.rendererVersion = "0.3.0";
    const c::PinOwner drag { c::PinOwner::Kind::exportJob, "a drag" };
    const auto stranger = [&] (const fs::path& dir) -> sv::Result<c::RenderResult>          // what the older renderer made: other bytes
    {
        c::RenderResult r;
        r.key = oldKey;
        r.file = dir / (c::renderKeyDigest (oldKey) + ".wav");
        auto bytes = first.at ("Up");
        bytes[44 + 2 * 1000] = (char) (bytes[44 + 2 * 1000] ^ 1);
        std::ofstream (r.file, std::ios::binary) << bytes;
        r.outputSha256 = sv::sha256Hex (bytes);
        return r;
    };
    for (const auto area : { c::CacheArea::cache, c::CacheArea::kept }) REQUIRE (app.service->renderStore().acquire (oldKey, area, drag, stranger).ok());
    app.service->renderStore().releaseOwner (drag);

    const auto userData = [&]
    {
        std::string all;
        for (const auto* q : { "SELECT id, hex(hash), schema_version, render_version, json, created_at FROM recipes ORDER BY id",
                               "SELECT id, uuid, name, source_sample_id, recipe_id, trashed_at FROM virtual_samples ORDER BY id",
                               "SELECT virtual_id, seq, recipe_id, saved_at, note, '' FROM virtual_recipe_history ORDER BY virtual_id, seq",
                               "SELECT id, rel_path, hex(audio_hash), hex(content_hash), status, mtime_ns FROM sample_files ORDER BY id" })
        {
            auto st = app.lib.db->prepare (q);
            while (st.step()) for (int k = 0; k < 6; ++k) all += st.text (k) + "|";
            all += "\n";
        }
        return all;
    };
    const auto dataBefore = userData();
    const auto exportsBefore = hashTree (app.out), keptBefore = hashTree (app.lib.tmp.path / "Rendered");
    const auto pinnedBytes = fileBytes (pinned->preview.file);
    REQUIRE (keptBefore.size() == 1);

    // The next start has room for next to nothing: everything that nobody holds goes, the older render included.
    app.cacheBudget = 1;
    app.reopen();
    CHECK (app.service->renderStore().stats().cacheEntries == app.service->renderStore().stats().pinnedEntries);
    CHECK_FALSE (app.service->renderStore().find (upKey).has_value());
    const auto untouched = [&]
    {
        CHECK (hashTree (app.lib.root) == app.lib.sourcesBefore);
        CHECK (userData() == dataBefore);
        CHECK (hashTree (app.lib.tmp.path / "Rendered") == keptBefore);
        CHECK (fileBytes (pinned->preview.file) == pinnedBytes);
        const auto now = hashTree (app.out);
        for (const auto& [name, hash] : exportsBefore) { INFO (name); REQUIRE (now.count (name) == 1); CHECK (now.at (name) == hash); }
    };
    untouched();

    // Asked for again: made again, to the same bytes, by the same key; the older renderer's kept file is there and is not used for it.
    CHECK (app.service->renderStore().otherVersions (upKey).size() == 1);
    for (const auto& [name, item] : edits)
    {
        INFO (name);
        int renders = 0;
        CHECK (fileBytes (exportOne (app, item, name, 0, "After " + name, &renders)) == first.at (name));
        CHECK (renders == 1);
    }
    untouched();

    // The older version of an edit is a recipe, not a render: it opens and renders as before.
    REQUIRE (recipes.versions (changed.id)->size() == 2);
    auto again = recipes.recipe (firstVersion->front().recipeId);
    REQUIRE (again.ok());
    CHECK (rc::recipeHash (*again) == rc::recipeHash (*older));
    const auto fromOld = app.addVirtual (clicks, "From the older version", [&] (rc::Recipe& r) { r = *again; });
    CHECK (fileBytes (exportOne (app, fromOld, "From the older version", 0, "Older")) == fileBytes (exportOne (app, app.addVirtual (clicks, "Same by hand", [] (rc::Recipe& r) { r.level.gainDb = -3; }), "Same by hand", 0, "By hand")));
}

TEST_CASE ("integration, Review 13 ruling 2: a render that is gone and cannot be made again is said to be unavailable; no other key's file stands in for it",
           "[integration][export][app][cache][eviction]")
{
    App app (clickSources());
    const auto up = app.addVirtual (clicks, "Up", [] (rc::Recipe& r) { r.pitch.transposeSemitones = 7; });
    const auto first = fileBytes (exportOne (app, up, "Up", 0, "First"));
    auto& store = app.service->renderStore();
    REQUIRE (store.indexed().size() == 1);
    const auto key = store.indexed().front().entry.key;
    auto oldKey = key;
    oldKey.rendererVersion = "0.3.0";
    const c::PinOwner me { c::PinOwner::Kind::exportJob, "an older app" };
    REQUIRE (store.acquire (oldKey, c::CacheArea::kept, me, [&] (const fs::path& dir) -> sv::Result<c::RenderResult>
    {
        c::RenderResult r;
        r.key = oldKey;
        r.file = dir / (c::renderKeyDigest (oldKey) + ".wav");
        std::ofstream (r.file, std::ios::binary) << first;
        r.outputSha256 = sv::sha256Hex (first);
        return r;
    }).ok());

    // The file goes while the app runs (somebody empties the cache folder): the next export makes it again, by the same key.
    fs::remove (store.find (key)->file);
    int renders = 0;
    CHECK (fileBytes (exportOne (app, up, "Up", 0, "Second", &renders)) == first);
    CHECK (renders == 1);

    // The source is gone as well: no sound, and the reason. The older render of the same recipe is still there and is not taken.
    ex::ExportScope scope;
    scope.items = { up };
    scope.label = "No source";
    ex::ExportOptions o;
    o.destination = app.out;
    auto prepared = app.service->prepare (scope, o);
    REQUIRE (prepared.ok());
    REQUIRE (prepared->canExport());
    store.clearCacheArea();
    const auto file = app.lib.root / sv::utf8ToPath (clicks), away = app.lib.tmp.path / "away.wav";
    fs::rename (file, away);
    c::CancelToken cancel;
    ex::ExportProgress progress;
    const auto run = app.service->run (*prepared, cancel, progress);
    CHECK ((! run.ok() || run->report.state != ex::JobState::completed));
    CHECK_FALSE (app.service->preview (*prepared, 0, ex::ExportService::sessionPreviewOwner(), cancel).ok());
    CHECK_FALSE (fs::exists (app.out / "No source"));
    auto next = app.service->prepare (scope, o);
    REQUIRE (next.ok());
    CHECK_FALSE (next->canExport());
    CHECK (store.otherVersions (key).size() == 1);
    CHECK_FALSE (store.find (key).has_value());
    fs::rename (away, file);
    CHECK (fileBytes (exportOne (app, up, "Up", 0, "Third", &renders)) == first);
    CHECK (renders == 1);
}
