#include "sv/render/SliceStage.h"
#include "sv/dsp/SliceFit.h"
#include "sv/recipe/RecipeIO.h"
#include <algorithm>
#include <cstdio>

namespace sv::render {

using namespace sv::recipe;

namespace {

static_assert (maxSlicePoints == (std::size_t) dsp::sliceFitMaxSlices);
static_assert (slicesMethod == dsp::sliceFitMethod && slicesMethod2 == dsp::sliceFitMethod2);

dsp::SliceFitRequest requestOf (const Recipe& r)     // of a valid slice recipe
{
    dsp::SliceFitRequest q;
    q.sampleRate = r.source.sampleRate;
    q.frames = r.region.endFrame - r.region.startFrame;
    q.ratio = r.time.mode == TimeMode::ratio ? *r.time.ratio : *r.time.sourceBpm / *r.time.targetBpm;
    q.starts = *r.time.slicePoints;
    for (auto& p : q.starts) p -= r.region.startFrame;
    q.tail = *r.time.tail == SliceTail::repeat ? dsp::SliceTail::repeat : dsp::SliceTail::gap;
    q.version = r.engine.algorithms.stretcher == std::optional<std::string> (std::string (slicesMethod2)) ? 2 : 1;
    return q;
}

std::optional<dsp::SliceFitPlan> planOf (const Recipe& r)
{
    if (! checkSliceStage (r).empty()) return std::nullopt;
    return *dsp::planSliceFit (requestOf (r));
}

// Rule of use tg.slicefit.use/2 (Review 12, ruling 2; Review 13, ruling 4): what is too short is named and refused, never worked round
std::optional<Error> shortSliceError (const dsp::SliceFitRequest& q, const dsp::SliceFitPlan& plan)
{
    if (q.version != 2) return std::nullopt;
    auto bad = dsp::sliceFitTooShortForGap (plan, q.sampleRate);
    for (const auto i : dsp::sliceFitTouchedAttacks (plan, q.sampleRate))
        if (std::find (bad.begin(), bad.end(), i) == bad.end()) bad.push_back (i);
    if (bad.empty()) return std::nullopt;
    std::sort (bad.begin(), bad.end());
    const auto i = bad[0];
    const auto& c = plan.slices[i];
    const bool cut = c.slot < c.material;
    const double rate = (double) q.sampleRate, ms = (double) (c.sounding * 10000 / q.sampleRate) / 10;      // rounded down: 24.99 ms must not read as 25.0
    char text[320];
    std::snprintf (text, sizeof text, "slice %zu (%.3f s from the start of the sound) is too short for this tempo: it is %.1f ms long%s and needs at least %d ms, %s", i + 1, (double) c.source / rate, ms,
                   cut ? " at the new tempo" : "", cut ? 13 : (int) dsp::sliceFitGapMinimumMs, cut ? "so that its fade does not reach into its first 10 ms" : "because it fades out before a gap");
    std::string why (text);
    if (const auto more = bad.size() - 1; more > 0) why += " (and " + std::to_string (more) + (more == 1 ? " more slice" : " more slices") + ")";
    why += i == 0 ? ". Move or remove the marker after it" : i + 1 == plan.slices.size() ? ". Move or remove its marker" : ". Move or remove its marker or the next one";
    why += ", or keep the original tempo";
    return Error { cut ? "slices_attack" : "slices_short", why };
}

} // namespace

std::vector<Error> checkSliceStage (const Recipe& r)
{
    std::vector<Error> out;
    for (const auto& d : validate (r)) out.push_back ({ "invalid_recipe", (d.path.empty() ? "" : d.path + ": ") + d.message });
    if (! out.empty()) return out;
    if (r.time.algorithm != TimeAlgorithm::slices) return { { "unsupported_stage", "this recipe does not use slices" } };
    auto together = [&] (const char* what) { out.push_back ({ "slices_combination", std::string ("Break to tempo by slices does not work together with ") + what + " yet" }); };
    if (r.region.reverse) together ("reverse");
    if (r.pitch.transposeSemitones != 0 || r.pitch.fineCents != 0) together ("a pitch change");
    if (r.loop.enabled) together ("a loop");
    if (! out.empty()) return out;
    const auto request = requestOf (r);
    if (const auto plan = dsp::planSliceFit (request); ! plan) out.push_back (plan.error());
    else if (auto why = shortSliceError (request, *plan)) out.push_back (*std::move (why));
    return out;
}

bool sliceRatioQualified (const Recipe& r)
{
    if (! checkSliceStage (r).empty()) return false;
    const auto q = requestOf (r);
    return q.version == 2 && q.tail == dsp::SliceTail::gap && q.ratio >= dsp::sliceFitQualifiedMinRatio && q.ratio <= dsp::sliceFitQualifiedMaxRatio;
}

std::optional<std::int64_t> sliceStageFrames (const Recipe& r)
{
    const auto plan = planOf (r);
    if (! plan) return std::nullopt;
    return plan->outputFrames;
}

Result<void> applySliceStage (const Recipe& r, std::vector<std::vector<double>>& channels, std::vector<std::string>& methods, CancelCheck cancelled)
{
    if (const auto why = checkSliceStage (r); ! why.empty()) return why.front();
    const auto request = requestOf (r);
    if (auto done = dsp::applySliceFit (request, channels, channels, cancelled.poll, cancelled.context); ! done) return done.error();
    if (request.ratio != 1.0) methods.emplace_back (request.version == 2 ? dsp::sliceFitMethod2 : dsp::sliceFitMethod);
    return {};
}

std::vector<SlicePlace> slicePlaces (const Recipe& r)
{
    std::vector<SlicePlace> out;
    if (const auto plan = planOf (r))
        for (const auto& c : plan->slices) out.push_back ({ r.region.startFrame + c.source, c.material, c.output, c.slot });
    return out;
}

std::optional<std::int64_t> sliceStageOutputOf (const Recipe& r, std::int64_t p)
{
    const auto plan = planOf (r);
    const auto s = p - r.region.startFrame;
    if (! plan || s < 0 || s > plan->frames) return std::nullopt;
    if (s == plan->frames) return plan->outputFrames;
    const auto at = std::prev (std::upper_bound (plan->slices.begin(), plan->slices.end(), s, [] (std::int64_t v, const dsp::SliceFitSlice& c) { return v < c.source; }));
    return at->output + std::min (s - at->source, at->slot);
}

std::optional<std::int64_t> sliceStageSourceOf (const Recipe& r, std::int64_t o)
{
    const auto plan = planOf (r);
    if (! plan || o < 0 || o > plan->outputFrames) return std::nullopt;
    if (o == plan->outputFrames) return r.region.endFrame;
    const auto at = std::prev (std::upper_bound (plan->slices.begin(), plan->slices.end(), o, [] (std::int64_t v, const dsp::SliceFitSlice& c) { return v < c.output; }));
    return r.region.startFrame + at->source + std::min (o - at->output, at->material);
}

} // namespace sv::render
