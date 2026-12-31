// The pure renderer core (no file system, no clock, no globals).
#include "sv/render/Render.h"
#include "TimeStage.h"
#include "FilterStage.h"
#include "TransientStage.h"
#include "sv/render/SliceStage.h"
#include "sv/core/Hash.h"
#include "sv/dsp/DetMath.h"
#include "sv/dsp/Eq.h"
#include "sv/dsp/StereoWidth.h"
#include "sv/dsp/Vintage.h"
#include "sv/dsp/Fades.h"
#include "sv/dsp/LoopCrossfade.h"
#include "sv/dsp/Loudness.h"
#include "sv/dsp/TruePeak.h"
#include "sv/recipe/NumberText.h"
#include "sv/recipe/RecipeIO.h"
#include <CDSPResampler.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace sv::render {

using namespace sv::recipe;

std::string pcmHash (const SourcePcm& pcm)
{
    const int ch = (int) pcm.channels.size();
    Xxh3Stream h;
    const std::string header = "sv-pcm-f32le/1:" + std::to_string (pcm.sampleRate) + ":" + std::to_string (ch);
    h.update (header.data(), header.size());
    const std::int64_t frames = pcm.frames();
    constexpr std::int64_t block = 8192;
    std::vector<std::uint8_t> buf ((std::size_t) (block * std::max (ch, 1) * 4));
    for (std::int64_t start = 0; start < frames; start += block)
    {
        const std::int64_t n = std::min (block, frames - start);
        std::size_t o = 0;
        for (std::int64_t i = 0; i < n; ++i)
            for (int c = 0; c < ch; ++c)
            {
                std::uint32_t u;
                std::memcpy (&u, &pcm.channels[(std::size_t) c][(std::size_t) (start + i)], 4);
                buf[o++] = (std::uint8_t) u; buf[o++] = (std::uint8_t) (u >> 8);
                buf[o++] = (std::uint8_t) (u >> 16); buf[o++] = (std::uint8_t) (u >> 24);
            }
        h.update (buf.data(), o);
    }
    return "xxh3-128:" + h.digest().hex();
}

double pitchRatio (const Recipe& r)
{
    const double semitones = (double) r.pitch.transposeSemitones + r.pitch.fineCents / 100.0;
    return semitones == 0 ? 1.0 : dsp::det::exp (semitones / 12.0 * dsp::det::ln2);
}

namespace { bool usesSlices (const Recipe& r) { return r.time.mode != TimeMode::none && r.time.algorithm == TimeAlgorithm::slices; } }

std::int64_t outputFrames (const Recipe& r)
{
    if (r.time.mode == TimeMode::none) return repitchedFrames (r);
    if (usesSlices (r)) if (const auto n = sliceStageFrames (r)) return *n;
    return (std::int64_t) std::nearbyint (toOutputOffset (r, r.region.endFrame - r.region.startFrame));
}

double timelineRatio (const Recipe& r) { return pitchRatio (r) / timeRatio (r); }

namespace {
/** A length or an offset in source frames, in output frames. */
std::int64_t toOutputFrames (const Recipe& r, std::int64_t source)
{
    if (r.time.mode != TimeMode::none) return (std::int64_t) std::nearbyint (toOutputOffset (r, source));
    const double rho = pitchRatio (r);
    return rho == 1.0 ? source : (std::int64_t) std::nearbyint ((double) source / rho);
}
} // namespace

std::optional<std::int64_t> sourceToOutputBoundary (const Recipe& r, std::int64_t p)
{
    if (p < r.region.startFrame || p > r.region.endFrame) return std::nullopt;
    if (usesSlices (r)) return sliceStageOutputOf (r, p);     // slice by slice, never in proportion: no place when the stage refuses the recipe
    const auto o = r.region.reverse ? r.region.endFrame - p : p - r.region.startFrame;
    return toOutputFrames (r, o);
}

std::optional<std::int64_t> outputToSourceBoundary (const Recipe& r, std::int64_t o)
{
    if (o < 0 || o > outputFrames (r)) return std::nullopt;
    if (usesSlices (r)) return sliceStageSourceOf (r, o);
    const double rho = pitchRatio (r);
    const auto length = r.region.endFrame - r.region.startFrame;
    const auto rel = r.time.mode != TimeMode::none ? std::min<std::int64_t> (length, (std::int64_t) std::nearbyint (toRegionOffset (r, o)))
                     : rho == 1.0 ? o : std::min<std::int64_t> (length, (std::int64_t) std::nearbyint ((double) o * rho));
    return r.region.reverse ? r.region.endFrame - rel : r.region.startFrame + rel;
}

