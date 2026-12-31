// Break Out through the app's own export service (D-74, Review 13 ruling 6): a real library made by the scanner, its catalogue,
// the real renderer and render store, the job rows, the read-back. Then the independent reader (check_breakout.py).
#include "BreaksTestSupport.h"
#include "IntegrationLibrary.h"
#include "sv/breaks/BreakOutQuestion.h"
#include "sv/breaks/BreakView.h"
#include "sv/audio_io/PcmReader.h"
#include "sv/core/Json.h"
#include "sv/recipe/RecipeIO.h"
#include <catch2/generators/catch_generators.hpp>
#include <thread>

using namespace svtest::breaks_;
using svtest::integration::hashTree;
namespace ex = sv::exp;
namespace rc = sv::recipe;

namespace {
constexpr const char* sourceName = "Breaks/Amen_170.wav";

struct Setup
{
    svtest::integration::IntegrationLibrary lib;
    std::shared_ptr<svtest::exp::Faults> faults = std::make_shared<svtest::exp::Faults>();
    std::unique_ptr<ex::ExportService> service;
    fs::path out, source;
    std::int64_t sampleId = 0;
    std::shared_ptr<sv::render::SourcePcm> pcm;
    std::unique_ptr<sv::editor::EditSession> session;
    std::unique_ptr<br::BreakView> view;

    static std::vector<float> noise (int rate, int channels)
    {
        std::mt19937_64 r (7);
        std::vector<float> v ((std::size_t) (rate * 3 * channels));
        for (std::size_t i = 0; i < v.size(); ++i)
        {
            const auto beat = std::fmod ((double) (i / (std::size_t) channels) / rate, 0.35);          // hits, so that Hits has something to find
            v[i] = (float) ((double) between (r, -30000, 30000) / 32767.0 * std::exp (-beat * 14));
        }
        return v;
    }
    explicit Setup (int rate = 44100, int channels = 2, svtest::WavOptions wav = {}, int bars = 2)
        : lib (svtest::integration::LibraryOrigin::fresh, { { sourceName, noise (rate, channels), rate, channels, wav } })
    {
        out = lib.tmp.path / "Exports";
        fs::create_directories (out);
        source = lib.root / sv::utf8ToPath (sourceName);
        ex::ExportServiceConfig cfg;
        cfg.database = lib.dbFile;
        cfg.cacheRoot = lib.tmp.path / "Caches";
        cfg.keptRoot = lib.tmp.path / "Rendered";
        cfg.indexDir = lib.tmp.path / "AppData";
        cfg.appVersion = "test";
        cfg.makeFs = [f = faults]
        {
            auto now = *f;
            now.refuseWhileOpen = false;
            return std::unique_ptr<ex::ExportFs> (new svtest::exp::FaultFs (now));
        };
        auto s = ex::ExportService::open (cfg);
        REQUIRE (s.ok());
        service = std::move (*s);
        sampleId = lib.sampleId (sourceName);
        auto st = lib.db->prepare ("SELECT uuid, lower(hex(audio_hash)), sample_rate, channels, frames FROM sample_files WHERE id = ?1");
        st.bind (1, sampleId);
        REQUIRE (st.step());
        auto r = rc::makeNeutral ({ st.text (0), sv::contracts::hashText (st.text (1)), st.int64 (2), st.int64 (3), st.int64 (4) });
        r.region.startFrame = 4321;
        r.region.endFrame = 4321 + (std::int64_t) std::llround (240.0 * bars * rate / 170.0);
        auto opened = sv::audio::PcmReader::open (source);
        REQUIRE (opened.ok());
        pcm = std::make_shared<sv::render::SourcePcm>();
        pcm->sampleRate = (*opened)->info().sampleRate;
        pcm->channels.assign ((std::size_t) channels, std::vector<float> ((std::size_t) (*opened)->info().frames));
        {
            std::vector<float*> to;
            for (auto& c : pcm->channels) to.push_back (c.data());
            REQUIRE ((*opened)->read (0, (*opened)->info().frames, to.data()).ok());
        }
        session = std::make_unique<sv::editor::EditSession> (r, pcm);
        view = std::make_unique<br::BreakView> (*session, "Amen_170");
        REQUIRE (view->setBars (bars));
    }
    br::BreakOutRequest request (const std::string& folder = "Amen Kit")
    {
        return { sampleId, "Amen_170", folder, out, *view->tempo(), session->sliceRecipes(), br::defaultBaseNote };
    }
    sv::Result<ex::ExportOutcome> run (const br::PreparedBreakOut& p, sv::contracts::CancelToken& cancel)
    {
        ex::ExportProgress progress;
        std::optional<sv::Result<ex::ExportOutcome>> r;
        std::thread worker ([&] { r.emplace (br::runBreakOut (*service, p, cancel, progress)); });
        worker.join();
        return std::move (*r);
    }
    int readBack (const fs::path& folder, const std::string& name, bool audio)
    {
        const auto beat = *br::framesPerBeat (*view->tempo(), view->region().sampleRate);
        sv::json::Value s = sv::json::Value::object(), starts = sv::json::Value::array();
        starts.push (view->region().start);
        for (auto v : session->slices()) starts.push (v);
        s.set ("name", name);
        s.set ("rate", view->region().sampleRate);
        s.set ("start", view->region().start);
        s.set ("end", view->region().end);
        s.set ("frames_per_beat", std::to_string (beat.num) + "/" + std::to_string (beat.den));
        s.set ("starts", std::move (starts));
        s.set ("base_note", 36);
        s.set ("fade_in", 0);
        s.set ("fade_out", 0);
        s.set ("audio", audio);
        s.set ("whole", false);
        const auto file = lib.tmp.path / "spec.json";
        std::ofstream (file) << sv::json::write (s);
        return python ("check_breakout.py", { sv::pathToUtf8 (folder), sv::pathToUtf8 (source), sv::pathToUtf8 (file) }).value_or (-1);
    }
    std::int64_t count (const char* sql) { return lib.db->scalarInt (sql); }
};
std::string why (const br::PreparedBreakOut& p)
{
    std::string s;
    for (const auto& b : p.prepared.blockers) s += b + "\n";
    return s;
}
} // namespace

