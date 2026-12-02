// Breakbeat slicing: tg.onset.flux/1 on generated breaks with annotated hits (BreakGenerator.h).
// Detection is scored one-to-one within +/-10 ms; the timing of matched onsets is reported as
// absolute error percentiles. Set 1 was used to choose the parameters; set 2 (other seeds, tempos and
// timing) is held out and only reported. The limits below are regression guards set under the
// values measured on 2 December 2026 (see docs/research/editor/SLICING-EVALUATION.md), not
// acceptance criteria.
#include "BreakGenerator.h"
#include "sv/dsp/Onsets.h"
#include <catch2/catch_test_macros.hpp>
#include <set>
#include <sstream>

using namespace sv::dsp;
namespace br = svtest::breaks;

namespace {

struct Result { br::Score raw, snapped; std::string perBreak; };

Result evaluate (int set, double toleranceMs)
{
    Result res;
    std::ostringstream lines;
    for (const auto& b : br::evaluationSet (set))
    {
        std::vector<const float*> ptrs;
        for (const auto& c : b.pcm) ptrs.push_back (c.data());
        const PlanarView v { ptrs.data(), (int) ptrs.size(), (std::int64_t) b.pcm[0].size() };
        const auto onsets = detectOnsets (v, b.rate);
        std::vector<std::int64_t> raw, snapped;
        for (const auto& o : onsets)
        {
            raw.push_back (o.frame);
            snapped.push_back (snapBackToZeroCrossing (v, o.frame, (std::int64_t) (0.0003 * b.rate)));
        }
        const auto s = br::score (raw, b.onsets, b.rate, toleranceMs);
        res.raw.add (s);
        res.snapped.add (br::score (snapped, b.onsets, b.rate, toleranceMs));
        lines << "  " << b.name << ": " << s.truePositives << "/" << b.onsets.size() << " found, " << s.falsePositives << " extra\n";
    }
    res.perBreak = lines.str();
    return res;
}

std::string summary (const char* label, const br::Score& s)
{
    std::ostringstream o;
    o << label << ": P " << s.precision() << ", R " << s.recall() << ", F " << s.f() << " (TP " << s.truePositives << ", FP " << s.falsePositives
      << ", FN " << s.falseNegatives << "); |error| median " << s.absErrorPercentileMs (0.5) << " ms, 95th " << s.absErrorPercentileMs (0.95)
      << " ms, max " << s.absErrorPercentileMs (1.0) << " ms; within 1 ms " << s.fractionWithinMs (1.0);
    return o.str();
}

} // namespace

TEST_CASE ("break slicing: onsets found within 10 ms on generated breaks (tuning and held-out sets)", "[editor][slicing]")
{
    const auto tuning = evaluate (1, 10.0);
    const auto heldOut = evaluate (2, 10.0);
    WARN (summary ("tuning set, raw", tuning.raw) << "\n" << summary ("tuning set, snapped", tuning.snapped) << "\n"
          << summary ("held-out set, raw", heldOut.raw) << "\n" << summary ("held-out set, snapped", heldOut.snapped) << "\n"
          << "held-out per break:\n" << heldOut.perBreak);
    // measured 2 Dec 2026 (GCC 13.3, x86-64): tuning F 0.976, held-out F 0.981; |error| median 0.34 / 0.36 ms,
    // 95th 0.48 ms, 99.4 % within 1 ms; snapped median 0.36 / 0.39 ms
    for (const auto* r : { &tuning, &heldOut })
    {
        CHECK (r->raw.f() >= 0.96);
        CHECK (r->raw.absErrorPercentileMs (0.5) <= 0.45);
        CHECK (r->raw.absErrorPercentileMs (0.95) <= 0.8);
        CHECK (r->raw.fractionWithinMs (1.0) >= 0.98);
        CHECK (r->snapped.f() >= 0.96);
        CHECK (r->snapped.absErrorPercentileMs (0.5) <= 0.5);
    }
}

#include "sv/editor/EditSession.h"
#include "sv/render/Render.h"

TEST_CASE ("virtual slices: one recipe per slice; rendering them in turn gives the region back exactly", "[editor][slicing][session]")
{
    br::Options o;
    o.seed = 77; o.pattern = 1; o.bpm = 172; o.humaniseMs = 3;
    const auto b = br::generate (o);
    auto pcm = std::make_shared<sv::render::SourcePcm>();
    pcm->sampleRate = b.rate;
    pcm->channels = b.pcm;
    const auto base = sv::recipe::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", sv::render::pcmAudioHash (*pcm), b.rate, 2, pcm->frames() });
    sv::editor::EditSession s (base, pcm);
    const auto snapBack = (std::int64_t) (0.0003 * b.rate);
    const auto r = s.detectSlices ({}, snapBack);
    REQUIRE (r.changed);
    // the slices are the break's hits (the first hit starts after the region start, so it is a slice too)
    const auto sc = br::score (s.slices(), b.onsets, b.rate, 10.0);
    INFO ("found " << sc.truePositives << " of " << b.onsets.size() << ", " << sc.falsePositives << " extra");
    CHECK (sc.f() >= 0.95);
    std::vector<const float*> ptrs { pcm->channels[0].data(), pcm->channels[1].data() };
    const sv::dsp::PlanarView v { ptrs.data(), 2, pcm->frames() };
    // every slice start is a zero crossing, unless none was within 0.3 ms before the onset
    for (auto p : s.slices()) CHECK ((isZeroCrossing (v, p, Slope::any) || p == snapBackToZeroCrossing (v, p, snapBack)));
    CHECK (s.undoLabel() == "Detect Slices");

    // editing slices is undoable; slices outside the region are refused
    const auto detected = s.slices();
    CHECK (s.removeSlice (0).changed);
    CHECK (s.slices().size() == detected.size() - 1);
    CHECK_FALSE (s.addSlice (0).ok());
    CHECK_FALSE (s.addSlice (pcm->frames()).ok());
    CHECK (s.undo());
    CHECK (s.slices() == detected);
    CHECK (s.undo());
    CHECK (s.slices().empty());
    CHECK (s.redo());
    CHECK (s.slices() == detected);

    // virtual slices: valid recipes covering the region without gap or overlap ...
    s.setFadeOut (200, sv::recipe::Curve::linear);
    s.setFadeOut (0, sv::recipe::Curve::linear);
    const auto recipes = s.sliceRecipes();
    REQUIRE (recipes.size() == detected.size() + 1);
    std::int64_t expectStart = 0;
    std::vector<std::vector<double>> joined (2);
    for (const auto& rr : recipes)
    {
        REQUIRE (sv::recipe::validate (rr).empty());
        CHECK (rr.region.startFrame == expectStart);
        expectStart = rr.region.endFrame;
        const auto out = sv::render::renderAudio (*pcm, rr);
        REQUIRE (out.ok());
        for (int c = 0; c < 2; ++c) joined[(std::size_t) c].insert (joined[(std::size_t) c].end(), out.value().channels[(std::size_t) c].begin(), out.value().channels[(std::size_t) c].end());
    }
    CHECK (expectStart == pcm->frames());
    // ... and rendered one after another they are the whole region, sample for sample
    const auto whole = sv::render::renderAudio (*pcm, s.recipe());
    REQUIRE (whole.ok());
    CHECK (joined == whole.value().channels);
    // each slice is its own recipe hash (its own virtual sample)
    std::set<std::string> hashes;
    for (const auto& rr : recipes) hashes.insert (sv::recipe::recipeHash (rr));
    CHECK (hashes.size() == recipes.size());
}