contracts::SampleMetadata recipeMetadata (const Recipe& r, std::optional<int> sourceRoot)
{
    contracts::SampleMetadata m;
    // A field (or the whole object) a stored recipe lacks means true: schema/recipe.schema.json's defaults. The recipe
    // itself keeps it absent, so its canonical text and hash never change.
    const auto wanted = r.metadataOut.value_or (MetadataOut {});
    if (wanted.writeLoopPoints.value_or (true) && r.loop.enabled && r.loop.startFrame && r.loop.endFrame)
    {
        const auto a = sourceToOutputBoundary (r, *r.loop.startFrame), b = sourceToOutputBoundary (r, *r.loop.endFrame);
        if (a && b)
        {
            m.loop = std::make_pair (std::min (*a, *b), std::max (*a, *b));
            m.loopType = r.loop.mode.value_or (LoopMode::forward) == LoopMode::pingPong ? 1 : 0;
        }
    }
    std::optional<std::int64_t> root;
    if (r.pitch.rootNote.hasValue()) root = r.pitch.rootNote.value->midi;
    else if (sourceRoot) root = *sourceRoot;
    if (wanted.writeRootNote.value_or (true) && root)
        if (const auto note = *root + r.pitch.transposeSemitones; note >= 0 && note <= 127) m.rootMidi = (std::uint32_t) note;
    return m;
}

namespace {

bool compatibleVersion (std::string_view v)
{
    for (auto c : compatibleRenderVersions) if (c == v) return true;
    return false;
}

dsp::FadeCurve fadeCurve (Curve c)
{
    switch (c)
    {
        case Curve::linear: return dsp::FadeCurve::linear;
        case Curve::equalPower: return dsp::FadeCurve::equalPower;
        case Curve::exponential: return dsp::FadeCurve::exponential;
        case Curve::logarithmic: return dsp::FadeCurve::logarithmic;
        case Curve::sCurve: return dsp::FadeCurve::sCurve;
    }
    return dsp::FadeCurve::linear;
}

/** tg.channels/1 mono_sum: (1/C) sum over channels, as sum in channel order from 0.0, then / C. */
std::vector<double> monoSumOf (const std::vector<std::vector<double>>& c)
{
    std::vector<double> m (c[0].size(), 0.0);
    for (const auto& chan : c) for (std::size_t i = 0; i < m.size(); ++i) m[i] += chan[i];
    for (auto& v : m) v /= (double) c.size();
    return m;
}

Error combined (const std::vector<Error>& errors)
{
    Error e = errors.front();
    for (std::size_t i = 1; i < errors.size(); ++i) e.message += "; " + errors[i].message;
    return e;
}

} // namespace

std::int64_t channelsOut (const Recipe& r)
{
    switch (r.channels.mode)
    {
        case ChannelMode::monoSum: case ChannelMode::left: case ChannelMode::right: case ChannelMode::mid: case ChannelMode::side: return 1;
        case ChannelMode::monoToStereo: return 2;
        default: return r.source.channels;
    }
}

std::string_view keyVersion (const Recipe& r) { return pitchRatio (r) != 1.0 ? resamplingRendererVersion : rendererVersion; }   // stage 5a's own condition
std::string_view conversionKeyVersion (int sourceRate, int targetRate) { return sourceRate != targetRate ? resamplingRendererVersion : rendererVersion; }

