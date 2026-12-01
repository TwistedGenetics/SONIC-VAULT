// The pure renderer core (no file system, no clock, no globals).
#include "sv/render/Render.h"
#include "sv/core/Hash.h"
#include "sv/dsp/DetMath.h"
#include "sv/dsp/Fades.h"
#include "sv/recipe/RecipeIO.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace sv::render {

using namespace sv::recipe;

std::string pcmAudioHash (const SourcePcm& pcm)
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

std::int64_t outputFrames (const Recipe& r) { return r.region.endFrame - r.region.startFrame; }

std::optional<std::int64_t> sourceToOutputBoundary (const Recipe& r, std::int64_t p)
{
    if (p < r.region.startFrame || p > r.region.endFrame) return std::nullopt;
    return r.region.reverse ? r.region.endFrame - p : p - r.region.startFrame;
}

std::optional<std::int64_t> outputToSourceBoundary (const Recipe& r, std::int64_t o)
{
    if (o < 0 || o > outputFrames (r)) return std::nullopt;
    return r.region.reverse ? r.region.endFrame - o : r.region.startFrame + o;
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

Error combined (const std::vector<Error>& errors)
{
    Error e = errors.front();
    for (std::size_t i = 1; i < errors.size(); ++i) e.message += "; " + errors[i].message;
    return e;
}

} // namespace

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

    if (r.region.dcRemove.value_or (false)) unsupported ("DC removal (stage 3)");
    if (r.channels.mode != ChannelMode::preserve) unsupported ("channel mode " + std::string (toString (r.channels.mode)) + " (stage 3b)");
    if (r.channels.invertPolarity)
        for (bool b : *r.channels.invertPolarity) if (b) { unsupported ("polarity inversion (stage 3b)"); break; }
    if (r.pitch.transposeSemitones != 0 || r.pitch.fineCents != 0) unsupported ("pitch change (stage 5a)");
    if (r.time.mode != TimeMode::none) unsupported ("time stretching (stage 5b)");
    for (const auto& e : r.effects)
        if (! e.bypass) unsupported ("effect " + std::string (e.type()) + " (stage 6)");
    if (r.loop.enabled && r.loop.crossfadeFrames.value_or (0) > 0) unsupported ("baked loop crossfade (stage 7)");
    if (r.envelope.amp.hasValue()) unsupported ("amplitude envelope (stage 8)");
    switch (r.level.normalise.mode)
    {
        case NormaliseMode::none: break;
        case NormaliseMode::peak:
            if (! r.level.normalise.target)
                out.push_back ({ "normalise_target_missing", "peak normalisation needs level.normalise.target (dBFS); there is no hidden default" });
            break;
        case NormaliseMode::truePeak: unsupported ("true-peak normalisation (stage 10)"); break;
        case NormaliseMode::loudness: unsupported ("loudness normalisation (stage 10)"); break;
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

Result<RenderedAudio> renderAudio (const SourcePcm& src, const Recipe& r, const RenderOptions& options, const CancelToken* cancel)
{
    if (auto errors = checkRenderable (r, options); ! errors.empty()) return combined (errors);
    auto cancelled = [&] { return cancel && cancel->cancelled(); };
    const Error cancelError { "cancelled", "the render was cancelled" };

    // ---- stage 1: the source must be the one the recipe was made for
    const int ch = (int) src.channels.size();
    for (const auto& c : src.channels)
        if ((std::int64_t) c.size() != src.frames()) return Error { "source_mismatch", "source channels have different lengths" };
    if (src.sampleRate != r.source.sampleRate || ch != r.source.channels || src.frames() != r.source.frames)
        return Error { "source_mismatch", "the source is " + std::to_string (ch) + " ch, " + std::to_string (src.sampleRate) + " Hz, "
                                          + std::to_string (src.frames()) + " frames; the recipe expects " + std::to_string (r.source.channels)
                                          + " ch, " + std::to_string (r.source.sampleRate) + " Hz, " + std::to_string (r.source.frames) + " frames" };
    const std::string hash = pcmAudioHash (src);
    if (hash != r.source.audioHash)
        return Error { "source_changed", "the source audio is " + hash + ", not the recipe's " + r.source.audioHash
                                         + " (relink or accept the changed source first)" };
    if (cancelled()) return cancelError;

    // ---- stage 2: region (trim/crop), to float64
    RenderedAudio out;
    out.sampleRate = src.sampleRate;
    const std::int64_t start = r.region.startFrame, n = outputFrames (r);
    out.channels.assign ((std::size_t) ch, std::vector<double> ((std::size_t) n));
    for (int c = 0; c < ch; ++c)
    {
        const float* in = src.channels[(std::size_t) c].data() + start;
        double* o = out.channels[(std::size_t) c].data();
        for (std::int64_t i = 0; i < n; ++i) o[i] = (double) in[i];
    }
    if (cancelled()) return cancelError;

    // ---- stage 4: reverse
    if (r.region.reverse)
        for (auto& c : out.channels) std::reverse (c.begin(), c.end());

    // ---- stage 7: loop points (no audio change without a crossfade)
    if (r.loop.enabled && r.loop.startFrame && r.loop.endFrame)
    {
        const auto a = sourceToOutputBoundary (r, *r.loop.startFrame), b = sourceToOutputBoundary (r, *r.loop.endFrame);
        out.loop = std::make_pair (std::min (*a, *b), std::max (*a, *b));
    }

    // ---- stage 8: fades (output frames)
    const auto& fi = r.envelope.fadeIn;
    const auto& fo = r.envelope.fadeOut;
    if (fi.frames > 0 || fo.frames > 0) out.methods.emplace_back (dsp::fadeMethodVersion);
    for (auto& c : out.channels)
    {
        dsp::applyFadeIn (c.data(), n, fi.frames, fadeCurve (fi.curve), fi.shape.value_or (0.0));
        dsp::applyFadeOut (c.data(), n, fo.frames, fadeCurve (fo.curve), fo.shape.value_or (0.0));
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
    if (r.level.normalise.mode == NormaliseMode::peak)
    {
        out.methods.emplace_back ("tg.normalise.peak/1");
        if (peak > 0)   // digital silence stays silent
        {
            const double g = dsp::det::dbToGain (*r.level.normalise.target) / peak;
            out.normaliseGain = g;
            for (auto& c : out.channels)
                for (auto& x : c) x *= g;
        }
    }
    if (cancelled()) return cancelError;
    return out;
}

} // namespace sv::render
