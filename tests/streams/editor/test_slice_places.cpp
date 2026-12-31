// Review 12, ruling 3: a break fitted by slices has a place of its own for every slice. The play position, the exchange while it plays (crop, A/B, another tempo), the crop itself, the file that an
// export or a drag writes, and the picture all use these places. Everything is hidden: RenderOptions::enableSlices is set here, by the test, and nowhere in the app.
// The places are worked out here from SLICEFIT-SPEC.md, and the sound is a ramp: every sample says which source frame it is.
#include "BreakGenerator.h"
#include "EditorTestSupport.h"
#include "sv/audio_io/PcmReader.h"
#include "sv/editor/Audition.h"
#include "sv/editor/EditSession.h"
#include "sv/editor/EditorDocument.h"
#include "sv/editor/SpectrogramLanes.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Renderer.h"
#include "sv/render/SliceStage.h"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <cmath>

using namespace sv::editor;
using namespace svtest::editor;
namespace rd = sv::render;
namespace rc = sv::recipe;
using sv::engine::AuditionEngine;
using Markers = std::vector<std::int64_t>;

namespace {

constexpr std::int64_t frames = 60000;
constexpr double scale = 1 << 17;
std::shared_ptr<rd::SourcePcm> ramp (int rate = 44100, int channels = 1)
{
    auto p = std::make_shared<rd::SourcePcm>();
    p->sampleRate = rate;
    p->channels.assign ((std::size_t) channels, std::vector<float> ((std::size_t) frames));
    for (auto& c : p->channels) for (std::int64_t i = 0; i < frames; ++i) c[(std::size_t) i] = (float) ((double) (i + 1) / scale);      // + 1: frame 0 is not silence
    return p;
}
rd::RenderOptions hidden() { rd::RenderOptions o; o.enableSlices = true; return o; }
const Markers cuts { 4000, 9001, 20000, 26500, 41000, 47003 };

rc::Recipe fitted (const rd::SourcePcm& p, double ratio, std::int64_t start = 0, std::int64_t end = frames, const Markers& markers = cuts)
{
    auto r = rc::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", rd::pcmHash (p), p.sampleRate, (int) p.channels.size(), p.frames() });
    r.region.startFrame = start; r.region.endFrame = end;
    rc::setSlices (r, rc::slicePointsOf (r.region, markers), 100, 100, rc::SliceTail::gap, rc::slicesMethod2);
    r.time.mode = rc::TimeMode::ratio; r.time.ratio = ratio; r.time.sourceBpm.reset(); r.time.targetBpm.reset();
    return r;
}

/** Where everything lies, from the specification. All in source frames and output frames of the source's rate. */
struct Places
{
    std::vector<std::int64_t> s, o;
    Places (const rc::Recipe& r, const Markers& markers)
    {
        s.push_back (r.region.startFrame);
        for (const auto m : markers) if (m > r.region.startFrame && m < r.region.endFrame) s.push_back (m);
        s.push_back (r.region.endFrame);
        for (const auto v : s) o.push_back ((std::int64_t) std::nearbyint ((double) (v - s[0]) * *r.time.ratio));
    }
    std::size_t slot (double out) const { std::size_t i = 0; while (i + 2 < o.size() && out >= (double) o[i + 1]) ++i; return i; }
    double sourceAt (double out) const { const auto i = slot (out); return (double) s[i] + std::min (out - (double) o[i], (double) (s[i + 1] - s[i])); }
    double outputOf (double from) const { if (from >= (double) s.back()) return (double) o.back(); /* the end of the source is the end of the render, as sliceStageOutputOf says */ std::size_t i = 0; while (i + 2 < s.size() && from >= (double) s[i + 1]) ++i; return (double) o[i] + std::min (from - (double) s[i], (double) (o[i + 1] - o[i])); }
    bool sounds (double out) const { const auto i = slot (out); return out - (double) o[i] < (double) std::min (s[i + 1] - s[i], o[i + 1] - o[i]) - 700; }          // not in a gap or in a fade (662 frames at most)
};

sv::engine::ClipPtr clipOf (const std::shared_ptr<rd::SourcePcm>& pcm, const rc::Recipe& r, double device)
{
    auto audio = rd::renderAudio (*pcm, r, hidden());
    REQUIRE (audio.ok());
    return makeAuditionClip (*audio, device, 1, timelineOf (r, pcm.get(), audio->frames()));      // what EditorDocument::processedClip does
}

} // namespace

