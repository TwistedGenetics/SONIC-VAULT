// D-40: the engine's slicing in EditSession, beat grid and equal (the window computed them for display only
// until 14 December), and rule 4 for slice markers (ADR-0031): detection never removes or moves a marker the
// user placed or one that has a slice. Expectations are analytic: marker k of a beat grid is the nearest
// frame to k x 60 x fs / (bpm x perBeat) from the region start (exact rational arithmetic here), marker k of
// an equal slicing the nearest frame to k x length / count.
#include "BreakGenerator.h"
#include "sv/editor/EditSession.h"
#include "sv/editor/EditorController.h"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <cmath>
#include <cstdlib>

using namespace sv::editor;
namespace br = svtest::breaks;

namespace {

std::shared_ptr<sv::render::SourcePcm> tone (int rate, std::int64_t frames)
{
    auto pcm = std::make_shared<sv::render::SourcePcm>();
    pcm->sampleRate = rate;
    pcm->channels.assign (2, std::vector<float> ((std::size_t) frames));
    for (std::int64_t i = 0; i < frames; ++i)
        pcm->channels[0][(std::size_t) i] = pcm->channels[1][(std::size_t) i] = (float) (0.25 * std::sin (2.0 * 3.141592653589793 * 220.0 * (double) i / rate));
    return pcm;
}

sv::recipe::Recipe neutral (const sv::render::SourcePcm& pcm)
{
    return sv::recipe::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", sv::render::pcmHash (pcm), pcm.sampleRate,
                                      (std::int64_t) pcm.channels.size(), pcm.frames() });
}

// the region [a, b) in one undo step
EditResult crop (EditSession& s, std::int64_t a, std::int64_t b)
{
    s.setSelection (a, b);
    return s.cropToSelection();
}

// the nearest integer to num / den (num, den > 0), exactly
std::int64_t nearest (std::int64_t num, std::int64_t den) { return (2 * num + den) / (2 * den); }

} // namespace

TEST_CASE ("slicing: equal slices are the nearest frames to k x length / count; the slices differ by one frame at most", "[editor][slicing][session]")
{
    auto pcm = tone (44100, 200000);
    EditSession s (neutral (*pcm), pcm);
    REQUIRE (crop (s, 1000, 1000 + 100003).ok());
    const std::int64_t start = 1000, len = 100003;
    for (int count : { 1, 2, 7, 16, 64 })
    {
        const auto r = s.sliceEqual (count);
        REQUIRE (r.ok());
        REQUIRE ((int) s.slices().size() == count - 1);
        std::int64_t prev = start, shortest = len, longest = 0;
        for (int k = 1; k < count; ++k)
        {
            const auto& m = s.sliceMarkers()[(std::size_t) k - 1];
            CHECK (m.frame == start + nearest (k * len, count));
            CHECK (m.detector == "equal");
            CHECK_FALSE (m.sensitivity.has_value());
            shortest = std::min (shortest, m.frame - prev);
            longest = std::max (longest, m.frame - prev);
            prev = m.frame;
        }
        shortest = std::min (shortest, start + len - prev);
        longest = std::max (longest, start + len - prev);
        CHECK (longest - shortest <= 1);
        // each slice's recipe is exactly [its marker, the next marker or the region end)
        const auto recipes = s.sliceRecipes();
        REQUIRE ((int) recipes.size() == count);
        for (std::size_t i = 0; i < recipes.size(); ++i)
        {
            CHECK (recipes[i].region.startFrame == (i == 0 ? start : s.slices()[i - 1]));
            CHECK (recipes[i].region.endFrame == (i + 1 < recipes.size() ? s.slices()[i] : start + len));
        }
    }
    // a length divisible by the count: equal to the frame
    REQUIRE (crop (s, 0, 96000).ok());
    REQUIRE (s.sliceEqual (8).ok());
    for (std::size_t k = 0; k < 7; ++k) CHECK (s.slices()[k] == (std::int64_t) (k + 1) * 12000);
    CHECK (s.undoLabel() == "Equal Slices");
    CHECK_FALSE (s.sliceEqual (0).ok());
    CHECK_FALSE (s.sliceEqual (96001).ok());
}

