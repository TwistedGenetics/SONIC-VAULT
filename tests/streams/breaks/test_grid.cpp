// The bar and beat grid, and slices through the existing undoable commands (BREAK-WORKFLOW-SPEC.md section 3; G1 to G3).
#include "BreaksTestSupport.h"
#include "OrgSupport.h"
#include "sv/breaks/EditorSlices.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Render.h"
#include "sv/virtual/Organiser.h"
#include "sv/virtual/RecipeStoreAdapters.h"

using namespace svtest::breaks_;
using br::Division;
using br::SourceFrame;

namespace {
/** Stereo noise with many zero crossings, whole-number samples. */
std::shared_ptr<sv::render::SourcePcm> noise (std::int64_t frames, int rate)
{
    auto pcm = std::make_shared<sv::render::SourcePcm>();
    pcm->sampleRate = rate;
    pcm->channels.assign (2, std::vector<float> ((std::size_t) frames));
    std::mt19937_64 r (5);
    for (auto& c : pcm->channels)
        for (auto& v : c) v = (float) between (r, -20000, 20000) / 32768.0f;
    return pcm;
}

sv::recipe::Recipe recipeOf (const sv::render::SourcePcm& pcm, std::int64_t start, std::int64_t end)
{
    auto r = sv::recipe::makeNeutral ({ "01890000-0000-7000-8000-000000000001", sv::render::pcmHash (pcm), pcm.sampleRate, (std::int64_t) pcm.channels.size(), pcm.frames() });
    r.region.startFrame = start;
    r.region.endFrame = end;
    return r;
}

std::vector<std::int64_t> markersOf (const br::GridSlices& g)
{
    std::vector<std::int64_t> v;
    for (const auto& s : g.slices) v.push_back (s.marker.value);
    return v;
}
} // namespace

TEST_CASE ("grid: every line equal to the reference, and with bars the last one is the end (G1)", "[breaks][grid]")
{
    svtest::TempDir tmp;
    const auto file = tmp.path / "grid.txt";
    {
        std::ofstream out (file);
        std::mt19937_64 r (74);
        for (int i = 0; i < 600; ++i)
        {
            const int rate = rates[i % 6], bars = i < 12 ? 64 : (int) between (r, 1, 16);
            const auto region = regionOf (rate, bars, (double) between (r, 60000, 200000) / 1000.0 + 0.013, between (r, 0, 500000));
            const bool typed = i % 3 == 2;
            const auto t = typed ? br::typedTempo (br::bpmText (*br::fraction (between (r, 600000, 2000000), 10000), 4)) : br::tempoFromBars (region, bars);
            REQUIRE (t.ok());
            const auto d = (Division) (i % 4);
            const auto lines = br::gridLines (region, *t, d);
            REQUIRE (lines.ok());
            const int per = d == Division::bar ? 1 : d == Division::beat ? 4 : d == Division::eighth ? 8 : 16;
            out << "grid " << region.start << ' ' << region.end << ' ' << rate << ' ' << t->bpm.num << '/' << t->bpm.den << ' ' << per << " =";
            for (const auto& l : *lines) out << ' ' << l.at.value;
            out << '\n';
            REQUIRE (lines->front().at.value == region.start);
            if (typed) continue;
            REQUIRE (lines->size() == (std::size_t) (bars * per + 1));
            REQUIRE (lines->back().at.value == region.end);
            REQUIRE (lines->back().bar == bars + 1);
            REQUIRE (lines->back().level == Division::bar);
        }
    }
    const auto rc = python ("check_exact.py", { sv::pathToUtf8 (file), "grid:600" });
    if (! rc) SKIP ("python3 was not found when configuring");
    CHECK (*rc == 0);
}