std::vector<Error> checkRenderable (const Recipe& r, const RenderOptions& options)
{
    std::vector<Error> out;
    for (const auto& d : validate (r))
        out.push_back ({ "invalid_recipe", (d.path.empty() ? "" : d.path + ": ") + d.message });
    if (! out.empty()) return out;

    if (! compatibleVersion (r.engine.renderVersion) && ! options.acceptVersionMismatch)
        out.push_back ({ "render_version_mismatch", "the recipe was authored for renderer " + r.engine.renderVersion
                                                    + "; this is renderer " + std::string (rendererVersion)
                                                    + ", which does not reproduce it exactly (warn the user first)" });
    auto unsupported = [&] (const std::string& what)
    { out.push_back ({ "unsupported_stage", what + " is not implemented in renderer " + std::string (rendererVersion) }); };

    const bool proposed = options.enableProposedMethods;
    auto unreviewed = [&] (const std::string& what)
    { out.push_back ({ "unsupported_stage", what + " is defined (DSP-SPECIFICATIONS.md) but not yet reviewed; refused unless proposed methods are enabled" }); };
    if (r.region.dcRemove.value_or (false) && ! proposed) unreviewed ("DC removal (stage 3, tg.dc-remove/1)");
    // stage 3b, tg.channels/1: refused unless proposed methods are enabled or channelsByDefault (DSP-SPECIFICATIONS
    // §2.1: measured for enabling on 15 December, held because (Ca) was not met as written)
    const bool channelsOn = proposed || channelsByDefault;
    bool anyPolarity = false;
    if (r.channels.invertPolarity) for (bool b : *r.channels.invertPolarity) anyPolarity |= b;
    if ((r.channels.mode != ChannelMode::preserve || anyPolarity) && ! channelsOn) unreviewed ("channel mode " + std::string (toString (r.channels.mode)) + " or polarity (stage 3b, tg.channels/1)");
    if (channelsOn)
    {
        const auto in = r.source.channels;
        const auto mode = r.channels.mode;
        const bool fits = mode == ChannelMode::preserve || mode == ChannelMode::monoSum
                          || ((mode == ChannelMode::left || mode == ChannelMode::right) && in >= 2)
                          || ((mode == ChannelMode::swap || mode == ChannelMode::mid || mode == ChannelMode::side) && in == 2)
                          || (mode == ChannelMode::monoToStereo && in == 1);
        if (! fits) out.push_back ({ "channel_mode_mismatch", "channel mode " + std::string (toString (mode)) + " does not apply to " + std::to_string (in) + " channels" });
        const std::int64_t outCh = channelsOut (r);
        if (r.channels.invertPolarity && (std::int64_t) r.channels.invertPolarity->size() > outCh)
            out.push_back ({ "polarity_mismatch", "invert_polarity has more entries than output channels" });
    }
    if (r.pitch.transposeSemitones != 0 || r.pitch.fineCents != 0)
    {
        if (r.pitch.mode != PitchMode::repitch) unsupported ("pitch shift keeping the length (stage 5a, mode " + std::string (toString (r.pitch.mode)) + ")");
        else if (r.engine.algorithms.resampler != repitchResampler && ! options.acceptVersionMismatch)
            out.push_back ({ "unsupported_algorithm", "the recipe pins resampler " + r.engine.algorithms.resampler + "; renderer "
                                                      + std::string (rendererVersion) + " repitches with " + std::string (repitchResampler)
                                                      + " (warn the user first)" });
        if (repitchedFrames (r) < 1) out.push_back ({ "empty_output", "the repitched region would have no frames" });
    }
    for (auto& e : checkTimeStage (r, options)) out.push_back (std::move (e));      // stage 5b
    // stage 6: eq (tg.eq.biquad/1, §10), stereo width (tg.width/1, §11), the vintage sampler's measured
    // styles (tg.vintage/1, §12), the filter (tg.svf/1, SPEC-SVF-1) and the transient shaper (tg.transient/1, SPEC-TRANSIENT-1); every other effect type needs a decision first (docs/research/editor/REFUSED-STAGES.md)
    for (const auto& e : r.effects)
    {
        if (e.bypass) continue;
        auto pinned = [&] (std::string_view method)
        {
            if (e.algorithm == method || options.acceptVersionMismatch) return true;
            out.push_back ({ "unsupported_algorithm", "effect " + std::string (e.type()) + " pins " + e.algorithm + "; renderer " + std::string (rendererVersion)
                                                      + " implements " + std::string (method) + " (warn the user first)" });
            return false;
        };
        if (const auto* eq = std::get_if<EqParams> (&e.params))
        {
            if (! pinned (dsp::eqMethod)) continue;
            if (eq->phase.value_or (EqPhase::minimum) == EqPhase::linear) unsupported ("linear-phase eq (stage 6; it needs an FIR design, a reviewer decision)");
            for (std::size_t k = 0; k < eq->bands.size(); ++k)
            {
                const auto& b = eq->bands[k];
                if (b.freqHz >= r.source.sampleRate / 2.0)
                    unsupported ("an eq band at " + canonicalNumber (b.freqHz) + " Hz, at or above the Nyquist frequency (" + canonicalNumber (r.source.sampleRate / 2.0) + " Hz),");
                if ((b.kind == EqBandKind::highpass || b.kind == EqBandKind::lowpass) && b.gainDb != 0)
                    out.push_back ({ "invalid_effect", "eq band " + std::to_string (k) + ": a high- or low-pass band has no gain in tg.eq.biquad/1 (gain_db must be 0)" });
            }
        }
        else if (const auto* w = std::get_if<StereoWidthParams> (&e.params))
        {
            if (! pinned (dsp::widthMethod)) continue;
            if (w->bassMonoHz.value_or (0.0) > 0) unsupported ("stereo width with bass_mono_hz (it needs a crossover design, a reviewer decision)");
            if (channelsOut (r) != 2)
                out.push_back ({ "channel_mode_mismatch", "stereo width applies to two channels; stage 6 has " + std::to_string (channelsOut (r)) });
        }
        else if (const auto* v = std::get_if<VintageSamplerParams> (&e.params))
        {
            if (! pinned (dsp::vintageMethod)) continue;
            const std::string machine (toString (v->machine));
            if (! dsp::vintageStyle (machine))
                out.push_back ({ "unsupported_stage", "vintage sampler: " + dsp::vintageRefusal (machine) + "; renderer " + std::string (rendererVersion)
                                                      + " implements the SP-1200, MPC60 and S1000 styles (tg.vintage/1)" });
        }
        else if (const auto* f = std::get_if<FilterParams> (&e.params))
        {
            for (auto& why : checkFilterStage (e, *f, r)) out.push_back (std::move (why));
        }
        else if (const auto* t = std::get_if<TransientParams> (&e.params))
        {
            for (auto& why : checkTransientStage (e, *t)) out.push_back (std::move (why));
        }
        else unsupported ("effect " + std::string (e.type()) + " (stage 6)");
    }
    // Review 02 / E-115: a crossfade on a ping-pong loop is not defined (tg.loop-xfade/1 blends the audio
    // before the loop start into the loop end, which is what a forward loop plays), so it is refused.
    if (r.loop.enabled && r.loop.crossfadeFrames.value_or (0) > 0 && r.loop.mode.value_or (LoopMode::forward) == LoopMode::pingPong)
        out.push_back ({ "loop_crossfade_undefined", "a crossfade on a ping-pong loop is not defined (tg.loop-xfade/1 is for forward loops); set crossfade_frames to 0" });
    if (r.loop.enabled && r.loop.crossfadeFrames.value_or (0) > 0 && r.loop.startFrame && r.loop.endFrame)
    {
        if (! r.loop.crossfadeCurve)
            out.push_back ({ "loop_crossfade_curve_missing", "a loop crossfade needs loop.crossfade_curve; there is no hidden default" });
        const auto a = sourceToOutputBoundary (r, *r.loop.startFrame), b = sourceToOutputBoundary (r, *r.loop.endFrame);
        const auto xf = toOutputFrames (r, *r.loop.crossfadeFrames);
        if (a && b && ! dsp::loopCrossfadeFits (std::min (*a, *b), std::max (*a, *b), xf))
            out.push_back ({ "loop_crossfade_no_room", "the loop crossfade (" + std::to_string (xf) + " output frames) is longer than the audio before "
                                                       "the loop start or half the loop, in the rendered order" });
    }
    if (r.envelope.amp.hasValue()) unsupported ("amplitude envelope (stage 8)");
    switch (r.level.normalise.mode)
    {
        case NormaliseMode::none: break;
        case NormaliseMode::peak:
        case NormaliseMode::truePeak:
            if (! r.level.normalise.target)
                out.push_back ({ "normalise_target_missing", "peak and true-peak normalisation need level.normalise.target (dBFS or dBTP); there is no hidden default" });
            break;
        case NormaliseMode::loudness:   // tg.loudness/1, proposed (DSP-SPECIFICATIONS §4)
            if (! proposed) { unreviewed ("loudness normalisation (stage 10, tg.loudness/1)"); break; }
            if (! r.level.normalise.target)
                out.push_back ({ "normalise_target_missing", "loudness normalisation needs level.normalise.target (LUFS); there is no hidden default" });
            if (channelsOut (r) > 2) unsupported ("loudness normalisation of more than two channels (channel weights need loudspeaker positions)");
            else if (outputFrames (r) < dsp::loudnessBlockFrames ((int) r.source.sampleRate))
                out.push_back ({ "loudness_too_short", "the output is shorter than one 400 ms loudness block, so it has no integrated loudness; use peak or true-peak normalisation" });
            break;
    }
    const std::int64_t n = outputFrames (r);
    if (r.envelope.fadeIn.frames > n)
        out.push_back ({ "fade_too_long", "fade_in.frames (" + std::to_string (r.envelope.fadeIn.frames) + ") is longer than the output ("
                                          + std::to_string (n) + " frames)" });
    if (r.envelope.fadeOut.frames > n)
        out.push_back ({ "fade_too_long", "fade_out.frames (" + std::to_string (r.envelope.fadeOut.frames) + ") is longer than the output ("
                                          + std::to_string (n) + " frames)" });
    return out;
}