TEST_CASE ("slicing: a beat grid's marker k is the nearest frame to k x 60 x fs / (bpm x perBeat), without drift", "[editor][slicing][session]")
{
    // 170 BPM eighth notes at 44.1 kHz: 7782.35... frames, not a whole number; one minute (459 markers)
    {
        auto pcm = tone (44100, 44100 * 60 + 500);
        EditSession s (neutral (*pcm), pcm);
        REQUIRE (crop (s, 500, 500 + 44100 * 60).ok());
        REQUIRE (s.sliceBeatGrid (170.0, 2).ok());
        const std::int64_t num = 60 * 44100, den = 170 * 2, start = 500, end = 500 + 44100 * 60;
        std::int64_t k = 1, mismatches = 0;
        for (const auto& m : s.sliceMarkers())
        {
            if (m.frame != start + nearest (k * num, den) || m.detector != "beat_grid") ++mismatches;
            ++k;
        }
        CHECK (mismatches == 0);
        CHECK (start + nearest (k * num, den) >= end);   // the grid goes on to the region end
        CHECK (s.slices().size() == 339);                  // 60 s x 170 / 60 x 2 = 340 eighths: 339 markers inside
        CHECK (s.undoLabel() == "Beat Grid Slices");
    }
    // 120 BPM at 48 kHz: every 12,000 frames exactly; quarter notes every 24,000
    {
        auto pcm = tone (48000, 96000);
        EditSession s (neutral (*pcm), pcm);
        REQUIRE (s.sliceBeatGrid (120.0, 2).ok());
        REQUIRE (s.slices().size() == 7);
        for (std::size_t i = 0; i < 7; ++i) CHECK (s.slices()[i] == (std::int64_t) (i + 1) * 12000);
        REQUIRE (s.sliceBeatGrid (120.0, 1).ok());
        CHECK (s.slices() == std::vector<std::int64_t> { 24000, 48000, 72000 });
        // refused: no tempo, a division out of range; nothing changes
        const auto before = s.sliceMarkers();
        CHECK_FALSE (s.sliceBeatGrid (0.0).ok());
        CHECK_FALSE (s.sliceBeatGrid (120.0, 0).ok());
        CHECK (s.sliceMarkers() == before);
    }
}

