// Break Out: kit and MIDI (BREAK-WORKFLOW-SPEC.md section 5; M1 to M3, K1, K2, X1, X2). The slices are rendered by the real
// renderer through the real render store; check_breakout.py, which shares no code with the writers, reads and plays the result.
#include "BreaksTestSupport.h"
#include "SourceGuard.h"
#include "sv/breaks/BreakOut.h"
#include "sv/core/Json.h"
#include "sv/export/RenderCache.h"
#include "sv/export/Verify.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Renderer.h"

using namespace svtest::breaks_;
using br::SourceFrame;
namespace ex = sv::exp;
namespace rc = sv::recipe;

namespace {

struct Case
{
    std::string name = "Amen";
    br::SourceRegion region;
    br::Tempo tempo;
    std::vector<std::int64_t> starts;
    int channels = 2;
    int base = br::defaultBaseNote;
    std::int64_t fadeIn = 0, fadeOut = 0;
};

std::vector<std::int64_t> onGrid (const br::SourceRegion& r, const br::Tempo& t, br::Division d)
{
    std::vector<std::int64_t> v;
    const auto g = *br::gridSlices (r, t, d);                       // kept: a loop over a temporary Result's value would dangle
    for (const auto& s : g.slices) v.push_back (s.marker.value);
    return v;
}

struct BreakFixture
{
    svtest::TempDir tmp;
    fs::path lib = tmp.path / "library", out = tmp.path / "out", source = lib / "Break.wav";
    svtest::exp::MockCatalogue catalogue;
    std::map<std::int64_t, rc::Recipe> recipes;
    sv::render::FileRenderer renderer { { lib } };
    std::unique_ptr<ex::RenderCache> cache;
    std::unique_ptr<ex::ExportFs> real = ex::makeRealExportFs();
    std::optional<svtest::exp::SourceGuard> guard;
    Case c;
    br::BreakOutSpec spec;