TEST_CASE ("break out in the app: slices of the open edit through the real service: exact, read back, recorded, nothing added to the library", "[breaks][breakout][app]")
{
    svtest::WavOptions b16, b24, f32;
    b24.bits = 24;
    f32.bits = 32;
    f32.isFloat = true;
    struct Kind { int rate, channels; svtest::WavOptions wav; };
    for (const auto& k : { Kind { 44100, 2, b16 }, Kind { 48000, 1, b16 }, Kind { 96000, 2, f32 }, Kind { 44100, 2, b24 } })
        for (const auto c : { br::SliceChoice::eighth, br::SliceChoice::hits })
        {
            INFO (k.rate << " Hz, " << k.wav.bits << " bit, " << (c == br::SliceChoice::hits ? "hits" : "1/8"));
            Setup s (k.rate, k.channels, k.wav);
            REQUIRE (s.view->choose (c));
            REQUIRE (s.session->slices().size() >= 5);
            const auto virtuals = s.count ("SELECT count(*) FROM virtual_samples"), recipes = s.count ("SELECT count(*) FROM recipes");
            const auto p = br::prepareBreakOut (*s.service, s.request());
            REQUIRE_OK (p);
            INFO (why (*p));
            REQUIRE (p->prepared.canExport());
            CHECK (p->exact);
            CHECK (svtest::exp::listNames (s.out).empty());                       // planning writes nothing
            sv::contracts::CancelToken go;
            const auto r = s.run (*p, go);
            REQUIRE_OK (r);
            INFO (r->report.destinationError.message << svtest::exp::itemErrors (r->report));
            REQUIRE (r->report.state == ex::JobState::completed);
            CHECK (r->verify.passed());
            CHECK (br::resultOf (r).ok);
            CHECK (r->recordError.empty());
            CHECK (r->mirrorError.empty());
            CHECK (svtest::exp::listNames (s.out) == std::vector<std::string> { "Amen Kit" });
            CHECK (svtest::exp::listNames (r->report.target).size() == p->files());
            // the slices put one after another are the selected part, sample by sample (every format)
            std::int64_t at = s.view->region().start;
            for (const auto& n : p->plan.notes)
            {
                auto f = sv::audio::PcmReader::open (r->report.target / sv::utf8ToPath (n.file));
                REQUIRE (f.ok());
                const auto frames = (*f)->info().frames;
                std::vector<std::vector<float>> got ((std::size_t) k.channels, std::vector<float> ((std::size_t) frames));
                std::vector<float*> to;
                for (auto& ch : got) to.push_back (ch.data());
                REQUIRE ((*f)->read (0, frames, to.data()).ok());
                bool same = true;
                for (std::size_t ch = 0; ch < got.size(); ++ch)
                    same = same && std::equal (got[ch].begin(), got[ch].end(), s.pcm->channels[ch].begin() + at);
                CHECK (same);
                at += frames;
            }
            CHECK (at == s.view->region().end);
            if (const int rc = s.readBack (r->report.target, "Amen Kit", k.wav.bits != 24); rc >= 0) CHECK (rc == 0);
            else WARN ("python3 was not found when configuring");
            // the library: one job, its items name the original and the recipe, and no new sample or recipe
            CHECK (s.count ("SELECT count(*) FROM virtual_samples") == virtuals);
            CHECK (s.count ("SELECT count(*) FROM recipes") == recipes);
            CHECK (s.lib.db->scalarText ("SELECT state FROM export_jobs") == "completed");
            CHECK (s.count ("SELECT count(*) FROM export_items WHERE item_kind = 'virtual' AND virtual_id IS NULL AND sample_id IS NOT NULL AND recipe_hash IS NOT NULL AND state = 'done'")
                   == (std::int64_t) p->plan.notes.size());
            CHECK (s.count ("SELECT count(*) FROM cache_entries WHERE owner_id < 0") == 0);
            CHECK (s.count ("SELECT count(*) FROM pragma_foreign_key_check") == 0);
            CHECK (s.service->renderStore().stats().pinnedEntries == 0);
            CHECK (hashTree (s.lib.root) == s.lib.sourcesBefore);
        }
}