TEST_CASE ("slice places: a clip says for every frame which place of the source it is, at the source's rate and at others", "[editor][slicefit][places]")
{
    const auto pcm = ramp();
    std::int64_t compared = 0, straight = 0;
    for (const double device : { 44100.0, 48000.0, 96000.0 })
        for (const double ratio : { 0.5, 0.8, 0.9, 1.0, 1.1, 1.25, 2.0 })
            for (const auto& [a, b] : { std::pair<std::int64_t, std::int64_t> { 0, frames }, { 5000, 50000 } })
            {
                INFO (device << " x" << ratio << " from " << a);
                const auto r = fitted (*pcm, ratio, a, b);
                const Places p (r, cuts);
                const auto clip = clipOf (pcm, r, device);
                const double k = device / 44100;
                CHECK (clip->timeline.source == pcm.get());
                CHECK (std::abs ((double) clip->frames() - (double) p.o.back() * k) <= 1.0);
                double worst = 0, heard = 0;
                for (std::int64_t i = 0; i < clip->frames(); ++i)
                {
                    const double out = (double) i / k, says = clip->timeline.at ((double) i);
                    worst = std::max (worst, std::abs (says - p.sourceAt (out)));
                    const auto j = p.slot (out);
                    if (! p.sounds (out) || out - (double) p.o[j] < 200 || (double) p.o[j + 1] - out < 400) continue;     // the resampler's own surroundings of a cut
                    heard = std::max (heard, std::abs ((double) clip->samples[(std::size_t) i] * scale - 1 - says));
                    straight += std::abs (says - ((double) a + out / ratio)) > 100;        // one speed for the whole sound would say another place
                    ++compared;
                }
                CHECK (worst < 1e-6);
                CHECK (heard < (device == 44100 ? 0.1 : 2.0));       // source frames; at another rate the resampler rings a little behind every cut
                for (std::size_t i = 0; i < p.s.size(); ++i) CHECK (std::abs (clip->timeline.placeOf ((double) p.s[i]) - (double) p.o[i] * k) < 1e-6);
            }
    CHECK (compared > 1000000);
    CHECK (straight > compared / 4);
    // a recipe that the stage refuses has no place, and says none
    auto bad = fitted (*pcm, 1.25);
    bad.region.reverse = true;
    CHECK (timelineOf (bad, pcm.get(), 1).source == nullptr);
    CHECK_FALSE (rd::sourceToOutputBoundary (bad, 100).has_value());
    CHECK_FALSE (rd::outputToSourceBoundary (bad, 100).has_value());
}