    explicit BreakFixture (Case given) : c (std::move (given))
    {
        fs::create_directories (out);
        std::mt19937_64 r (c.region.sourceFrames + c.channels);
        std::vector<float> pcm ((std::size_t) (c.region.sourceFrames * c.channels));
        for (auto& v : pcm) v = (float) between (r, -30000, 30000) / 32767.0f;
        const auto original = svtest::exp::makeOriginal (1, source, pcm, c.region.sampleRate, c.channels);
        guard.emplace (lib);
        spec.name = c.name;
        spec.region = c.region;
        spec.tempo = c.tempo;
        spec.baseNote = c.base;
        auto& a = spec.settings.audio;                             // exact: 32-bit float, no dither
        a.mode = ex::AudioTarget::Mode::convert;
        a.bitDepth = 32;
        a.floatOutput = true;
        a.ditherMode = "none";
        for (std::size_t i = 0; i < c.starts.size(); ++i)
        {
            auto recipe = rc::makeNeutral ({ "01890000-0000-7000-8000-000000000001", original.sourcePcmHash, c.region.sampleRate, c.channels, c.region.sourceFrames });
            recipe.region.startFrame = c.starts[i];
            recipe.region.endFrame = i + 1 < c.starts.size() ? c.starts[i + 1] : c.region.end;
            recipe.envelope.fadeIn.frames = c.fadeIn;
            recipe.envelope.fadeOut.frames = c.fadeOut;
            char name[64];
            std::snprintf (name, sizeof name, "Amen S%02d", (int) i + 1);
            const auto id = (std::int64_t) i + 100;
            auto info = svtest::exp::makeVirtual (id, name, original);
            info.recipeHash = rc::recipeHash (recipe);
            recipes.insert_or_assign (id, recipe);
            spec.slices.push_back ({ catalogue.add (info), SourceFrame { c.starts[i] } });
        }
        ex::RenderCacheConfig cfg;
        cfg.cacheRoot = tmp.path / "Caches";
        cfg.keptRoot = tmp.path / "Rendered";
        cfg.indexDir = tmp.path / "AppData";
        cfg.libraryRoots = { lib };
        auto opened = ex::RenderCache::open (cfg);
        REQUIRE_OK (opened);
        cache = std::move (*opened);
    }
    ex::RecipeLookup lookup()
    {
        return [this] (const ex::ItemInfo& i) -> const rc::Recipe* { const auto it = recipes.find (i.ref.id); return it == recipes.end() ? nullptr : &it->second; };
    }
    sv::Result<br::BreakOutPlan> plan() { return br::planBreakOut (spec, catalogue, lookup()); }
    ex::ExportRequest request (const fs::path& to) const
    {
        ex::ExportRequest q;
        q.destinationParent = to;
        q.guard.libraryRoots = { lib };
        q.jobId = "01890000-0000-7000-8000-0000000000aa";
        q.createdAt = "2026-12-31T12:00:00.000Z";
        q.appVersion = "test";
        return q;
    }
    ex::ExportReport run (const br::BreakOutPlan& p, ex::ExportFs& fsys, ex::ExportRequest q)
    {
        ex::RenderingItemSource items (fsys, *cache, renderer, [] (const ex::ItemInfo& i) -> sv::Result<std::unique_ptr<sv::contracts::PcmSource>>
        {
            auto reader = sv::audio::PcmReader::open (i.sourcePath);
            if (! reader) return reader.error();
            return std::unique_ptr<sv::contracts::PcmSource> (std::move (*reader));
        }, lookup(), p.kitPlan.plan.settings.audio, q.jobId, q.cancel);
        return br::runBreakOut (p, std::move (q), fsys, items);
    }
    /** The independent reader and player; nullopt without Python. */
    std::optional<int> check (const fs::path& folder, bool audio = true, bool whole = false)
    {
        const auto beat = *br::framesPerBeat (c.tempo, c.region.sampleRate);
        sv::json::Value s = sv::json::Value::object(), starts = sv::json::Value::array();
        for (auto v : c.starts) starts.push (v);
        s.set ("name", c.name);
        s.set ("rate", c.region.sampleRate);
        s.set ("start", c.region.start);
        s.set ("end", c.region.end);
        s.set ("frames_per_beat", std::to_string (beat.num) + "/" + std::to_string (beat.den));
        s.set ("starts", std::move (starts));
        s.set ("base_note", c.base);
        s.set ("fade_in", c.fadeIn);
        s.set ("fade_out", c.fadeOut);
        s.set ("audio", audio);
        s.set ("whole", whole);
        const auto file = tmp.path / "spec.json";
        std::ofstream (file) << sv::json::write (s);
        return python ("check_breakout.py", { sv::pathToUtf8 (folder), sv::pathToUtf8 (source), sv::pathToUtf8 (file) });
    }
};

Case barsCase (int rate, int channels, int bars, double bpm, br::Division d, std::int64_t start = 12345)
{
    Case c;
    c.region = regionOf (rate, bars, bpm, start);
    c.tempo = *br::tempoFromBars (c.region, bars);
    c.channels = channels;
    c.starts = onGrid (c.region, c.tempo, d);
    return c;
}

/** Off the grid: random starts at least 60 frames apart. */
Case swingCase (int rate, int channels, int bars, double bpm, int slices, unsigned seed)
{
    auto c = barsCase (rate, channels, bars, bpm, br::Division::eighth, 777);
    std::mt19937_64 r (seed);
    std::set<std::int64_t> at { c.region.start };
    while ((int) at.size() < slices)
    {
        const auto f = between (r, c.region.start + 300, c.region.end - 300);
        const auto next = at.lower_bound (f);
        if ((next == at.end() || *next - f >= 300) && f - *std::prev (next) >= 300) at.insert (f);
    }
    c.starts.assign (at.begin(), at.end());
    c.base = slices > 92 ? 128 - slices : 36;
    return c;
}

void exportAndCheck (Case given, bool whole = false)
{
    BreakFixture f (std::move (given));
    auto p = f.plan();
    REQUIRE_OK (p);
    const auto rep = f.run (*p, *f.real, f.request (f.out));
    INFO (svtest::exp::itemErrors (rep));
    REQUIRE (rep.state == ex::JobState::completed);
    CHECK (svtest::exp::listNames (f.out) == std::vector<std::string> { f.c.name });
    // M2: tick to frame to tick gives the ticks again
    const auto beat = *br::framesPerBeat (f.c.tempo, f.c.region.sampleRate);
    for (const auto& n : p->notes) CHECK (br::tickOf (*br::frameOfTick (n.tick, beat), beat) == n.tick);
    const auto verified = ex::verifyExport (p->kitPlan.plan, rep, ex::TargetKind::folder, *f.real, {});
    INFO (verified.json());
    CHECK (verified.passed());
    const auto rc = f.check (rep.target, true, whole);
    if (! rc) SKIP ("python3 was not found when configuring: nothing was read back");
    CHECK (*rc == 0);
}
} // namespace