TEST_CASE ("break out in the app: an edit is heard in the slices, with the usual dither", "[breaks][breakout][app]")
{
    Setup s;
    REQUIRE (s.view->choose (br::SliceChoice::eighth));
    REQUIRE (s.session->setGain (-6).ok());
    const auto p = br::prepareBreakOut (*s.service, s.request());
    REQUIRE_OK (p);
    CHECK_FALSE (p->exact);
    CHECK (p->prepared.plan.settings.audio.ditherMode == "tpdf");
    sv::contracts::CancelToken go;
    const auto r = s.run (*p, go);
    REQUIRE_OK (r);
    REQUIRE (r->report.state == ex::JobState::completed);
    auto f = sv::audio::PcmReader::open (r->report.target / sv::utf8ToPath (p->plan.notes[0].file));
    REQUIRE (f.ok());
    std::vector<float> l (2000), rr (2000);
    float* to[] = { l.data(), rr.data() };
    REQUIRE ((*f)->read (0, 2000, to).ok());
    const auto* want = s.pcm->channels[0].data() + s.view->region().start;
    double worst = 0;
    for (std::size_t i = 0; i < 2000; ++i) worst = std::max (worst, std::abs (l[i] - want[i] * std::pow (10.0, -6 / 20.0)));
    CHECK (worst < 2.1 / 32768);
}

TEST_CASE ("break out in the app: an existing folder, a library, a bad place and a changed part are refused before anything is written", "[breaks][breakout][app]")
{
    Setup s;
    REQUIRE (s.view->choose (br::SliceChoice::sixteenth));
    fs::create_directories (s.out / "Amen Kit");
    std::ofstream (s.out / "Amen Kit" / "mine.txt") << "keep";
    const auto mine = hashTree (s.out);
    auto p = br::prepareBreakOut (*s.service, s.request());
    REQUIRE_OK (p);
    CHECK_FALSE (p->prepared.canExport());
    CHECK (p->prepared.preflight.status.code == ex::errc::destinationExists);
    sv::contracts::CancelToken go;
    CHECK_FALSE (s.run (*p, go).ok());
    // a confirmation does not help, neither before the plan nor put in afterwards
    auto options = p->prepared.options;
    options.replace = ex::confirmReplace (p->prepared.preflight);
    const auto confirmed = s.service->prepare (p->prepared.scope, options);
    REQUIRE_OK (confirmed);
    CHECK_FALSE (confirmed->canExport());
    CHECK_FALSE (confirmed->options.replace.has_value());
    CHECK (hashTree (s.out) == mine);
    // the folder appears between the plan and the run
    p = br::prepareBreakOut (*s.service, s.request ("Later"));
    REQUIRE_OK (p);
    REQUIRE (p->prepared.canExport());
    fs::create_directories (s.out / "Later");
    const auto r = s.run (*p, go);
    REQUIRE_OK (r);
    CHECK (r->report.state == ex::JobState::failed);
    CHECK (r->report.destinationError.code == ex::errc::destinationExists);
    CHECK (br::resultOf (r).lead == "Nothing was written.");
    CHECK (svtest::exp::listNames (s.out / "Later").empty());
    fs::remove (s.out / "Later");
    CHECK (hashTree (s.out) == mine);

    auto q = s.request ("Free");
    q.destination = s.lib.root;
    CHECK_FALSE (br::prepareBreakOut (*s.service, q)->prepared.canExport());
    q.destination = s.out / "nowhere";
    CHECK_FALSE (br::prepareBreakOut (*s.service, q)->prepared.canExport());
    q.destination.clear();
    CHECK_FALSE (br::prepareBreakOut (*s.service, q)->prepared.canExport());
    q = s.request ("  ");
    CHECK_FALSE (br::prepareBreakOut (*s.service, q).ok());
    q = s.request ("Free");
    REQUIRE (s.session->setEndMarker (s.view->region().end - 1000).ok());
    q.slices = s.session->sliceRecipes();                                         // the tempo is still the longer part's
    CHECK_FALSE (br::prepareBreakOut (*s.service, q).ok());
    CHECK (hashTree (s.out) == mine);
}