TEST_CASE ("grid: line numbers and levels", "[breaks][grid]")
{
    const br::SourceRegion region { 1000, 1000 + 160000, 200000, 44100 };
    const auto lines = br::gridLines (region, *br::tempoFromBars (region, 2), Division::sixteenth);
    REQUIRE (lines.ok());
    REQUIRE (lines->size() == 33);
    const auto& l = (*lines)[23];                                  // bar 2, beat 2, the fourth sixteenth
    CHECK (l.at == SourceFrame { 1000 + 23 * 5000 });
    CHECK ((l.bar == 2 && l.beat == 2 && l.sixteenth == 4));
    CHECK (l.level == Division::sixteenth);
    CHECK ((*lines)[22].level == Division::eighth);
    CHECK ((*lines)[20].level == Division::beat);
    CHECK ((*lines)[16].level == Division::bar);
}

TEST_CASE ("grid slices: 1/8 and 1/16 only, no slice on the end, too many refused", "[breaks][grid]")
{
    const auto region = regionOf (44100, 2, 170, 62264);
    const auto t = *br::tempoFromBars (region, 2);
    CHECK (br::gridSlices (region, t, Division::eighth)->slices.size() == 16);
    CHECK (br::gridSlices (region, t, Division::sixteenth)->slices.size() == 32);
    CHECK (br::gridSlices (region, t, Division::bar).error().code == br::errc::badDivision);
    CHECK (br::gridSlices (region, t, Division::beat).error().code == br::errc::badDivision);
    const auto g = *br::gridSlices (region, t, Division::eighth);
    CHECK_FALSE (g.snapped);
    for (const auto& s : g.slices) CHECK (s.grid == s.marker);
    CHECK (g.endOf (0) == g.slices[1].marker);
    CHECK (g.endOf (15) == SourceFrame { region.end });
    // a typed tempo that does not fit: the last slice is a short one, and that is not hidden
    const auto odd = *br::gridSlices (region, *br::typedTempo ("174"), Division::eighth);
    CHECK (odd.slices.size() == 17);
    CHECK (odd.endOf (16).value - odd.slices[16].marker.value < 7605);
    const br::SourceRegion hour { 0, 3600LL * 44100, 3600LL * 44100, 44100 };
    CHECK (br::gridSlices (hour, *br::typedTempo ("170"), Division::sixteenth).error().code == br::errc::gridTooFine);
    CHECK_FALSE (br::gridLines (region, br::Tempo {}, Division::beat).ok());
    // the two timelines are different types, and neither is a plain number
    static_assert (! std::is_convertible_v<std::int64_t, SourceFrame> && ! std::is_convertible_v<SourceFrame, std::int64_t>);
}

TEST_CASE ("grid slices: zero crossings only when asked, only backwards, both places told (G2)", "[breaks][grid]")
{
    const auto pcm = noise (200000, 44100);
    const br::SourceRegion region { 1001, 156001, 200000, 44100 };
    const auto t = *br::tempoFromBars (region, 2);
    constexpr std::int64_t most = 64;
    const auto plain = *br::gridSlices (region, t, Division::sixteenth), snapped = *br::gridSlices (region, t, Division::sixteenth, br::zeroCrossingsOf (pcm, most));
    CHECK (snapped.snapped);
    REQUIRE (snapped.slices.size() == plain.slices.size());
    std::vector<const float*> ch { pcm->channels[0].data(), pcm->channels[1].data() };
    const sv::dsp::PlanarView v { ch.data(), 2, pcm->frames() };
    std::size_t moved = 0;
    for (std::size_t i = 0; i < plain.slices.size(); ++i)
    {
        const auto& s = snapped.slices[i];
        CHECK (s.grid == plain.slices[i].grid);
        CHECK (s.marker <= s.grid);
        CHECK (s.grid.value - s.marker.value <= most);
        if (i > 0) CHECK (s.marker > snapped.slices[i - 1].marker);
        if (s.marker != s.grid) { ++moved; CHECK (sv::dsp::isZeroCrossing (v, s.marker.value, sv::dsp::Slope::any)); }
    }
    CHECK (moved > plain.slices.size() / 4);                        // noise: the test does move markers
    CHECK (snapped.slices[0].marker.value == region.start);
    CHECK_FALSE (br::zeroCrossingsOf (pcm, 0));
    CHECK_FALSE (br::zeroCrossingsOf (nullptr, 64));
    // a snap that would reach the slice before is not used
    const auto greedy = *br::gridSlices (region, t, Division::sixteenth, [] (std::int64_t f) { return f - 6000; });
    CHECK (markersOf (greedy) == markersOf (plain));
    const auto forward = *br::gridSlices (region, t, Division::sixteenth, [] (std::int64_t f) { return f + 5; });
    CHECK (markersOf (forward) == markersOf (plain));
}