namespace {

// Stage 2 onwards, on the region already read (float64, planar). Both entry points verify the source
// first (stage 1) and pass exactly the region's frames, so they give the same bytes.
Result<RenderedAudio> renderRegion (RenderedAudio out, const Recipe& r, CancelCheck cancelled)
{
    const Error cancelError { "cancelled", "the render was cancelled" };
    const std::int64_t n = r.region.endFrame - r.region.startFrame;
    if (cancelled()) return cancelError;

    // ---- stage 3: DC removal (proposed tg.dc-remove/1): subtract each channel's mean over the region
    if (r.region.dcRemove.value_or (false))
    {
        out.methods.emplace_back ("tg.dc-remove/1");
        for (auto& c : out.channels)
        {
            double sum = 0;
            for (double x : c) sum += x;
            const double mean = sum / (double) c.size();
            for (auto& x : c) x -= mean;
        }
    }

    // ---- stage 3b: channel mode and polarity (tg.channels/1, §2 and §2.1), scaling 1/2 (monoSumOf: shared with convertAudio)
    bool anyFlip = false;
    if (r.channels.invertPolarity) for (bool b : *r.channels.invertPolarity) anyFlip |= b;
    if (r.channels.mode != ChannelMode::preserve || anyFlip)
    {
        auto& c = out.channels;
        std::vector<std::vector<double>> next;
        switch (r.channels.mode)
        {
            case ChannelMode::preserve: next = c; break;
            case ChannelMode::monoSum: next = { monoSumOf (c) }; break;
            case ChannelMode::left: next = { c[0] }; break;
            case ChannelMode::right: next = { c[1] }; break;
            case ChannelMode::swap: next = { c[1], c[0] }; break;
            case ChannelMode::mid:
            case ChannelMode::side:
            {
                std::vector<double> m (c[0].size());
                const double sign = r.channels.mode == ChannelMode::mid ? 1.0 : -1.0;
                for (std::size_t i = 0; i < m.size(); ++i) m[i] = (c[0][i] + sign * c[1][i]) / 2.0;
                next = { m };
                break;
            }
            case ChannelMode::monoToStereo: next = { c[0], c[0] }; break;
        }
        if (r.channels.invertPolarity)
            for (std::size_t k = 0; k < r.channels.invertPolarity->size() && k < next.size(); ++k)
                if ((*r.channels.invertPolarity)[k]) for (auto& v : next[k]) v = -v;
        c = std::move (next);
        out.methods.emplace_back ("tg.channels/1");
    }

    // ---- stage 4: reverse
    if (r.region.reverse)
        for (auto& c : out.channels) std::reverse (c.begin(), c.end());

    // ---- stage 5a: repitch (sampler-style: duration / ratio), r8brain-free-src 24-bit profile, per channel
    if (const double rho = pitchRatio (r); rho != 1.0)
    {
        const std::int64_t outN = repitchedFrames (r);
        out.methods.emplace_back (repitchResampler);
        for (auto& c : out.channels)
        {
            std::vector<double> y ((std::size_t) outN);
            r8b::CDSPResampler24 rs ((double) out.sampleRate, (double) out.sampleRate / rho, (int) std::min<std::int64_t> (n, 1 << 16));
            rs.oneshot (c.data(), (int) n, y.data(), (int) outN);
            c.swap (y);
            if (cancelled()) return cancelError;
        }
    }

    // ---- stage 5b: time (TimeStage.cpp)
    if (auto stopped = applyTimeStage (out, r, cancelled)) return *stopped;
    const std::int64_t m = outputFrames (r);   // frames from here on

    // ---- stage 6: effects, in the chain's order (eq, stereo width, the vintage sampler's styles, the filter, the transient shaper; checkRenderable refused the rest)
    for (const auto& e : r.effects)
    {
        if (e.bypass) continue;
        if (const auto* eq = std::get_if<EqParams> (&e.params))
        {
            for (const auto& b : eq->bands)
            {
                const auto kind = b.kind == EqBandKind::peak ? dsp::EqKind::peak : b.kind == EqBandKind::lowShelf ? dsp::EqKind::lowShelf
                                : b.kind == EqBandKind::highShelf ? dsp::EqKind::highShelf : b.kind == EqBandKind::highpass ? dsp::EqKind::highpass : dsp::EqKind::lowpass;
                for (auto& c : out.channels) dsp::applyEqBand (c, kind, b.freqHz, b.gainDb, b.q, (double) out.sampleRate);
            }
            out.methods.emplace_back (dsp::eqMethod);
        }
        else if (const auto* w = std::get_if<StereoWidthParams> (&e.params))
        {
            dsp::applyStereoWidth (out.channels[0], out.channels[1], w->width);
            out.methods.emplace_back (dsp::widthMethod);
        }
        else if (const auto* v = std::get_if<VintageSamplerParams> (&e.params))
        {
            const auto style = dsp::vintageStyle (std::string (toString (v->machine)));   // checkRenderable refused the others
            for (auto& c : out.channels) dsp::applyVintage (c, (double) out.sampleRate, *style, v->drive, v->mix);
            out.methods.emplace_back (dsp::vintageMethod);
        }
        else if (const auto* f = std::get_if<FilterParams> (&e.params)) applyFilterStage (out, *f);
        else if (const auto* t = std::get_if<TransientParams> (&e.params)) applyTransientStage (out, *t);
        if (cancelled()) return cancelError;
    }

    // ---- stage 7: loop points (no audio change without a crossfade)
    if (r.loop.enabled && r.loop.startFrame && r.loop.endFrame)
    {
        const auto a = sourceToOutputBoundary (r, *r.loop.startFrame), b = sourceToOutputBoundary (r, *r.loop.endFrame);
        out.loop = std::make_pair (std::min (*a, *b), std::max (*a, *b));
        if (const auto xfSource = r.loop.crossfadeFrames.value_or (0); xfSource > 0)
        {
            const auto xf = toOutputFrames (r, xfSource);
            out.methods.emplace_back (dsp::loopCrossfadeMethodVersion);
            for (auto& c : out.channels)
                dsp::applyLoopCrossfade (c.data(), m, out.loop->first, out.loop->second, xf, fadeCurve (*r.loop.crossfadeCurve));
        }
    }

    // ---- stage 8: fades (output frames)
    const auto& fi = r.envelope.fadeIn;
    const auto& fo = r.envelope.fadeOut;
    if (fi.frames > 0 || fo.frames > 0) out.methods.emplace_back (dsp::fadeMethodVersion);
    for (auto& c : out.channels)
    {
        dsp::applyFadeIn (c.data(), m, fi.frames, fadeCurve (fi.curve), fi.shape.value_or (0.0));
        dsp::applyFadeOut (c.data(), m, fo.frames, fadeCurve (fo.curve), fo.shape.value_or (0.0));
        if (cancelled()) return cancelError;
    }

    // ---- stage 9: gain
    if (r.level.gainDb != 0)
    {
        const double g = dsp::det::dbToGain (r.level.gainDb);
        for (auto& c : out.channels)
            for (auto& x : c) x *= g;
    }

    // ---- stage 10: peak normalisation
    double peak = 0;
    for (auto& c : out.channels)
        for (double x : c) peak = std::max (peak, std::abs (x));
    out.peakBeforeNormalise = peak;
    auto truePeakOf = [&]
    {
        double tp = 0;
        for (const auto& c : out.channels) tp = std::max (tp, dsp::truePeak (c.data(), (std::int64_t) c.size()));
        return tp;
    };
    if (r.level.normalise.mode == NormaliseMode::peak || r.level.normalise.mode == NormaliseMode::truePeak)
    {
        const bool tpMode = r.level.normalise.mode == NormaliseMode::truePeak;
        out.methods.emplace_back (tpMode ? "tg.normalise.true-peak/1" : "tg.normalise.peak/1");
        const double level = tpMode ? truePeakOf() : peak;
        if (level > 0)   // digital silence stays silent
        {
            const double g = dsp::det::dbToGain (*r.level.normalise.target) / level;
            out.normaliseGain = g;
            for (auto& c : out.channels)
                for (auto& x : c) x *= g;
        }
    }
    else if (r.level.normalise.mode == NormaliseMode::loudness)   // tg.loudness/1 (proposed, §4)
    {
        out.methods.emplace_back (dsp::loudnessMethod);
        out.loudnessBeforeLufs = dsp::integratedLoudness (out.channels, out.sampleRate);
        if (cancelled()) return cancelError;
        if (out.loudnessBeforeLufs)   // no block above -70 LKFS: unchanged
        {
            double g = dsp::det::dbToGain (*r.level.normalise.target - *out.loudnessBeforeLufs);
            if (r.level.normalise.ceilingDbtp)
            {
                const double tp = truePeakOf(), ceiling = dsp::det::dbToGain (*r.level.normalise.ceilingDbtp);
                if (tp > 0 && g * tp > ceiling) { g = ceiling / tp; out.loudnessCeilingApplied = true; }
            }
            out.normaliseGain = g;
            for (auto& c : out.channels)
                for (auto& x : c) x *= g;
        }
    }
    out.truePeak = truePeakOf();   // the true-peak check before word-length conversion (doc 11 §2.3)
    if (cancelled()) return cancelError;
    return out;
}


std::string mismatch (std::int64_t ch, double rate, std::int64_t frames, const Recipe& r)
{
    return "the source is " + std::to_string (ch) + " ch, " + std::to_string ((long long) rate) + " Hz, " + std::to_string (frames)
           + " frames; the recipe expects " + std::to_string (r.source.channels) + " ch, " + std::to_string (r.source.sampleRate) + " Hz, "
           + std::to_string (r.source.frames) + " frames";
}

Error changed (const std::string& hash, const Recipe& r)
{
    return { "source_changed", "the source audio is " + hash + ", not the recipe's " + r.source.audioHash + " (relink or accept the changed source first)" };
}

} // namespace

