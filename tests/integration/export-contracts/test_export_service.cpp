// Integration branch only (D-51; INTEGRATION-TESTS.md row "Export"). Export as the integrated app runs it
// (sv_export_app's ExportService), on a real library at the newest schema (13): sources scanned by Phase 1,
// virtual samples saved by Stream C's RecipeStore, pack projects made by Stream B's Organiser, renders by
// Stream C's FileRenderer through Stream F's render store (C6). Each export is read back by the service's
// own validation (verifyExport with C1's PcmReader) and, where Python is configured, by Stream F's
// independent validator (prototypes/export/validate_export.py). The library is hashed before and after:
// nothing may be written inside it (rule 1, INV-01). The export runs on a worker thread while this thread
// reads its progress, as the app does (TSan runs this test).
#include "IntegrationLibrary.h"
#include "RunProgram.h"
#include "sv/audio_io/PcmReader.h"
#include "sv/core/Json.h"
#include "sv/db/Database.h"
#include "sv/editor/RecipeStore.h"
#include "sv/export/ExportService.h"
#include "sv/recipe/Recipe.h"
#include "sv/virtual/Organiser.h"

#include <catch2/catch_test_macros.hpp>
#include <fstream>
#include <iterator>
#include <atomic>
#include <cmath>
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
    IntegrationLibrary lib { LibraryOrigin::fresh, serviceSources() };
    std::unique_ptr<ex::ExportService> service;
    fs::path out;

    App()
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
    CHECK (ex::methodText (prepared->plan.items[1], prepared->plan.settings.audio) == "rendered from its recipe");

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
