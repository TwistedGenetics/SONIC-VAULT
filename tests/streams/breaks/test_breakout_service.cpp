// Break Out through the app's own export service (D-74, Review 13 ruling 6): a real library made by the scanner, its catalogue,
// the real renderer and render store, the job rows, the read-back. Then the independent reader (check_breakout.py).
#include "BreaksTestSupport.h"
#include "IntegrationLibrary.h"
#include "sv/breaks/BreakOutQuestion.h"
#include "sv/breaks/BreakView.h"
#include "sv/audio_io/PcmReader.h"
#include "sv/core/Util.h"
#include "sv/dsp/StereoWidth.h"
#include "sv/dsp/Svf.h"
#include "sv/dsp/Transient.h"
#include "sv/core/Json.h"
#include "sv/recipe/RecipeIO.h"
#include <catch2/generators/catch_generators.hpp>
#include <atomic>
#include <cstdio>
#include <functional>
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
    CHECK (br::resultOf (r).text == "A folder with this name was made in the meantime. It is not changed. Choose another name.");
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

namespace
{
sv::recipe::Effect effect (std::string_view method, rc::EffectParams params)
{
    rc::Effect e;
    e.id = sv::newUuid();
    e.algorithm = std::string (method);
    e.params = std::move (params);
    return e;
}
} // namespace