Result<RenderedAudio> renderAudio (const SourcePcm& src, const Recipe& r, const RenderOptions& options, CancelCheck cancelled)
{
    if (auto errors = checkRenderable (r, options); ! errors.empty()) return combined (errors);
    // ---- stage 1: the source must be the one the recipe was made for
    const int ch = (int) src.channels.size();
    for (const auto& c : src.channels)
        if ((std::int64_t) c.size() != src.frames()) return Error { "source_mismatch", "source channels have different lengths" };
    if (src.sampleRate != r.source.sampleRate || ch != r.source.channels || src.frames() != r.source.frames)
        return Error { "source_mismatch", mismatch (ch, src.sampleRate, src.frames(), r) };
    if (const std::string hash = pcmHash (src); hash != r.source.audioHash) return changed (hash, r);
    if (cancelled()) return Error { "cancelled", "the render was cancelled" };

    // ---- stage 2: region (trim/crop), to float64
    RenderedAudio out;
    out.sampleRate = src.sampleRate;
    const std::int64_t start = r.region.startFrame, n = r.region.endFrame - r.region.startFrame;
    out.channels.assign ((std::size_t) ch, std::vector<double> ((std::size_t) n));
    for (int c = 0; c < ch; ++c)
    {
        const float* in = src.channels[(std::size_t) c].data() + start;
        double* o = out.channels[(std::size_t) c].data();
        for (std::int64_t i = 0; i < n; ++i) o[i] = (double) in[i];
    }
    return renderRegion (std::move (out), r, cancelled);
}