TEST_CASE ("slicing: detection keeps the user's markers and markers with slices, and replaces its own (rule 4)", "[editor][slicing][session]")
{
    auto pcm = tone (48000, 96000);
    EditSession s (neutral (*pcm), pcm);
    REQUIRE (s.sliceEqual (4).ok());                     // 24000, 48000, 72000: equal
    REQUIRE (s.addSlice (30000).ok());                   // the user's
    REQUIRE (s.sliceMarkers()[1].frame == 30000);
    CHECK (s.sliceMarkers()[1].detector == "user");
    s.setSliceIds ({ std::nullopt, std::nullopt, std::nullopt, 77 });  // slice 3 (from the marker at 48000) was made
    const auto linked = s.sliceMarkers()[2];
    REQUIRE ((linked.frame == 48000 && linked.sliceId == 77));
    const auto beforeGrid = s.sliceMarkers();

    // the beat grid at 120 BPM (every 12000): its markers within 30 ms (1440 frames) of a kept marker are dropped
    REQUIRE (s.sliceBeatGrid (120.0, 2).ok());
    std::vector<std::int64_t> expect { 12000, 24000, 30000, 36000, 48000, 60000, 72000, 84000 };
    CHECK (s.slices() == expect);
    for (const auto& m : s.sliceMarkers())
    {
        if (m.frame == 30000) CHECK (m.detector == "user");
        else if (m.frame == 48000) CHECK ((m.detector == "equal" && m.sliceId == 77));   // kept as it was
        else CHECK (m.detector == "beat_grid");
    }
    // a grid marker 600 frames (12.5 ms) from a kept marker is dropped: 120 BPM from a region start at 600
    REQUIRE (crop (s, 600, 96000).ok());
    REQUIRE (s.sliceBeatGrid (120.0, 2).ok());
    auto has = [&] (std::int64_t f) { return std::find (s.slices().begin(), s.slices().end(), f) != s.slices().end(); };
    CHECK_FALSE (has (48600));
    CHECK ((has (36600) && has (60600) && has (30000) && has (48000)));
    REQUIRE (crop (s, 0, 96000).ok());

    // equal slicing and onsets keep them too
    REQUIRE (s.sliceEqual (2).ok());
    CHECK (s.slices() == std::vector<std::int64_t> { 30000, 48000 });   // 48000 is also the equal marker: one marker, the kept one
    CHECK (s.sliceMarkers()[1].sliceId == 77);

    // a marker with a slice is not removed, by Remove or by Clear; moving it keeps its link and makes it the user's
    const auto at48 = (std::size_t) 1;
    CHECK_FALSE (s.removeSlice (at48).ok());
    REQUIRE (s.clearSlices().ok());
    CHECK (s.slices() == std::vector<std::int64_t> { 48000 });
    REQUIRE (s.moveSlice (0, 50000).ok());
    CHECK ((s.sliceMarkers()[0].frame == 50000 && s.sliceMarkers()[0].sliceId == 77 && s.sliceMarkers()[0].detector == "user"));

    // undo restores every earlier state with its provenance
    REQUIRE (s.undo());   // the move
    REQUIRE (s.undo());   // the clear
    REQUIRE (s.undo());   // equal 2
    REQUIRE (s.undo());   // region 0..96000
    REQUIRE (s.undo());   // beat grid from 600
    REQUIRE (s.undo());   // region 600..96000
    CHECK (s.sliceMarkers() != beforeGrid);   // the first grid
    REQUIRE (s.undo());
    CHECK (s.sliceMarkers() == beforeGrid);   // equal, the user's 30000, 48000 with its slice
}

TEST_CASE ("slicing: onsets carry their method, sensitivity and strength; saved markers load without an undo step", "[editor][slicing][session]")
{
    br::Options o;
    o.seed = 77; o.pattern = 1; o.bpm = 172; o.humaniseMs = 3;
    const auto b = br::generate (o);
    auto pcm = std::make_shared<sv::render::SourcePcm>();
    pcm->sampleRate = b.rate;
    pcm->channels = b.pcm;
    EditSession s (neutral (*pcm), pcm);
    sv::dsp::OnsetParams p;
    p.sensitivity = 0.6;
    REQUIRE (s.detectSlices (p).changed);
    REQUIRE_FALSE (s.sliceMarkers().empty());
    for (const auto& m : s.sliceMarkers())
    {
        CHECK (m.detector == "tg.onset.flux/1");
        CHECK (m.sensitivity == 0.6);
        CHECK ((m.strength && *m.strength >= 0 && *m.strength <= 1));
    }
    // markers as saved with the sample: loaded as they are, no undo step; out of order or outside: refused
    EditSession t (neutral (*pcm), pcm);
    std::vector<SliceMarker> saved { { 1000, "user", {}, {}, 5 }, { 2000, "beat_grid", {}, {}, {} } };
    REQUIRE (t.loadSliceMarkers (saved).ok());
    CHECK (t.sliceMarkers() == saved);
    CHECK_FALSE (t.canUndo());
    CHECK_FALSE (t.slicesModified());
    CHECK (t.sliceIds() == std::vector<std::optional<std::int64_t>> { std::nullopt, 5, std::nullopt });
    t.setSliceIds ({ 9, 5, 6 });   // slices made: the region start's and the marker at 2000's
    CHECK (t.sliceIds() == std::vector<std::optional<std::int64_t>> { 9, 5, 6 });
    CHECK_FALSE (t.slicesModified());   // links are the library's, not an edit
    REQUIRE (t.addSlice (3000).ok());
    CHECK (t.slicesModified());
    t.markSlicesSaved();
    CHECK_FALSE (t.slicesModified());
    const auto good = t.sliceMarkers();
    std::vector<SliceMarker> bad { { 2000, "user", {}, {}, {} }, { 1000, "user", {}, {}, {} } };
    CHECK_FALSE (t.loadSliceMarkers (bad).ok());
    CHECK (t.sliceMarkers() == good);   // refused: nothing changed
}