TEST_CASE ("break out: grid slices at every rate, mono and stereo, read back and played (M1, M2, K1)", "[breaks][breakout]")
{
    for (int rate : rates)
        for (int channels : { 1, 2 })
        {
            INFO (rate << " Hz, " << channels << " channels");
            exportAndCheck (barsCase (rate, channels, 1, 173.7, br::Division::sixteenth));
        }
}

TEST_CASE ("break out: swing off the grid, short and long, 1 to 128 slices (M1, M2, K1)", "[breaks][breakout]")
{
    exportAndCheck (swingCase (44100, 2, 2, 136.4, 17, 1));
    exportAndCheck (swingCase (192000, 1, 1, 170.2, 13, 2));
    exportAndCheck (swingCase (48000, 1, 1, 90.3, 1, 3));
    exportAndCheck (swingCase (44100, 1, 8, 165.9, 128, 4));
    exportAndCheck (swingCase (44100, 1, 64, 171.3, 90, 5));
    exportAndCheck (barsCase (44100, 2, 1, 900, br::Division::eighth));       // a bar of 0.27 s
    auto typed = barsCase (44100, 2, 2, 170, br::Division::eighth);           // a typed tempo that does not fit the region
    typed.tempo = *br::typedTempo ("174.25");
    typed.starts = onGrid (typed.region, typed.tempo, br::Division::eighth);
    exportAndCheck (typed);
}

TEST_CASE ("break out: on whole ticks the playback is the source, bit for bit; fades differ only inside themselves (K2)", "[breaks][breakout]")
{
    // 19,200 frames in a beat: 20 in a tick, so every sixteenth is a whole tick and a whole frame
    for (int channels : { 1, 2 })
        for (int fades : { 0, 1 })
        {
            Case c;
            c.region = { 5000, 5000 + 2 * 4 * 19200, 200000, 44100 };
            c.tempo = *br::tempoFromBars (c.region, 2);
            c.channels = channels;
            c.starts = onGrid (c.region, c.tempo, br::Division::sixteenth);
            c.fadeIn = 64 * fades;
            c.fadeOut = 128 * fades;
            exportAndCheck (c, true);
        }
}