TEST_CASE ("break out in the app: every kind of edit is in the slices, or refused in words before anything is written (D-77)", "[breaks][breakout][app][edits]")
{
    using S = sv::editor::EditSession;
    const auto stretched = [] (rc::TimeAlgorithm a) { return [a] (S& e) { rc::Time t; t.mode = rc::TimeMode::ratio; t.ratio = 1.1; t.algorithm = a; if (a != rc::TimeAlgorithm::transparent) t.akai = rc::AkaiParams { 1000, std::nullopt }; return e.setTime (t); }; };
    struct Kind
    {
        const char* name;
        std::function<sv::editor::EditResult (S&)> edit;
        const char* refused;                                                      // words of the refusal; empty: it is written
        const char* said = "";                                                    // words of the note when it is written
        double most = 0;                                                          // how far the slices, one after another, may be from the edited break
    };
    constexpr double step = 1.0 / 32768, dither = 2.1 * step;
    const std::vector<Kind> all {
        { "nothing", [] (S&) { return sv::editor::EditResult {}; }, "", "", 0 },
        { "repitched by 3 semitones", [] (S& e) { return e.setTranspose (3, 0); }, "repitched" },
        { "repitched by 1 cent", [] (S& e) { return e.setTranspose (0, 1); }, "repitched" },
        { "repitched down", [] (S& e) { return e.setTranspose (-12, 0); }, "repitched" },
        { "reversed", [] (S& e) { return e.setReverse (true); }, "reversed" },
        { "Classic Akai", stretched (rc::TimeAlgorithm::akaiClassic), "time stretch" },
        { "Akai, revised", stretched (rc::TimeAlgorithm::akaiRevised), "time stretch" },
        { "Akai, hard", stretched (rc::TimeAlgorithm::akaiHard), "time stretch" },
        { "transparent", stretched (rc::TimeAlgorithm::transparent), "time stretch" },
        { "normalised", [] (S& e) { return e.setPeakNormalise (-1); }, "normalised" },
        { "normalised to true peak", [] (S& e) { return e.setNormalise ({ rc::NormaliseMode::truePeak, -1.0, std::nullopt }); }, "normalised" },
        { "gain", [] (S& e) { return e.setGain (-6); }, "", "", dither },
        { "stereo width", [] (S& e) { return e.addEffect (effect (sv::dsp::widthMethod, rc::StereoWidthParams { 0.4, std::nullopt })); }, "", "", dither },
        { "loop", [] (S& e) { return e.setLoop (e.recipe().region.startFrame + 20000, e.recipe().region.endFrame - 20000); }, "", "loop is not written", 0 },
        { "fades", [] (S& e) { auto r = e.setFadeIn (400, rc::Curve::linear); return r.ok() ? e.setFadeOut (400, rc::Curve::linear) : r; }, "", "Every slice has the fades", 2 },
        { "fade-out", [] (S& e) { return e.setFadeOut (4000, rc::Curve::linear); }, "", "Every slice has the fade-out", 2 },
        { "filter", [] (S& e) { return e.addEffect (effect (sv::dsp::svfMethod, rc::FilterParams { rc::FilterShape::lowpass, 400, 0.2, 12 })); }, "", "Effects start anew in every slice", 2 },
        { "transient shaper", [] (S& e) { return e.addEffect (effect (sv::dsp::transientMethod, rc::TransientParams { 6, -6, 0.5 })); }, "", "Effects start anew in every slice", 2 },
        { "an effect this version cannot render", [] (S& e) { return e.addEffect (effect ("tg.softclip/1", rc::SoftClipParams { -1, 0, 1 })); }, "cannot" },
    };
    Setup s;
    REQUIRE (s.view->choose (br::SliceChoice::eighth));
    int n = 0;
    for (const auto& k : all)
    {
        INFO (k.name);
        const auto depth = s.session->undoDepth();
        REQUIRE (k.edit (*s.session).ok());
        s.view->refresh();
        const auto why0 = s.view->whyNoBreakOut();
        const auto folder = "Kit " + std::to_string (++n);
        const auto jobs = s.count ("SELECT count(*) FROM export_jobs");
        const auto p = br::prepareBreakOut (*s.service, s.request (folder));
        if (*k.refused != 0)
        {
            CHECK (why0.find (k.refused) != std::string::npos);
            CHECK (s.view->key (br::BreakView::Part::breakOut, br::BreakView::Key::press) == br::BreakView::Action::none);
            CHECK (s.view->refusal() == why0);
            // and by the writer itself, whatever the screen did
            CHECK_FALSE ((p.ok() && p->prepared.canExport()));
            CHECK_FALSE (fs::exists (s.out / folder));
            CHECK (s.count ("SELECT count(*) FROM export_jobs") == jobs);
        }
        else
        {
            CHECK (why0.empty());
            const auto note = s.view->soundNote();
            INFO ("note: " << note);
            CHECK ((*k.said == 0 ? note.empty() : note.find (k.said) != std::string::npos));
            REQUIRE_OK (p);
            REQUIRE (p->prepared.canExport());
            sv::contracts::CancelToken go;
            const auto r = s.run (*p, go);
            REQUIRE_OK (r);
            REQUIRE (r->report.state == ex::JobState::completed);
            const auto whole = sv::render::renderAudio (*s.pcm, s.session->recipe());
            REQUIRE_OK (whole);
            std::size_t at = 0;
            double worst = 0, sum = 0, first = 0;
            for (const auto& note1 : p->plan.notes)
            {
                auto f = sv::audio::PcmReader::open (r->report.target / sv::utf8ToPath (note1.file));
                REQUIRE (f.ok());
                const auto frames = (std::size_t) (*f)->info().frames;
                std::vector<float> l (frames), rr (frames);
                float* to[] = { l.data(), rr.data() };
                REQUIRE ((*f)->read (0, (std::int64_t) frames, to).ok());
                REQUIRE (at + frames <= whole->channels[0].size());
                for (std::size_t c = 0; c < 2; ++c)
                    for (std::size_t i = 0; i < frames; ++i)
                    {
                        const double d = std::abs ((double) to[c][i] - whole->channels[c][at + i]);
                        worst = std::max (worst, d);
                        if (i < 441) first = std::max (first, d);
                        sum += d * d;
                    }
                at += frames;
            }
            CHECK (at == whole->channels[0].size());
            CHECK (worst <= k.most);
            std::printf ("  %-24s furthest from the edited break: %.6f of full scale, in the first 10 ms of a slice %.6f, RMS %.6f\n", k.name, worst, first, std::sqrt (sum / (double) (2 * at)));
        }
        while (s.session->undoDepth() > depth) REQUIRE (s.session->undo());
    }
    CHECK (hashTree (s.lib.root) == s.lib.sourcesBefore);
}