TEST_CASE ("break out in the app: Cancel, a full disk, a failed write and a lost or changed source leave nothing and are recorded", "[breaks][breakout][app]")
{
    Setup s;
    REQUIRE (s.view->choose (br::SliceChoice::eighth));
    const auto p = br::prepareBreakOut (*s.service, s.request());
    REQUIRE_OK (p);
    REQUIRE (p->prepared.canExport());
    int jobs = 0;
    const auto leavesNothing = [&] (ex::JobState state)
    {
        sv::contracts::CancelToken token;
        if (state == ex::JobState::cancelled)
        {
            auto n = std::make_shared<int> (0);
            const int at = ++jobs;                                                  // a later file each time
            s.faults->onCreateFile = [&token, n, at] (const fs::path&) { if (++*n == at) token.cancel(); };
        }
        const auto r = s.run (*p, token);
        *s.faults = {};
        REQUIRE_OK (r);
        INFO (r->report.destinationError.message);
        CHECK (r->report.state == state);
        CHECK (r->report.leftover.empty());
        CHECK (br::resultOf (r).cancelled == (state == ex::JobState::cancelled));
        CHECK (svtest::exp::listNames (s.out).empty());
        CHECK (s.lib.db->scalarText ("SELECT state FROM export_jobs ORDER BY id DESC LIMIT 1") == ex::jobStateName (state));
        CHECK (s.service->renderStore().stats().pinnedEntries == 0);
    };
    for (int i = 0; i < 19; ++i) leavesNothing (ex::JobState::cancelled);
    for (const std::uint64_t bytes : { 0, 1000, 200000, 480000 }) { s.faults->diskFullAfterBytes = bytes; leavesNothing (ex::JobState::failed); }
    for (const char* file : { ".mid", ".sfz", "S05", "manifest" }) { s.faults->denyCreateContaining = file; leavesNothing (ex::JobState::failed); }
    s.faults->failFinalRename = true;
    leavesNothing (ex::JobState::failed);
    const auto bytes = svtest::exp::readBytes (s.source);
    const auto away = s.lib.tmp.path / "away.wav";
    fs::rename (s.source, away);
    leavesNothing (ex::JobState::failed);
    auto other = bytes;
    other[other.size() / 2] = (char) (other[other.size() / 2] ^ 1);
    std::ofstream (s.source, std::ios::binary) << other;
    leavesNothing (ex::JobState::failed);
    fs::remove (s.source);
    fs::rename (away, s.source);
    CHECK (hashTree (s.lib.root) == s.lib.sourcesBefore);
}

TEST_CASE ("break out in the app: the screen names the files that are then written", "[breaks][breakout][app][question]")
{
    Setup s;
    REQUIRE (s.view->choose (br::SliceChoice::eighth));
    REQUIRE (s.view->whyNoBreakOut().empty());
    br::BreakOutQuestion q ({ "Amen_170", *s.view->tempo(), s.view->sliceCount(), 36, s.view->timingText(), 44100, 16, 2, false, true }, br::BreakOutQuestion::lookOnDisk ({ s.lib.root }));
    q.setFolder (s.out);
    REQUIRE (q.state() == br::BreakOutQuestion::State::ready);
    CHECK (q.name() == "Amen_170 Kit");
    CHECK (q.press());
    const auto p = br::prepareBreakOut (*s.service, s.request (q.name()));
    REQUIRE_OK (p);
    sv::contracts::CancelToken go;
    const auto r = s.run (*p, go);
    REQUIRE_OK (r);
    REQUIRE (r->report.state == ex::JobState::completed);
    const auto lines = q.lines();
    const auto names = svtest::exp::listNames (r->report.target);
    CHECK (r->report.target.filename() == lines[0].name);
    CHECK (lines[1].name == p->plan.notes.front().file + " to " + p->plan.notes.back().file);
    CHECK (std::count (names.begin(), names.end(), lines[2].name) == 1);
    CHECK (std::count (names.begin(), names.end(), lines[3].name) == 1);
    CHECK (std::count (names.begin(), names.end(), lines[4].name) == 1);
    CHECK (names.size() == q.files());
    CHECK (q.primaryText() == "Write 19 files");
    q.lookAgain();                                                                // now it is there
    CHECK (q.state() == br::BreakOutQuestion::State::taken);
    CHECK (q.message() == "It has 19 files. Nothing in it is changed. Choose another name.");
    CHECK (q.primaryText() == "Use \u201CAmen_170 Kit 2\u201D");
    CHECK_FALSE (q.press());                                                      // takes the name, writes nothing
    CHECK (q.name() == "Amen_170 Kit 2");
    CHECK (q.state() == br::BreakOutQuestion::State::ready);
    CHECK (q.press());
}