TEST_CASE ("break out: the reader is not blind: a wrong note, sound or file is found", "[breaks][breakout]")
{
    BreakFixture f (barsCase (44100, 2, 1, 170, br::Division::eighth));
    auto p = f.plan();
    REQUIRE_OK (p);
    const auto rep = f.run (*p, *f.real, f.request (f.out));
    REQUIRE (rep.state == ex::JobState::completed);
    const auto good = f.check (rep.target);
    if (! good) SKIP ("python3 was not found when configuring");
    REQUIRE (*good == 0);
    const auto change = [&] (const std::string& file, std::size_t fromEnd)
    {
        const auto path = rep.target / sv::utf8ToPath (file);
        const auto bytes = svtest::exp::readBytes (path);
        auto wrong = bytes;
        wrong[wrong.size() - fromEnd] = (char) (wrong[wrong.size() - fromEnd] ^ 1);
        std::ofstream (path, std::ios::binary | std::ios::trunc) << wrong;
        const auto rc = f.check (rep.target);
        std::ofstream (path, std::ios::binary | std::ios::trunc) << bytes;
        return *rc;
    };
    CHECK (change (p->midiPath, 6) != 0);                           // the last note's key
    CHECK (change (p->notes[3].file, 40) != 0);                     // one bit of one sample
    std::ofstream (rep.target / "extra.txt") << "x";
    CHECK (*f.check (rep.target) != 0);
}

TEST_CASE ("break out: the same break gives the same bytes in another folder (M3)", "[breaks][breakout]")
{
    BreakFixture f (swingCase (48000, 2, 1, 160.5, 9, 6));
    std::map<std::string, std::string> first;
    for (const char* to : { "one", "two" })
    {
        const auto parent = f.tmp.path / to;
        fs::create_directories (parent);
        auto p = f.plan();
        REQUIRE_OK (p);
        const auto rep = f.run (*p, *f.real, f.request (parent));
        REQUIRE (rep.state == ex::JobState::completed);
        const auto files = svtest::exp::snapshot (rep.target);
        CHECK (files.size() == 9 + 3);
        if (first.empty()) first = files;
        else CHECK (files == first);
    }
}

TEST_CASE ("break out: equal and awkward names (X1, X2)", "[breaks][breakout]")
{
    BreakFixture f (barsCase (44100, 1, 1, 170, br::Division::eighth));
    for (const auto& s : f.spec.slices) f.catalogue.at (s.item).name = "Chop";
    auto p = f.plan();
    REQUIRE_OK (p);
    auto rep = f.run (*p, *f.real, f.request (f.out));
    REQUIRE (rep.state == ex::JobState::completed);
    if (const auto rc = f.check (rep.target)) CHECK (*rc == 0);
    for (const char* name : { "../evil", "a/b", "..", "/tmp/evil", "C:\\evil", "Ämen – “4”" })
    {
        INFO (name);
        const auto parent = f.tmp.path / "names" / sv::newUuid();
        fs::create_directories (parent);
        const auto outside = svtest::exp::listNames (parent.parent_path());
        f.spec.name = name;
        auto q = f.plan();
        REQUIRE_OK (q);
        rep = f.run (*q, *f.real, f.request (parent));
        REQUIRE (rep.state == ex::JobState::completed);
        CHECK (rep.target.parent_path() == parent);
        CHECK (svtest::exp::listNames (parent).size() == 1);
        CHECK (svtest::exp::listNames (parent.parent_path()) == outside);
        CHECK (svtest::exp::listNames (rep.target).size() == f.spec.slices.size() + 3);
    }
}