TEST_CASE ("controller: Beat grid slices at the recipe's tempo, else the library's; refused without one", "[editor][controller][slicing]")
{
    auto pcm = tone (48000, 96000);
    EditorController c (neutral (*pcm), pcm);
    Command grid { "slices-detected", 1, 1, "50", {}, false };
    const auto none = c.apply (grid);
    CHECK (none.kind == Applied::Kind::refused);
    CHECK (c.session().slices().empty());
    c.setSourceTempo (120.0);
    CHECK (c.view().sourceBpm == 120.0);
    REQUIRE (c.apply (grid).kind == Applied::Kind::recipe);
    CHECK (c.session().slices().size() == 7);
    CHECK (c.view().history.back().first == "Detect 8 slices");
    CHECK (c.session().undoLabels().back() == "Detect 8 slices\tbeat grid");
    // Equal keeps the window's count; Transients takes the window's sensitivity
    Command equal { "slices-detected", 3, 2, "50", {}, false };
    REQUIRE (c.apply (equal).kind == Applied::Kind::recipe);
    CHECK (c.session().slices() == std::vector<std::int64_t> { 32000, 64000 });
    Command bad { "slices-detected", 3, 0, "loud", {}, false };
    CHECK (c.apply (bad).kind == Applied::Kind::refused);
}

TEST_CASE ("SV-BETA-006: a hit within the detector's 30 ms gap of the region start stays inside the first slice; stored and hand-placed markers do not move", "[editor][slicing][d57]")
{
    br::Options o;
    o.seed = 5; o.pattern = 1; o.bpm = 172;
    const auto b = br::generate (o);
    auto pcm = std::make_shared<sv::render::SourcePcm>();
    pcm->sampleRate = b.rate;
    pcm->channels = b.pcm;
    std::vector<const float*> ptr { pcm->channels[0].data(), pcm->channels[1].data() };
    const auto onsets = sv::dsp::detectOnsets ({ ptr.data(), 2, pcm->frames() }, b.rate);
    REQUIRE (onsets.size() > 6);
    const auto hit = onsets[4].frame, end = pcm->frames();
    const auto ms = [&] (double t) { return (std::int64_t) std::llround (t / 1000.0 * b.rate); };
    struct Case { std::int64_t before; bool ownSlice; };
    for (const auto& c : { Case { 0, false }, Case { 1, false }, Case { ms (29), false }, Case { ms (30), true }, Case { ms (31), true } })
    {
        INFO ("the hit is " << c.before << " frames after the region start");
        EditSession s (neutral (*pcm), pcm);
        REQUIRE (crop (s, hit - c.before, end).ok());
        REQUIRE (s.detectSlices().ok());
        CHECK ((std::find (s.slices().begin(), s.slices().end(), hit) != s.slices().end()) == c.ownSlice);
        const auto recipes = s.sliceRecipes();
        REQUIRE (recipes.size() == s.slices().size() + 1);
        CHECK (recipes[0].region.startFrame == hit - c.before);   // no audio is lost: the first slice starts where the region does
        CHECK (recipes[0].region.endFrame == (c.ownSlice ? hit : onsets[5].frame));
    }
    // stored markers load as they are, one frame after the start too; a new detection leaves the user's where they are
    EditSession t (neutral (*pcm), pcm);
    const std::vector<SliceMarker> saved { { 1, "tg.onset.flux/1", 0.95, 0.04, {} }, { 700, "user", {}, {}, {} }, { 30000, "tg.onset.flux/1", 0.5, 0.8, {} } };
    REQUIRE (t.loadSliceMarkers (saved).ok());
    CHECK (t.sliceMarkers() == saved);
    REQUIRE (t.detectSlices().ok());
    CHECK (std::find (t.slices().begin(), t.slices().end(), (std::int64_t) 700) != t.slices().end());
    REQUIRE (t.undo());
    CHECK (t.sliceMarkers() == saved);
}