TEST_CASE ("grid slices in the editor: one undo step, a person's markers stay, the recipe does not change (G3)", "[breaks][grid]")
{
    const auto pcm = noise (200000, 44100);
    const auto before = pcm->channels;
    sv::editor::EditSession s (recipeOf (*pcm, 1001, 156001), pcm);
    const auto hash = s.recipeHash();
    REQUIRE (s.addSlice (50000).ok());
    const auto depth = s.undoDepth();
    const auto region = br::regionOf (s);
    CHECK (region == br::SourceRegion { 1001, 156001, 200000, 44100 });
    const auto g = *br::gridSlices (region, *br::tempoFromBars (region, 2), Division::eighth);
    const auto r = br::applyGridSlices (s, g);
    REQUIRE (r.ok());
    CHECK (r.changed);
    CHECK (s.undoDepth() == depth + 1);
    CHECK (s.undoLabel() == "Beat Grid Slices");
    CHECK (s.recipeHash() == hash);
    // 15 lines inside; the one at 49439 is nearer than 30 ms to the person's marker, which stays
    REQUIRE (s.slices().size() == 15);
    CHECK (std::count (s.slices().begin(), s.slices().end(), 50000) == 1);
    std::size_t user = 0;
    for (const auto& m : s.sliceMarkers()) user += m.detector == "user";
    CHECK (user == 1);
    // the slices' recipes cut the region without a gap, bit for bit the source
    const auto recipes = s.sliceRecipes();
    REQUIRE (recipes.size() == 16);
    std::int64_t at = region.start;
    for (const auto& x : recipes)
    {
        CHECK (x.region.startFrame == at);
        const auto a = sv::render::renderAudio (*pcm, x);
        REQUIRE (a.ok());
        for (std::size_t c = 0; c < 2; ++c)
            CHECK (std::equal (a->channels[c].begin(), a->channels[c].end(), before[c].begin() + at, [] (double d, float f) { return d == (double) f; }));
        at = x.region.endFrame;
    }
    CHECK (at == region.end);
    // again with 1/16 replaces the first grid; two undos give back the one marker
    REQUIRE (br::applyGridSlices (s, *br::gridSlices (region, *br::tempoFromBars (region, 2), Division::sixteenth)).ok());
    CHECK (s.slices().size() == 31);
    REQUIRE (s.undo());
    CHECK (s.slices().size() == 15);
    REQUIRE (s.undo());
    CHECK (s.slices() == std::vector<std::int64_t> { 50000 });
    CHECK (pcm->channels == before);
    // a grid for another region is refused and changes nothing
    REQUIRE (s.setStartMarker (2000).ok());
    CHECK_FALSE (br::applyGridSlices (s, g).ok());
    CHECK (s.slices() == std::vector<std::int64_t> { 50000 });
}