TEST_CASE ("break out: sorted by name the files are in slice order, note 36 upwards (X3)", "[breaks][breakout]")
{
    BreakFixture f (barsCase (44100, 1, 2, 170, br::Division::eighth));
    const auto inOrder = [&]
    {
        auto p = f.plan();
        REQUIRE_OK (p);
        std::vector<std::string> names;
        for (std::size_t i = 0; i < p->notes.size(); ++i) { CHECK (p->notes[i].note == 36 + (int) i); names.push_back (p->notes[i].file); }
        CHECK (std::is_sorted (names.begin(), names.end()));
        CHECK (std::set<std::string> (names.begin(), names.end()).size() == names.size());
        return names;
    };
    CHECK (inOrder()[9] == "Amen S10.wav");                         // these names sort by themselves: no number in front
    for (std::size_t i = 0; i < f.spec.slices.size(); ++i) f.catalogue.at (f.spec.slices[i].item).name = "Chop " + std::to_string (i + 1);
    CHECK (inOrder()[9] == "10 Chop 10.wav");
    for (const auto& s : f.spec.slices) f.catalogue.at (s.item).name = "Chop";
    CHECK (inOrder()[0].rfind ("01 Chop", 0) == 0);
    // In order as text, but not where digits count as numbers (Finder): 1, 10, 11, ... 2
    const char* textOrder[] = { "1", "10", "11", "12", "13", "14", "15", "16", "2", "3", "4", "5", "6", "7", "8", "9" };
    REQUIRE (f.spec.slices.size() == 16);
    for (std::size_t i = 0; i < 16; ++i) f.catalogue.at (f.spec.slices[i].item).name = std::string ("Hit ") + textOrder[i];
    CHECK (inOrder()[8] == "09 Hit 2.wav");
}

TEST_CASE ("break out: 99, 100 and 128 slices: names in slice order as text and as numbers (D-77)", "[breaks][breakout]")
{
    for (const int count : { 99, 100, 128 })
    {
        INFO (count << " slices");
        BreakFixture f (swingCase (44100, 1, 4, 170, count, 11));
        char name[32];
        for (std::size_t i = 0; i < f.spec.slices.size(); ++i) { std::snprintf (name, sizeof name, "Amen S%02d", (int) i + 1); f.catalogue.at (f.spec.slices[i].item).name = name; }
        const auto p = f.plan();
        REQUIRE_OK (p);
        REQUIRE ((int) p->notes.size() == count);
        const auto firstNumber = [] (const std::string& s) { return std::stoi (s.substr (s.find_first_of ("0123456789"))); };
        for (std::size_t i = 0; i < p->notes.size(); ++i)
        {
            CHECK (p->notes[i].note == f.c.base + (int) i);
            CHECK (firstNumber (p->notes[i].file) == (int) i + 1);
            if (i > 0) CHECK (p->notes[i - 1].file < p->notes[i].file);
        }
    }
}

TEST_CASE ("break out: an existing folder is never written into, and never inside the library (X2)", "[breaks][breakout]")
{
    BreakFixture f (barsCase (44100, 1, 1, 170, br::Division::eighth));
    auto p = f.plan();
    REQUIRE_OK (p);
    fs::create_directories (f.out / "Amen");
    std::ofstream (f.out / "Amen" / "mine.txt") << "keep";
    const auto before = svtest::exp::snapshot (f.out);
    auto rep = f.run (*p, *f.real, f.request (f.out));
    CHECK (rep.state == ex::JobState::failed);
    CHECK (rep.destinationError.code == ex::errc::destinationExists);
    CHECK (svtest::exp::snapshot (f.out) == before);
    // not even with a valid confirmation for exactly this content
    auto q = f.request (f.out);
    q.replace = ex::confirmReplace (ex::preflight (p->kitPlan.plan, f.out, ex::TargetKind::folder, q.guard, *f.real));
    rep = f.run (*p, *f.real, q);
    CHECK (rep.state == ex::JobState::failed);
    CHECK (rep.destinationError.code == ex::errc::destinationExists);
    CHECK (svtest::exp::snapshot (f.out) == before);
    fs::remove_all (f.out / "Amen");
    fs::create_directories (f.out / "Amen");                        // an empty folder is somebody's too
    CHECK (f.run (*p, *f.real, q).destinationError.code == ex::errc::destinationExists);
    CHECK (svtest::exp::listNames (f.out / "Amen").empty());

    rep = f.run (*p, *f.real, f.request (f.lib));
    CHECK (rep.destinationError.code == ex::errc::destinationInsideLibrary);
    rep = f.run (*p, *f.real, f.request (f.tmp.path / "nowhere"));
    CHECK (rep.destinationError.code == ex::errc::destinationMissing);
    CHECK_FALSE (fs::exists (f.tmp.path / "nowhere"));
}