TEST_CASE ("slice places: while it plays, another crop, tempo or side takes over at the same place of the source, or at the next slice", "[editor][slicefit][places][d3]")
{
    const auto pcm = ramp();
    struct Kind { double ratio; std::int64_t a, b; };
    const std::vector<Kind> kinds { { 0, 0, frames }, { 1.25, 0, frames }, { 1.25, 2800, 52000 }, { 1.1, 0, frames }, { 0.8, 0, frames }, { 0.8, 4500, 45000 }, { 2.0, 0, frames }, { 1.0, 0, frames } };   // 0: B, the original. 2800 was 3000: that left 22.7 ms before the first cut (Review 13)
    struct Side { sv::engine::ClipPtr clip; std::optional<Places> p; };
    std::vector<Side> sides;
    for (const auto& k : kinds)
    {
        if (k.ratio == 0) { sides.push_back ({ EditorDocument::originalClip (*pcm, 44100, 2), std::nullopt }); continue; }
        const auto r = fitted (*pcm, k.ratio, k.a, k.b);
        sides.push_back ({ clipOf (pcm, r, 44100), Places (r, cuts) });
    }
    int checked = 0, inGap = 0, outside = 0, ended = 0;
    double worst = 0;
    for (std::size_t a = 0; a < sides.size(); ++a)
        for (std::size_t b = 0; b < sides.size(); ++b)
            for (std::int64_t start = 1000; start < sides[a].clip->frames() - 3000; start += 1777)
            {
                INFO (a << " to " << b << " at " << start + 512);
                AuditionEngine e;
                e.prepare (44100, 256);
                std::vector<float> l (256), r (256);
                float* out[2] { l.data(), r.data() };
                e.play (sides[a].clip, false, start);
                for (int i = 0; i < 2; ++i) e.process (out, 2, 256);
                const double at = (double) (start + 512);
                e.exchangeAtPlace (sides[b].clip, false, AuditionEngine::Place::source, AuditionEngine::Curve::equalPower);
                e.process (out, 2, 256);
                const double from = sides[a].p ? sides[a].p->sourceAt (at) : at;
                double to = sides[b].p ? sides[b].p->outputOf (from) : from;
                const bool sameMap = a == b;
                if (sameMap) to = at;                                    // the same clip again: not a frame is lost, also in a gap
                if (sides[b].p && (from < (double) sides[b].p->s.front() || from > (double) sides[b].p->s.back())) { to = 0; ++outside; }
                if (sides[a].p && ! sides[a].p->sounds (at)) ++inGap;
                if (to + 256 >= (double) sides[b].clip->frames() - 1) { ++ended; CHECK_FALSE (e.isPlaying()); continue; }        // that place is the end of the other one: nothing is left to hear
                CHECK (std::abs ((double) e.positionFrames() - (to + 256)) <= 1.0);
                // the sound itself, once the 5 ms fade is over (221 frames): frame 250 of the block
                const double now = std::nearbyint (to) + 250;
                if (now >= (double) sides[b].clip->frames()) continue;
                const double says = sides[b].clip->timeline.at (now);
                const float want = sides[b].clip->samples[(std::size_t) now];
                CHECK (l[250] == want);
                if (want != 0 && (! sides[b].p || sides[b].p->sounds (now))) { worst = std::max (worst, std::abs ((double) l[250] * scale - 1 - says)); ++checked; }
            }
    INFO (checked << " " << inGap << " " << outside);
    CHECK (checked > 800); CHECK (inGap > 200); CHECK (outside > 20); CHECK (ended > 0);
    CHECK (worst < 0.1);
}