TEST_CASE ("grid slices with bars are the editor's equal slices, frame for frame", "[breaks][grid]")
{
    std::mt19937_64 r (9);
    const auto pcm = noise (400000, 48000);
    for (int i = 0; i < 100; ++i)
    {
        const int bars = (int) between (r, 1, 4);
        const auto start = between (r, 0, 1000), end = start + between (r, bars * 60000, 399000);
        const auto recipe = recipeOf (*pcm, start, end);
        sv::editor::EditSession a (recipe, pcm), b (recipe, pcm);
        const auto region = br::regionOf (a);
        REQUIRE (br::applyGridSlices (a, *br::gridSlices (region, *br::tempoFromBars (region, bars), Division::sixteenth)).ok());
        REQUIRE (b.sliceEqual (16 * bars).ok());
        REQUIRE (a.slices() == b.slices());
    }
}

TEST_CASE ("grid slices in the library: one organisation undo step each for markers and slices (G3)", "[breaks][grid][database]")
{
    using namespace sv::virt;
    orgtest::OrgDb t { true, 20 };
    const auto source = t.samples (1)[0];
    auto recipe = sv::recipe::makeNeutral ({ t.db->scalarText ("SELECT uuid FROM sample_files WHERE id = " + std::to_string (source)),
                                             "xxh3-128:0123456789abcdef0123456789abcdef", 44100, 2, 441000 });
    recipe.region.startFrame = 1001;
    recipe.region.endFrame = 156001;
    auto made = sv::editor::RecipeStore (*t.db).create (source, "Amen Break", recipe);
    REQUIRE (made.ok());
    const auto hash = [&] { return t.db->scalarText ("SELECT hex(r.hash) FROM virtual_samples v JOIN recipes r ON r.id = v.recipe_id WHERE v.id = " + std::to_string (made->id)); };
    const auto files = [&] { return t.db->scalarText ("SELECT group_concat(quote(content_hash) || quote(audio_hash) || frames) FROM sample_files"); };
    const auto hashBefore = hash(), filesBefore = files();

    Organiser org (*t.db);
    SliceMarker mine;
    mine.startFrame = 50000;
    ORG_REQUIRE_OK (saveSliceMarkers (org, {}, made->id, { mine }));
    const br::SourceRegion region { 1001, 156001, 441000, 44100 };
    const auto g = *br::gridSlices (region, *br::tempoFromBars (region, 2), Division::eighth);
    ORG_REQUIRE_OK (replaceDetectedMarkers (org, {}, made->id, br::libraryMarkers (g, *sliceMarkers (*t.db, made->id))));
    auto stored = *sliceMarkers (*t.db, made->id);
    REQUIRE (stored.size() == 16);
    CHECK (stored[0].startFrame == 1001);
    CHECK (std::count_if (stored.begin(), stored.end(), [] (const auto& m) { return m.detector == "user" && m.startFrame == 50000; }) == 1);

    std::vector<sv::recipe::Recipe> cut;
    for (std::size_t i = 0; i < stored.size(); ++i)
    {
        auto x = recipe;
        x.region.startFrame = stored[i].startFrame;
        x.region.endFrame = i + 1 < stored.size() ? stored[i + 1].startFrame : region.end;
        cut.push_back (x);
    }
    RecipeStoreSlices store;
    auto slices = makeSlices (org, {}, store, made->id, cut);
    ORG_REQUIRE_OK (slices);
    CHECK (slices->count() == 16);
    CHECK (t.db->scalarInt ("SELECT count(*) FROM virtual_samples WHERE variation_of_id = " + std::to_string (made->id)) == 16);

    ORG_REQUIRE_OK (org.undo());                                    // the slices
    CHECK (t.db->scalarInt ("SELECT count(*) FROM virtual_samples WHERE variation_of_id = " + std::to_string (made->id)) == 0);
    CHECK (sliceMarkers (*t.db, made->id)->size() == 16);
    ORG_REQUIRE_OK (org.undo());                                    // the grid
    stored = *sliceMarkers (*t.db, made->id);
    REQUIRE (stored.size() == 1);
    CHECK (stored[0].startFrame == 50000);
    CHECK (hash() == hashBefore);
    CHECK (files() == filesBefore);
}