TEST_CASE ("break out: whole or not there: missing and changed source, Cancel, full disk, failed writes (X1)", "[breaks][breakout]")
{
    BreakFixture f (barsCase (44100, 2, 1, 170, br::Division::eighth));
    auto p = f.plan();
    REQUIRE_OK (p);
    const auto fails = [&] (svtest::exp::Faults faults, ex::JobState state, const std::string& code, const sv::contracts::CancelToken* token = nullptr)
    {
        svtest::exp::FaultFs fsys (std::move (faults));
        auto q = f.request (f.out);
        q.cancel = token;
        const auto rep = f.run (*p, fsys, q);
        INFO (svtest::exp::itemErrors (rep));
        CHECK (rep.state == state);
        if (! code.empty()) CHECK (rep.destinationError.code == code);
        CHECK (rep.leftover.empty());
        CHECK (rep.manifestJson.empty());
        CHECK (svtest::exp::listNames (f.out).empty());
    };
    // how much a good run writes and how many files it makes
    std::uint64_t written = 0;
    int created = 0;
    {
        svtest::exp::Faults count;
        count.onCreateFile = [&] (const fs::path&) { ++created; };
        svtest::exp::FaultFs fsys (count);
        const auto parent = f.tmp.path / "good";
        fs::create_directories (parent);
        REQUIRE (f.run (*p, fsys, f.request (parent)).state == ex::JobState::completed);
        written = fsys.written();
    }
    REQUIRE (created >= 8 + 3);
    for (int part = 0; part < 20; ++part)
    {
        svtest::exp::Faults full;
        full.diskFullAfterBytes = written * (std::uint64_t) part / 20;
        fails (full, ex::JobState::failed, ex::errc::diskFull);
    }
    {
        svtest::exp::Faults full;                                   // only the MIDI file's bytes and the manifest are missing
        full.freeSpace = 1000;
        fails (full, ex::JobState::failed, ex::errc::notEnoughSpace);
    }
    for (int at = 1; at <= created - 2; ++at)                        // before the pack is put in place
    {
        INFO ("Cancel at file " << at);
        sv::contracts::CancelToken token;
        int n = 0;
        svtest::exp::Faults cancel;
        cancel.onCreateFile = [&] (const fs::path&) { if (++n == at) token.cancel(); };
        fails (cancel, ex::JobState::cancelled, ex::errc::cancelled, &token);
    }
    for (const char* file : { ".mid", ".sfz", "Amen S05", "manifest" })
    {
        INFO (file);
        svtest::exp::Faults deny;
        deny.denyCreateContaining = file;
        fails (deny, ex::JobState::failed, ex::errc::permissionDenied);
    }
    {
        svtest::exp::Faults rename;
        rename.failFinalRename = true;
        fails (rename, ex::JobState::failed, ex::errc::ioError);
        svtest::exp::Faults sync;
        sync.failSync = true;
        fails (sync, ex::JobState::failed, ex::errc::ioError);
    }
    // the source goes away, or is another file than the one the slices were made from
    const auto bytes = svtest::exp::readBytes (f.source);
    fs::rename (f.source, f.tmp.path / "away.wav");
    fails ({}, ex::JobState::failed, ex::errc::sourceMissing);
    {
        auto other = bytes;
        other[other.size() - 5] = (char) (other[other.size() - 5] ^ 1);
        std::ofstream (f.source, std::ios::binary) << other;
        fails ({}, ex::JobState::failed, ex::errc::sourceChanged);
    }
    fs::remove (f.source);
    fs::rename (f.tmp.path / "away.wav", f.source);
    f.guard->accept();
    CHECK (svtest::exp::readBytes (f.source) == bytes);
}

