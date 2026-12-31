#include "sv/dsp/SliceFit.h"
#include "sv/dsp/DetMath.h"
#include "sv/dsp/Fades.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace sv::dsp {

namespace {

constexpr std::int64_t maxFrames = std::int64_t (1) << 40;   // positions stay exact in a double

// round-half-even (rate x ms / 1000)
std::int64_t milliseconds (std::int64_t rate, std::int64_t ms)
{
    const std::int64_t num = rate * ms, q = num / 1000, r = num % 1000;
    return q + (r > 500 || (r == 500 && (q & 1) != 0) ? 1 : 0);
}

// w: raised cosine from 0 to 1, exact at both ends
double raised (double u)
{
    return u <= 0 ? 0.0 : u >= 1 ? 1.0 : fadeGain (FadeCurve::sCurve, 0.0, u);
}

std::string n (std::int64_t v) { return std::to_string (v); }

// the last `fade` frames of [0, end) fall to exactly +0
void fadeOut (double* s, std::int64_t end, std::int64_t fade)
{
    if (fade <= 0) return;
    applyFadeOut (s, end, fade, FadeCurve::sCurve, 0.0);
    s[end - 1] = 0.0;
}

// Version 2, section 3 of SLICEFIT2-SPEC.md: legs of T frames, backwards and forwards, each cross-faded over X frames into the one before; the first into the slice itself
void turnTail (const SliceFitSlice& c, const double* material, double* slot, double rate)
{
    const std::int64_t m = c.material, T = c.leg, X = c.cross, H = m - X;
    const auto in = [X] (std::int64_t t) { return raised ((double) (t + 1) / (double) (X + 1)); };
    for (std::int64_t k = H; k < m; ++k) slot[k] *= 1.0 - in (k - H);
    for (std::int64_t k = m; k < c.slot; ++k) slot[k] = 0.0;
    std::int64_t q = 0;
    for (std::int64_t from = H; from < c.slot; from += T - X, ++q)
        for (std::int64_t t = 0; t < T && from + t < c.slot; ++t)
        {
            const double x = material[(q & 1) == 0 ? m - 1 - t : m - T + t];
            slot[from + t] += x * (t < X ? in (t) : t >= T - X ? 1.0 - in (t - (T - X)) : 1.0);
        }
    for (std::int64_t k = H; k < c.slot; ++k) slot[k] *= det::exp (-46.0517018598809136804 * ((double) (k - H) / rate));   // 20 ln 10: 0.4 dB a millisecond
}

void render (const SliceFitSlice& c, const double* in, double* out, double rate)
{
    const double* material = in + c.source;
    double* slot = out + c.output;             // silent already
    std::copy_n (material, c.copied, slot);
    if (c.cross > 0) turnTail (c, material, slot, rate);
    else if (c.leg > 0)
    {
        const std::int64_t m = c.material, L = c.leg;
        double level = 1.0;                    // 2^-q
        for (std::int64_t k = 1, q = 0, j = 1; m - 1 + k < c.sounding; ++k)
        {
            const std::int64_t from = (q & 1) == 0 ? m - 1 - j : m - 1 - L + j;
            const double u = (double) (j - 1) / (double) (L - 2);
            slot[m - 1 + k] = material[from] * (level * (1.0 - 0.5 * raised (u)));
            if (++j == L) { j = 0; ++q; level *= 0.5; }
        }
    }
    fadeOut (slot, c.sounding, c.fade);
}

} // namespace

std::int64_t sliceFitFadeFrames (std::int64_t rate) { return milliseconds (rate, 3); }

std::int64_t sliceFitTailFadeFrames (std::int64_t rate) { return milliseconds (rate, 15); }

std::int64_t sliceFitAttackFrames (std::int64_t rate) { return milliseconds (rate, 10); }

std::vector<std::size_t> sliceFitTouchedAttacks (const SliceFitPlan& plan, std::int64_t rate)
{
    std::vector<std::size_t> out;
    const auto attack = sliceFitAttackFrames (rate);
    for (std::size_t i = 0; i < plan.slices.size(); ++i)
        if (const auto& c = plan.slices[i]; c.fade > 0 && c.sounding - c.fade < attack) out.push_back (i);
    return out;
}

std::vector<std::size_t> sliceFitTooShortForGap (const SliceFitPlan& plan, std::int64_t rate)
{
    std::vector<std::size_t> out;
    for (std::size_t i = 0; i < plan.slices.size(); ++i)
        if (const auto& c = plan.slices[i]; c.fade > 0 && c.slot > c.material && c.material < sliceFitGapMinimumFrames (rate)) out.push_back (i);
    return out;
}

std::int64_t sliceFitPosition (std::int64_t frames, double ratio) { return (std::int64_t) std::nearbyint ((double) frames * ratio); }