TEST_CASE ("slice places: another crop keeps the cuts where they are, and a crop that grows finds the markers there again", "[editor][slicefit][places]")
{
    const auto pcm = ramp();
    EditSession s (fitted (*pcm, 1.25), pcm);
    REQUIRE (s.replaceSlices (cuts, "markers", "user").ok());
    const auto points = [&] { return *s.recipe().time.slicePoints; };
    const auto whole = rc::canonicalJson (s.recipe());
    REQUIRE (s.setStartMarker (5000).ok());
    CHECK (points() == Markers { 5000, 9001, 20000, 26500, 41000, 47003 });
    REQUIRE (s.setEndMarker (41000).ok());
    CHECK (points() == Markers { 5000, 9001, 20000, 26500 });
    CHECK (rd::checkRenderable (s.recipe(), hidden()).empty());
    CHECK (rd::renderAudio (*pcm, s.recipe(), hidden())->frames() == rd::outputFrames (s.recipe()));
    REQUIRE (s.setStartMarker (4500).ok());                       // 5000 was the edge of a crop, no cut
    CHECK (points() == Markers { 4500, 9001, 20000, 26500 });
    REQUIRE (s.resetRegion().ok());
    CHECK (rc::canonicalJson (s.recipe()) == whole);
    for (int i = 0; i < 4; ++i) REQUIRE (s.undo());
    CHECK (rc::canonicalJson (s.recipe()) == whole);
    // a drag over the markers and back changes nothing and is no step
    const auto steps = s.undoDepth();
    s.beginGesture ("drag");
    for (const std::int64_t at : { 100, 4000, 12000, 30000, 9001, 10, 0 }) REQUIRE (s.setStartMarker (at).ok());
    s.endGesture();
    CHECK (rc::canonicalJson (s.recipe()) == whole); CHECK (s.undoDepth() == steps);
    // a marker set later is no cut of this recipe, also after a crop: the recipe holds its own
    REQUIRE (s.addSlice (30000).ok());
    REQUIRE (s.setStartMarker (50).ok());
    CHECK (points() == Markers { 50, 4000, 9001, 20000, 26500, 41000, 47003 });
    // a crop with no cut in it has nothing to fit: refused when it is to sound, and said
    const auto before = rc::canonicalJson (s.recipe());
    const auto none = s.setStartMarker (48000);
    INFO ((none.errors.empty() ? std::string ("accepted") : none.errors[0].message));
    if (none.ok()) { CHECK (rd::checkRenderable (s.recipe(), hidden()).front().code == "slices_none"); }
    else CHECK (rc::canonicalJson (s.recipe()) == before);
    // a crop that leaves 5 ms of a slice: refused by its number, not joined to the next
    REQUIRE (s.setStartMarker (3800).ok());
    CHECK (rd::checkRenderable (s.recipe(), hidden()).front().code == "slices_short");
    CHECK (rd::checkRenderable (s.recipe(), hidden()).front().message.rfind ("slice 1 (", 0) == 0);
    // other recipes know nothing of this
    EditSession plain (rc::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", rd::pcmHash (*pcm), 44100, 1, frames }), pcm);
    REQUIRE (plain.setStartMarker (5000).ok());
    CHECK_FALSE (plain.recipe().time.slicePoints.has_value());
}

TEST_CASE ("slice places: one slice of a fitted break is that slice alone, whole, as a 1.0 recipe", "[editor][slicefit][places]")
{
    const auto pcm = ramp();
    auto r = fitted (*pcm, 1.25);
    r.level.gainDb = -6;
    EditSession s (r, pcm);
    REQUIRE (s.replaceSlices (cuts, "markers", "user").ok());
    const auto slices = s.sliceRecipes();
    REQUIRE (slices.size() == cuts.size() + 1);
    for (std::size_t i = 0; i < slices.size(); ++i)
    {
        CHECK (slices[i].schemaVersion == rc::currentSchemaVersion);
        CHECK (slices[i].time == rc::Time {});
        CHECK (slices[i].level.gainDb == -6);
        const auto made = EditorDocument::processedClip (pcm, slices[i], 44100, 5);          // without the hidden option
        REQUIRE (made.ok());
        CHECK ((*made)->frames() == slices[i].region.endFrame - slices[i].region.startFrame);
        CHECK ((*made)->timeline.at (10) == (double) slices[i].region.startFrame + 10);
    }
    CHECK (rc::usesSchema11 (s.recipe()));                       // the break itself is as it was
}

TEST_CASE ("slice places: the file that an export and a drag write holds every slice at the place that the play position says", "[editor][slicefit][places][render]")
{
    svtest::TempDir tmp;
    std::filesystem::create_directories (tmp.path / "library");
    std::filesystem::create_directories (tmp.path / "out");
    int starts = 0;
    for (const int channels : { 1, 2 })
        for (const double ratio : { 0.8, 1.1, 1.25 })
            for (const auto& [a, b] : { std::pair<std::int64_t, std::int64_t> { 0, frames }, { 5000, 50000 } })
            {
                const auto pcm = ramp (44100, channels);
                const auto r = fitted (*pcm, ratio, a, b);
                rd::MemoryPcmSource source (*pcm);
                rd::RenderSettings settings;
                settings.bitDepth = 32; settings.floatOutput = true;
                const auto done = rd::FileRenderer ({ tmp.path / "library" }, hidden()).render (source, r, settings, tmp.path / "out", {});
                REQUIRE (done.ok());
                const auto reader = sv::audio::PcmReader::open (done->file);
                REQUIRE (reader.ok());
                const auto written = rd::readAll (**reader);
                REQUIRE (written.ok());
                const auto clip = clipOf (pcm, r, 44100);
                const Places p (r, cuts);
                REQUIRE (written->frames() == clip->frames());
                bool same = true;
                for (int c = 0; c < channels; ++c) for (std::int64_t i = 0; i < clip->frames(); ++i) same = same && written->channels[(std::size_t) c][(std::size_t) i] == clip->samples[(std::size_t) (i * channels + c)];
                CHECK (same);                                                               // heard = written, bit for bit
                for (std::size_t i = 0; i + 1 < p.s.size(); ++i, ++starts)
                    CHECK ((double) written->channels[0][(std::size_t) p.o[i]] * scale - 1 == clip->timeline.at ((double) p.o[i]));
                // and with the switch off, as in the app: no file, and no sound
                CHECK_FALSE (rd::FileRenderer ({ tmp.path / "library" }).render (source, r, {}, tmp.path / "out", {}).ok());
                CHECK_FALSE (EditorDocument::processedClip (pcm, r, 44100, 1).ok());
            }
    CHECK (starts > 60);
}

TEST_CASE ("slice places: the spectrogram shows each slice where the waveform shows it", "[editor][slicefit][places][spectrogram]")
{
    // eight slices, each a tone of its own; columns of the picture against the original's
    auto pcm = std::make_shared<rd::SourcePcm>();
    const std::int64_t n = 8 * 16384;
    pcm->sampleRate = 44100;
    pcm->channels.assign (1, std::vector<float> ((std::size_t) n));
    for (std::int64_t i = 0; i < n; ++i) pcm->channels[0][(std::size_t) i] = (float) (0.5 * std::sin (2 * 3.14159265358979 * 300 * std::pow (1.5, (double) (i / 16384)) * (double) i / 44100));
    Markers markers;
    for (int i = 1; i < 8; ++i) markers.push_back (i * 16384);
    for (const double ratio : { 0.8, 1.25, 2.0 })
    {
        const auto r = fitted (*pcm, ratio, 0, n, markers);
        const auto audio = rd::renderAudio (*pcm, r, hidden());
        REQUIRE (audio.ok());
        auto out = std::make_shared<rd::SourcePcm>();
        out->sampleRate = 44100;
        out->channels.emplace_back (audio->channels[0].begin(), audio->channels[0].end());
        SpectroSide side { out, "processed", false, 0, n, rd::timelineRatio (r), false, rd::slicePlaces (r) }, original { pcm, "original" };
        REQUIRE (side.slices.size() == 8);
        const SpectroRequest q { 0, (double) n, 256, 96, -1, 20.0 };
        const auto lane = computeSpectroLane (side, q), want = computeSpectroLane (original, q);
        const auto peak = [] (const SpectroLane& x, int c) { const auto* d = x.db.data() + (std::ptrdiff_t) c * x.bands; return (int) (std::max_element (d, d + x.bands) - d); };
        int right = 0, seen = 0, empty = 0;
        for (int c = 0; c < 256; ++c)
        {
            const int in = c % 32;                                                          // 32 columns a slice, 512 frames each
            if (ratio < 1 && in >= 27) { empty += peak (lane, c) == 0 && lane.db[(std::size_t) c * 96] <= spectroFloorDb; continue; }     // cut away: nothing there to show
            if (in < 6 || in > 20) continue;                                                // the windows reach over the edges
            ++seen; right += std::abs (peak (lane, c) - peak (want, c)) <= 1;
        }
        INFO ("x" << ratio << ": " << right << " of " << seen);
        CHECK (right == seen); CHECK (seen == 120);
        CHECK (empty == (ratio < 1 ? 40 : 0));
        side.slices.clear();                                                                // one speed for the whole sound: what it was
        const auto old = computeSpectroLane (side, q);
        int wrong = 0;
        for (int c = 0; c < 256; ++c) wrong += (c % 32 >= 6 && c % 32 <= 20) && std::abs (peak (old, c) - peak (want, c)) > 1;
        if (ratio == 2.0) CHECK (wrong > 0);                                               // equal slices start at the same places either way: only their insides tell
    }
}