TEST_CASE ("break out: what does not fit is refused with the slice named", "[breaks][breakout]")
{
    BreakFixture f (barsCase (44100, 2, 1, 170, br::Division::eighth));
    const auto code = [&] { auto p = f.plan(); return p.ok() ? std::string ("ok") : p.error().code; };
    REQUIRE (code() == "ok");
    const auto good = f.recipes;
    const auto third = f.spec.slices[2].item.id;
    const auto refused = [&] (auto edit)
    {
        edit (f.recipes.at (third));
        auto p = f.plan();
        f.recipes = good;
        REQUIRE_FALSE (p.ok());
        CHECK (p.error().code == br::errc::sliceNotAsSource);
        CHECK (p.error().message.find ("Slice 3 (Amen S03)") == 0);
    };
    refused ([] (rc::Recipe& r) { r.region.reverse = true; });
    refused ([] (rc::Recipe& r) { r.pitch.transposeSemitones = 3; });
    refused ([] (rc::Recipe& r) { r.time.mode = rc::TimeMode::ratio; r.time.ratio = 1.1; });
    refused ([] (rc::Recipe& r) { r.region.startFrame += 1; });
    refused ([] (rc::Recipe& r) { r.region.endFrame -= 1; });
    refused ([] (rc::Recipe& r) { r.source.audioHash.back() = r.source.audioHash.back() == '0' ? '1' : '0'; });
    refused ([] (rc::Recipe& r) { r.source.frames += 1; });
    f.recipes.erase (third);
    CHECK (code() == br::errc::sliceNotAsSource);
    f.recipes = good;
    REQUIRE (code() == "ok");

    f.spec.baseNote = 120;                                          // 8 slices: 120 to 127
    CHECK (code() == "ok");
    f.spec.baseNote = 121;
    CHECK (code() == br::errc::tooManySlices);
    CHECK (f.plan().error().message.find ("120") != std::string::npos);
    f.spec.baseNote = -1;
    CHECK (code() == br::errc::badBreakOut);
    f.spec.baseNote = 36;
    f.spec.tempo = {};
    CHECK (code() == br::errc::badTempo);
    f.spec.tempo = f.c.tempo;
    auto slices = f.spec.slices;
    f.spec.slices.clear();
    CHECK (code() == br::errc::badBreakOut);
    f.spec.slices = slices;
    f.spec.slices.erase (f.spec.slices.begin());                    // does not begin at the region's start
    CHECK (code() == br::errc::badBreakOut);
    f.spec.slices.assign (129, slices[0]);
    CHECK (code() == br::errc::tooManySlices);
    f.spec.slices = slices;
    f.catalogue.at (slices[4].item).online = false;                 // the kit planner's own refusal comes through
    const auto p = f.plan();
    if (p.ok()) CHECK (f.run (*p, *f.real, f.request (f.out)).state == ex::JobState::failed);
    CHECK (svtest::exp::listNames (f.out).empty());
}

TEST_CASE ("break out: two slices inside one tick are refused; a tempo the file cannot hold is refused", "[breaks][breakout]")
{
    auto c = barsCase (192000, 1, 1, 60, br::Division::eighth);      // 200 frames in a tick
    c.starts = { c.region.start, c.region.start + 50000, c.region.start + 50090 };
    BreakFixture f (c);
    auto p = f.plan();
    REQUIRE_FALSE (p.ok());
    CHECK (p.error().code == br::errc::slicesTooClose);
    CHECK (p.error().message.find ("Slices 2 and 3") == 0);

    // 64 bars at 700 BPM: 85,714 microseconds and a bit, 256 beats; half a microsecond each is over half a tick
    Case far;
    far.region = { 0, 64LL * 240 * 44100 / 700 + 1, 64LL * 240 * 44100 / 700 + 1, 44100 };
    far.tempo = *br::typedTempo ("700.0035");
    far.channels = 1;
    far.starts = { 0 };
    BreakFixture g (far);
    const auto exact = 60000000.0 / 700.0035;
    const double off = 256 * 960 * std::abs (exact - std::round (exact)) / exact;
    INFO (off << " ticks");
    CHECK (g.plan().ok() == (off <= 0.5));
    bool refusedOne = false;
    for (int i = 0; i < 40 && ! refusedOne; ++i)
    {
        g.spec.tempo = *br::typedTempo (br::bpmText (*br::fraction (7000000 + i * 7, 10000), 4));
        const auto q = g.plan();
        if (! q.ok()) { refusedOne = true; CHECK (q.error().code == br::errc::badTempo); }
    }
    CHECK (refusedOne);
}