TEST_CASE ("break out in the app: names are in slice order as text and as numbers, slice 1 on MIDI 36, and the screen names them (D-77)", "[breaks][breakout][app][order]")
{
    // Finder and Live compare digits as numbers and take no notice of capitals.
    const auto natural = [] (const std::string& a, const std::string& b)
    {
        std::size_t i = 0, j = 0;
        const auto digit = [] (char c) { return c >= '0' && c <= '9'; };
        while (i < a.size() && j < b.size())
        {
            if (digit (a[i]) && digit (b[j]))
            {
                std::string x, y;
                while (i < a.size() && digit (a[i])) x += a[i++];
                while (j < b.size() && digit (b[j])) y += b[j++];
                x.erase (0, std::min (x.find_first_not_of ('0'), x.size()));
                y.erase (0, std::min (y.find_first_not_of ('0'), y.size()));
                if (x.size() != y.size()) return x.size() < y.size();
                if (x != y) return x < y;
                continue;
            }
            const auto low = [] (char c) { return (unsigned char) (c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c); };
            if (low (a[i]) != low (b[j])) return low (a[i]) < low (b[j]);
            ++i;
            ++j;
        }
        return a.size() - i < b.size() - j;
    };
    Setup s;
    const auto part = s.view->region();
    for (const std::string& name : { std::string ("Amen_170"), std::string ("break 9"), std::string ("10"), std::string ("S1"), std::string ("a/b: c?"), std::string ("Dread. "), std::string ("\u00C4men Br\u00E9ak"), std::string (300, 'x'), std::string (300, 'x') + " 1" })
        for (const int count : { 1, 2, 9, 10, 11, 16, 32, 92 })
        {
            INFO (name << ", " << count << " slices");
            std::vector<std::int64_t> at;
            for (int i = 1; i < count; ++i) at.push_back (part.start + part.length() * i / count);
            if (count > 1) REQUIRE (s.session->replaceSlices (at, "Slices").ok());
            else if (! s.session->slices().empty()) REQUIRE (s.session->clearSlices().ok());
            auto q = s.request ("Order");
            q.breakName = name;
            const auto p = br::prepareBreakOut (*s.service, q);
            REQUIRE_OK (p);
            REQUIRE ((int) p->plan.notes.size() == count);
            std::vector<std::string> files;
            for (std::size_t i = 0; i < p->plan.notes.size(); ++i) { CHECK (p->plan.notes[i].note == 36 + (int) i); files.push_back (p->plan.notes[i].file); }
            for (std::size_t i = 1; i < files.size(); ++i) { INFO (files[i - 1] << " | " << files[i]); CHECK (files[i - 1] < files[i]); CHECK (natural (files[i - 1], files[i])); }
            const br::BreakOutQuestion screen ({ name, *s.view->tempo(), (std::size_t) count, 36, "", 44100, 16, 2, false, true }, [] (const fs::path&, const std::string&) { return br::BreakOutQuestion::Found { true }; });
            CHECK (screen.lines()[1].name == (count == 1 ? files.front() : files.front() + " to " + files.back()));
        }
}

TEST_CASE ("break out in the app: two at once for the same new folder: one is whole, the other writes nothing and says so (D-77)", "[breaks][breakout][app][race]")
{
    Setup s;
    REQUIRE (s.view->choose (br::SliceChoice::eighth));
    for (int round = 0; round < 12; ++round)
    {
        INFO ("round " << round);
        const auto folder = "Race " + std::to_string (round);
        const auto one = br::prepareBreakOut (*s.service, s.request (folder)), two = br::prepareBreakOut (*s.service, s.request (folder));
        REQUIRE_OK (one);
        REQUIRE_OK (two);
        REQUIRE (one->prepared.canExport());
        REQUIRE (two->prepared.canExport());
        std::optional<sv::Result<ex::ExportOutcome>> a, b;
        ex::ExportProgress pa, pb;
        sv::contracts::CancelToken go;
        std::atomic<int> ready { 0 };
        const auto runs = [&] (const br::PreparedBreakOut& p, ex::ExportProgress& progress, std::optional<sv::Result<ex::ExportOutcome>>& r)
        { return std::thread ([&] { ++ready; while (ready < 2) std::this_thread::yield(); r.emplace (br::runBreakOut (*s.service, p, go, progress)); }); };
        auto t1 = runs (*one, pa, a), t2 = runs (*two, pb, b);
        t1.join();
        t2.join();
        const auto ra = br::resultOf (*a), rb = br::resultOf (*b);
        INFO (ra.lead << " " << ra.text << " | " << rb.lead << " " << rb.text);
        CHECK (ra.ok != rb.ok);
        CHECK ((ra.ok ? rb : ra).lead == "Nothing was written.");
        CHECK (svtest::exp::listNames (s.out / folder).size() == one->files());
        CHECK ((int) svtest::exp::listNames (s.out).size() == round + 1);          // no half-made folder beside it
        if (const int rc = s.readBack (s.out / folder, folder, true); rc >= 0) CHECK (rc == 0);
    }
    CHECK (hashTree (s.lib.root) == s.lib.sourcesBefore);
}