Result<SliceFitPlan> planSliceFit (const SliceFitRequest& rq)
{
    auto refuse = [] (const char* code, std::string why) { return Error { code, std::move (why) }; };
    if (rq.sampleRate < 1000 || rq.sampleRate > 768000) return refuse ("slices_format", "a sample rate of " + n (rq.sampleRate) + " Hz is not supported");
    if (rq.version != 1 && rq.version != 2) return refuse ("slices_format", "break to tempo by slices has no version " + n (rq.version));
    if (rq.frames < 1 || rq.frames > maxFrames) return refuse ("slices_format", "a region of " + n (rq.frames) + " frames is not supported");
    if (! std::isfinite (rq.ratio) || rq.ratio < sliceFitMinRatio || rq.ratio > sliceFitMaxRatio)
        return refuse ("slices_ratio", "break to tempo by slices works from half to double the length");
    const auto count = (std::int64_t) rq.starts.size();
    if (count > sliceFitMaxSlices) return refuse ("slices_too_many", n (count) + " slices; at most " + n (sliceFitMaxSlices) + " are possible");
    if (count > 0 && rq.starts[0] != 0) return refuse ("slices_start", "the first slice must start at the start of the region");
    for (std::int64_t i = 0; i < count; ++i)
    {
        const auto s = rq.starts[(std::size_t) i];
        if (s < 0 || s >= rq.frames) return refuse ("slices_outside", "slice " + n (i + 1) + " starts outside the region (frame " + n (s) + " of " + n (rq.frames) + ")");
        if (i == 0) continue;
        const auto before = rq.starts[(std::size_t) i - 1];
        if (s == before) return refuse ("slices_order", "two slices start at frame " + n (s));
        if (s < before) return refuse ("slices_order", "slice " + n (i + 1) + " starts before the one in front of it");
    }
    if (count < 2) return refuse ("slices_none", "there are no slice markers inside the region");

    SliceFitPlan plan;
    plan.frames = rq.frames;
    plan.fadeFrames = sliceFitFadeFrames (rq.sampleRate);
    plan.bypass = rq.ratio == 1.0;
    plan.outputFrames = plan.bypass ? rq.frames : sliceFitPosition (rq.frames, rq.ratio);
    const std::int64_t F = plan.fadeFrames, tailFrames = milliseconds (rq.sampleRate, 50), X = sliceFitTailFadeFrames (rq.sampleRate);
    plan.slices.reserve ((std::size_t) count);
    for (std::int64_t i = 0; i < count; ++i)
    {
        const bool last = i + 1 == count;
        SliceFitSlice c;
        c.source = rq.starts[(std::size_t) i];
        c.material = (last ? rq.frames : rq.starts[(std::size_t) i + 1]) - c.source;
        if (plan.bypass)
        {
            c.output = c.source;
            c.slot = c.copied = c.sounding = c.material;
            plan.slices.push_back (c);
            continue;
        }
        c.output = sliceFitPosition (c.source, rq.ratio);
        c.slot = (last ? plan.outputFrames : sliceFitPosition (rq.starts[(std::size_t) i + 1], rq.ratio)) - c.output;
        if (c.material < 2 || c.slot < 2)
            return refuse ("slices_too_close", "slice " + n (i + 1) + " is too short: " + n (c.material) + " frames, " + n (c.slot)
                                               + " at the new tempo (its marker and the next are too close together)");
        const std::int64_t m = c.material, d = c.slot;
        c.copied = std::min (m, d);
        c.sounding = c.copied;
        if (d < m) c.fade = std::min (F, d / 2);
        else if (d > m && rq.version == 2)
        {
            const std::int64_t T = std::min (tailFrames, m / 2);
            c.fade = std::min (X, m / 2);
            if (rq.tail == SliceTail::repeat && T >= 2 * X && d - m >= X)
            {
                c.leg = T;
                c.cross = X;
                c.sounding = d;
            }
        }
        else if (d > m)
        {
            const std::int64_t gap = d - m, L = std::min (tailFrames, m / 4) - 1;
            if (rq.tail == SliceTail::repeat && L >= F + 1 && gap >= F + 1)
            {
                std::int64_t end = gap;
                if (const auto r = gap % L; gap > L && r > 0 && r <= F) end -= r;   // no turn inside the last fade
                c.leg = L;
                c.fade = F;
                c.sounding = m + end;
            }
            else c.fade = std::min (F, m / 2);
        }
        plan.slices.push_back (c);
    }
    return plan;
}

Result<void> applySliceFit (const SliceFitRequest& rq, const std::vector<std::vector<double>>& in, std::vector<std::vector<double>>& out,
                            bool (*cancelled) (const void*), const void* context)
{
    if (in.empty()) return Error { "slices_format", "there are no channels" };
    for (const auto& c : in)
        if ((std::int64_t) c.size() != rq.frames) return Error { "slices_format", "a channel does not have the region's length" };
    const auto plan = planSliceFit (rq);
    if (! plan) return plan.error();
    if (plan->bypass)
    {
        auto copy = in;
        out = std::move (copy);
        return {};
    }
    std::vector<std::vector<double>> result (in.size());
    for (std::size_t c = 0; c < in.size(); ++c)
    {
        result[c].assign ((std::size_t) plan->outputFrames, 0.0);
        for (std::size_t i = 0; i < plan->slices.size(); ++i)
        {
            if ((i & 63) == 0 && cancelled != nullptr && cancelled (context)) return Error { "cancelled", "the render was cancelled" };
            render (plan->slices[i], in[c].data(), result[c].data(), (double) rq.sampleRate);
        }
    }
    out = std::move (result);
    return {};
}

} // namespace sv::dsp
