// Stage 5b, time. The length and the positions are here for every algorithm; the algorithms themselves are in sv_dsp.
#include "TimeStage.h"
#include "sv/dsp/AkaiStretch.h"
#include "sv/render/SliceStage.h"
#include "sv/recipe/NumberText.h"
#include <cmath>
#include <cstdio>

namespace sv::render {

using namespace sv::recipe;

namespace {

double repitch (const Recipe& r) { return r.pitch.mode == PitchMode::repitch ? pitchRatio (r) : 1.0; }

std::optional<dsp::AkaiMode> akaiMode (const Time& t)
{
    switch (t.algorithm.value_or (TimeAlgorithm::transparent))   // the schema's default
    {
        case TimeAlgorithm::akaiClassic: return dsp::AkaiMode::classic;
        case TimeAlgorithm::akaiRevised: return dsp::AkaiMode::revised;
        case TimeAlgorithm::akaiHard: return dsp::AkaiMode::hard;
        case TimeAlgorithm::transparent: case TimeAlgorithm::akaizer: case TimeAlgorithm::slices: break;
    }
    return std::nullopt;
}

std::string times (double x) { char b[32]; std::snprintf (b, sizeof b, "%.4g", x); return b; }

} // namespace

std::int64_t repitchedFrames (const Recipe& r)
{
    const auto n = r.region.endFrame - r.region.startFrame;
    const double rho = pitchRatio (r);
    return rho == 1.0 ? n : (std::int64_t) std::nearbyint ((double) n / rho);
}

double timeRatio (const Recipe& r)
{
    const auto& t = r.time;
    switch (t.mode)
    {
        case TimeMode::none: break;
        case TimeMode::ratio: return t.ratio.value_or (1.0);
        case TimeMode::bpmSync: if (t.sourceBpm && t.targetBpm && *t.targetBpm > 0) return *t.sourceBpm * repitch (r) / *t.targetBpm; break;
        case TimeMode::fitFrames: if (const auto n = repitchedFrames (r); t.targetFrames && n > 0) return (double) *t.targetFrames / (double) n; break;
    }
    return 1.0;
}

double toOutputOffset (const Recipe& r, std::int64_t offset)
{
    const auto& t = r.time;
    const double o = (double) offset, n = (double) (r.region.endFrame - r.region.startFrame);
    // one rounding only: the exact length where the numbers allow it (a repitched loop lands on its tempo to the frame)
    if (t.mode == TimeMode::bpmSync && t.sourceBpm && t.targetBpm && *t.targetBpm > 0 && r.pitch.mode == PitchMode::repitch)
        return o * *t.sourceBpm / *t.targetBpm;
    if (t.mode == TimeMode::fitFrames && t.targetFrames && n > 0)
        return o == n ? (double) *t.targetFrames : o * (double) *t.targetFrames / n;
    return o * timeRatio (r) / repitch (r);
}

double toRegionOffset (const Recipe& r, std::int64_t outputOffset)
{
    const auto& t = r.time;
    const double o = (double) outputOffset, n = (double) (r.region.endFrame - r.region.startFrame);
    if (t.mode == TimeMode::bpmSync && t.sourceBpm && t.targetBpm && *t.sourceBpm > 0 && r.pitch.mode == PitchMode::repitch)
        return o * *t.targetBpm / *t.sourceBpm;
    if (t.mode == TimeMode::fitFrames && t.targetFrames && *t.targetFrames > 0) return o * n / (double) *t.targetFrames;
    return o * repitch (r) / timeRatio (r);
}

std::vector<Error> checkTimeStage (const Recipe& r, const RenderOptions& options)
{
    std::vector<Error> out;
    if (r.time.mode == TimeMode::none) return out;
    const std::string version (rendererVersion);
    const auto algorithm = r.time.algorithm.value_or (TimeAlgorithm::transparent);
    if (algorithm == TimeAlgorithm::transparent)
        return { { "unsupported_stage", "transparent time stretching (stage 5b) is not implemented in renderer " + version + ": no stretcher has passed its quality test" } };
    if (algorithm == TimeAlgorithm::akaizer)
        return { { "unsupported_stage", "the akaizer time stretch (stage 5b) is not implemented in renderer " + version + ": its licence is not cleared" } };
    if (algorithm == TimeAlgorithm::slices && options.enableSlices) return checkSliceStage (r);
    if (algorithm == TimeAlgorithm::slices)                      // recipe 1.1 (ADR-0041): hidden
        return { { "unsupported_stage", "break to tempo by slices (stage 5b) is not implemented in renderer " + version } };
    if (! r.time.akai || ! r.time.akai->cycleLength)
        out.push_back ({ "akai_cycle_missing", "the Classic Akai style stretch needs time.akai.cycle_length; there is no hidden default" });
    if (r.time.akai && r.time.akai->cycleFreq.value_or (0) != 0)
        out.push_back ({ "unsupported_stage", "time.akai.cycle_freq belongs to the akaizer stretch, which is not implemented; set it to 0" });
    if (const double t = timeRatio (r); ! (t >= dsp::akaiMinRatio && t <= dsp::akaiMaxRatio))
        out.push_back ({ "time_ratio_out_of_range", "the Classic Akai style stretch works from \xc3\x97" "0.25 to \xc3\x97" "4 of the length; this is \xc3\x97" + times (t) });
    else if (outputFrames (r) < 1) out.push_back ({ "empty_output", "the stretched region would have no frames" });
    return out;
}

std::optional<Error> applyTimeStage (RenderedAudio& audio, const Recipe& r, CancelCheck cancelled)
{
    if (r.time.mode == TimeMode::none) return std::nullopt;
    if (r.time.algorithm == TimeAlgorithm::slices)
    {
        if (auto done = applySliceStage (r, audio.channels, audio.methods, cancelled); ! done) return done.error();
        return std::nullopt;
    }
    const double ratio = timeRatio (r);
    const std::int64_t in = audio.frames(), frames = outputFrames (r);
    if (ratio == 1.0 && frames == in) return std::nullopt;       // no stretch asked for: the audio stays as it is
    const auto mode = akaiMode (r.time);                         // checkTimeStage refused every other algorithm
    dsp::AkaiStretcher stretcher (*mode, (int) *r.time.akai->cycleLength);
    stretcher.cancelled = [cancelled] { return cancelled(); };
    std::vector<std::vector<double>> next (audio.channels.size(), std::vector<double> ((std::size_t) frames));
    std::vector<const double*> from;
    std::vector<double*> to;
    for (const auto& c : audio.channels) from.push_back (c.data());
    for (auto& c : next) to.push_back (c.data());
    dsp::StretchRequest q;
    q.sampleRate = audio.sampleRate;
    q.channels = (int) audio.channels.size();
    q.timeRatio = ratio;
    if (! stretcher.process (q, from.data(), in, to.data(), frames, nullptr))
        return cancelled() ? Error { "cancelled", "the render was cancelled" } : Error { "unsupported_stage", "the time stretch refused this audio" };
    audio.channels = std::move (next);
    audio.methods.emplace_back (dsp::akaiMethod (*mode));
    return std::nullopt;
}

} // namespace sv::render