std::string inPlainWords (const Error& e, const Recipe& r)
{
    if (e.code != "fade_too_long" || r.source.sampleRate <= 0) return e.message;
    const bool in = e.message.rfind ("fade_in", 0) == 0;
    const double rate = (double) r.source.sampleRate;
    const double fade = (double) (in ? r.envelope.fadeIn.frames : r.envelope.fadeOut.frames) / rate, sound = (double) outputFrames (r) / rate;
    char a[64], b[64];
    for (int digits = 2; digits <= 6; ++digits)      // enough digits that the two never read the same
    {
        std::snprintf (a, sizeof a, "%.*f", digits, fade);
        std::snprintf (b, sizeof b, "%.*f", digits, sound);
        if (std::string_view (a) != b) break;
    }
    return std::string ("The fade ") + (in ? "in" : "out") + " (" + a + " s) is longer than the sound (" + b + " s).";
}

Result<void> checkSource (const contracts::PcmInfo& info, const Recipe& r, const RenderOptions& options)
{
    if (auto errors = checkRenderable (r, options); ! errors.empty()) return combined (errors);
    // ---- stage 1, by the C1 source's info: its pcmHash describes exactly the frames read() returns
    if (info.sampleRate != (double) r.source.sampleRate || info.channels != r.source.channels || info.frames != r.source.frames)
        return Error { "source_mismatch", mismatch (info.channels, info.sampleRate, info.frames, r) };
    if (info.pcmHash != r.source.audioHash) return changed (info.pcmHash, r);
    return {};
}