TEST_CASE ("break out: the manifest states tempo, origin and project", "[breaks][breakout]")
{
    BreakFixture f (barsCase (44100, 1, 2, 170, br::Division::eighth));
    CHECK (f.plan()->mapping[0].find ("origin source, 2 bars, 4/4, 960 ticks a beat") != std::string::npos);
    CHECK (f.plan()->mapping.size() == 17);
    sv::contracts::NodeInfo n;
    n.kind = sv::contracts::NodeKind::songProject;
    n.uuid = "0189-project";
    n.name = "Dark";
    n.tempoBpm = 170;
    f.spec.tempo = *br::projectTempo (n);
    CHECK (f.plan()->mapping[0].find ("tempo 170.0000 BPM (170/1), origin project, project 0189-project") != std::string::npos);
}

TEST_CASE ("MIDI writer: refuses what the format cannot hold; long gaps and repeated keys are right", "[breaks][midi]")
{
    using br::MidiClip;
    CHECK (br::writeMidi ({ "x", 500000, { { 0, 1, 0, 127 }, { 0, 1, 127, 1 } }, 0 }).ok());
    CHECK (br::writeMidi ({ "x", 500000, { { 0, 10, 60, 127 }, { 10, 20, 60, 127 } }, 0 }).ok());
    CHECK (br::writeMidi ({ "x", 500000, { { 0, 0x0FFFFFFF, 60, 127 } }, 0 }).ok());
    CHECK_FALSE (br::writeMidi ({ "x", 500000, { { 0, 0x10000000, 60, 127 } }, 0 }).ok());
    CHECK_FALSE (br::writeMidi ({ "x", 500000, { { 0, 11, 60, 127 }, { 10, 20, 60, 127 } }, 0 }).ok());
    CHECK_FALSE (br::writeMidi ({ "x", 500000, { { 5, 5, 60, 127 } }, 0 }).ok());
    CHECK_FALSE (br::writeMidi ({ "x", 500000, { { -1, 5, 60, 127 } }, 0 }).ok());
    CHECK_FALSE (br::writeMidi ({ "x", 500000, { { 0, 5, 128, 127 } }, 0 }).ok());
    CHECK_FALSE (br::writeMidi ({ "x", 500000, { { 0, 5, 60, 0 } }, 0 }).ok());
    CHECK_FALSE (br::writeMidi ({ "x", 0, {}, 0 }).ok());
    CHECK_FALSE (br::writeMidi ({ "x", 0x1000000, {}, 0 }).ok());
    CHECK_FALSE (br::writeMidi ({ "x", 500000, {}, -1 }).ok());
    // byte for byte, by hand from the format's description: one note of 200 ticks, end at 1000
    const std::string want ("MThd\0\0\0\6\0\0\0\1\3\xC0MTrk\0\0\0\x22"
                            "\0\xFF\3\1x" "\0\xFF\x51\3\7\xA1\x20" "\0\xFF\x58\4\4\2\x18\x08" "\0\x90\x24\x7F" "\x81\x48\x80\x24\x40" "\x86\x20\xFF\x2F\0", 56);
    CHECK (*br::writeMidi ({ "x", 500000, { { 0, 200, 36, 127 } }, 1000 }) == want);
}