Result<RenderedAudio> renderSource (const contracts::PcmSource& src, const Recipe& r, const RenderOptions& options, CancelCheck cancelled)
{
    const auto& info = src.info();
    if (auto ok = checkSource (info, r, options); ! ok) return ok.error();
    if (cancelled()) return Error { "cancelled", "the render was cancelled" };

    // ---- stage 2: read only the region (C1 random access), to float64
    const std::int64_t start = r.region.startFrame, n = r.region.endFrame - r.region.startFrame;
    std::vector<std::vector<float>> region ((std::size_t) info.channels, std::vector<float> ((std::size_t) n));
    std::vector<float*> ptrs;
    for (auto& c : region) ptrs.push_back (c.data());
    const auto got = src.read (start, n, ptrs.data());
    if (! got) return got.error();
    if (*got != n) return Error { "source_unreadable", "the source returned " + std::to_string (*got) + " of " + std::to_string (n) + " region frames" };
    RenderedAudio out;
    out.sampleRate = (int) r.source.sampleRate;
    out.channels.assign ((std::size_t) info.channels, std::vector<double> ((std::size_t) n));
    for (std::size_t c = 0; c < region.size(); ++c)
        for (std::int64_t i = 0; i < n; ++i) out.channels[c][(std::size_t) i] = (double) region[c][(std::size_t) i];
    return renderRegion (std::move (out), r, cancelled);
}

Result<void> checkConversion (int sourceRate, int sourceChannels, double targetRate, int targetChannels, const RenderOptions& options)
{
    auto refuse = [] (std::string m) { return Error { "unsupported_settings", std::move (m) }; };
    if (targetRate != (double) sourceRate)
    {
        auto exportRate = [] (double hz) { return std::find (std::begin (exportRates), std::end (exportRates), hz) != std::end (exportRates); };
        if (targetRate != std::floor (targetRate))
            return refuse ("a non-integer sample rate (" + std::to_string (targetRate) + " Hz) is not offered");
        if (! exportRate (targetRate))
            return refuse ("sample-rate conversion from " + std::to_string (sourceRate) + " Hz to " + std::to_string ((long long) targetRate)
                           + " Hz is not offered: convert() converts only to 44100, 48000 or 96000 Hz (DSP-SPECIFICATIONS §9)");
        if (sourceRate < minConvertSourceRate || sourceRate > maxConvertSourceRate)
            return refuse ("sample-rate conversion from " + std::to_string (sourceRate) + " Hz to " + std::to_string ((long long) targetRate)
                           + " Hz is not offered: convert() converts from source rates of " + std::to_string (minConvertSourceRate) + " to "
                           + std::to_string (maxConvertSourceRate) + " Hz (DSP-SPECIFICATIONS §9.1)");
    }
    if (targetChannels != sourceChannels)
    {
        const bool offered = (targetChannels == 1 && sourceChannels >= 2) || (targetChannels == 2 && sourceChannels == 1);
        if (! offered)
            return refuse ("channel conversion from " + std::to_string (sourceChannels) + " to " + std::to_string (targetChannels)
                           + " channels is not offered (C to 1 and 1 to 2 only, DSP-SPECIFICATIONS §9)");
        if (! options.enableProposedMethods && ! channelsByDefault)
            return refuse ("channel conversion from " + std::to_string (sourceChannels) + " to " + std::to_string (targetChannels)
                           + " channels uses tg.channels/1 (" + (targetChannels == 1 ? "mono_sum" : "mono_to_stereo")
                           + "), which is defined (DSP-SPECIFICATIONS §2) but not yet reviewed; refused unless proposed methods are enabled");
    }
    return {};
}

std::int64_t convertedFrames (std::int64_t frames, int sourceRate, int targetRate)
{
    const std::int64_t num = frames * (std::int64_t) targetRate, q = num / sourceRate, r = num % sourceRate;
    if (2 * r > sourceRate || (2 * r == sourceRate && (q & 1) != 0)) return q + 1;
    return q;
}

Result<RenderedAudio> convertAudio (RenderedAudio a, int targetRate, int targetChannels, CancelCheck cancelled)
{
    const Error cancelError { "cancelled", "the render was cancelled" };
    // (1) channels: tg.channels/1 mono_sum (C -> 1) or mono_to_stereo (1 -> 2)
    if (targetChannels != (int) a.channels.size())
    {
        if (targetChannels == 1) a.channels = { monoSumOf (a.channels) };
        else a.channels = { a.channels[0], a.channels[0] };
        a.methods.emplace_back ("tg.channels/1");
    }
    if (cancelled()) return cancelError;
    // (2) sample rate: r8brain, the repitch stage's settings (24-bit profile, 2 % transition band, linear phase, latency removed)
    if (targetRate != a.sampleRate)
    {
        const std::int64_t n = a.frames(), outN = convertedFrames (n, a.sampleRate, targetRate);
        for (auto& c : a.channels)
        {
            std::vector<double> y ((std::size_t) outN, 0.0);
            if (n > 0 && outN > 0)
            {
                r8b::CDSPResampler24 rs ((double) a.sampleRate, (double) targetRate, (int) std::min<std::int64_t> (n, 1 << 16));
                rs.oneshot (c.data(), (int) n, y.data(), (int) outN);
            }
            c.swap (y);
            if (cancelled()) return cancelError;
        }
        a.sampleRate = targetRate;
        a.methods.emplace_back (repitchResampler);
    }
    return a;
}

Result<SourcePcm> readAll (const contracts::PcmSource& src, std::int64_t maxFrames)
{
    const auto& info = src.info();
    if (info.channels <= 0 || info.sampleRate <= 0 || info.sampleRate != (double) (int) info.sampleRate)
        return Error { "source_unreadable", "implausible format: " + std::to_string (info.channels) + " channels at " + std::to_string (info.sampleRate) + " Hz" };
    if (info.frames > maxFrames) return Error { "source_too_long", "longer than " + std::to_string (maxFrames) + " frames" };
    SourcePcm pcm;
    pcm.sampleRate = (int) info.sampleRate;
    pcm.channels.assign ((std::size_t) info.channels, std::vector<float> ((std::size_t) info.frames));
    std::vector<float*> ptrs;
    for (auto& c : pcm.channels) ptrs.push_back (c.data());
    const auto got = src.read (0, info.frames, ptrs.data());
    if (! got) return got.error();
    if (*got != info.frames) return Error { "source_unreadable", "the source returned fewer frames than it declares" };
    return pcm;
}

} // namespace sv::render
