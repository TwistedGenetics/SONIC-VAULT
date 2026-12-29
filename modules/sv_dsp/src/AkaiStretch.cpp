// Ported from Twisted Genetics' own code (D-19):
//   repository  TwistedGenetics/Paula-s-Revenge
//   path        Source/engine/TimeStretch.cpp (cyclicStretch, cycleSamples)
//   commit      e9348ec2723df1138a1425829bb9d2944d6b3e27
// Changes: double precision instead of float; no pitch shift; a position is a whole frame and a fraction, so it does
// not lose precision in long sounds; the length is the caller's; a cycle that goes on exactly where the last one
// stopped is copied, not cross-faded with itself. The file's fourth mode is left out (licence not cleared).
#include "sv/dsp/AkaiStretch.h"
#include <algorithm>
#include <cmath>

namespace sv::dsp {

const char* akaiMethod (AkaiMode m)
{
    return m == AkaiMode::classic ? "tg.akai.classic/1" : m == AkaiMode::revised ? "tg.akai.revised/1" : "tg.akai.hard/1";
}

std::int64_t akaiCycleFrames (int cycleLength, double sampleRate)
{
    return std::max<std::int64_t> (4, std::llround ((double) cycleLength * sampleRate / 44100.0));
}

std::int64_t akaiFadeFrames (AkaiMode m, std::int64_t cycle)
{
    if (m == AkaiMode::classic) return std::max<std::int64_t> (1, std::llround ((double) cycle * 2.0 / 3.0));
    if (m == AkaiMode::revised) return std::max<std::int64_t> (2, std::llround ((double) cycle * 0.30));
    return 0;
}

StretchInfo AkaiStretcher::info() const { return { akaiMethod (mode_), "Twisted Genetics (own code)", true, true }; }

namespace {

/** The sound at a + f (0 <= f < 1), on a straight line between two frames; silence outside it. */
inline double readAt (const double* d, std::int64_t frames, std::int64_t a, double f)
{
    if (a < 0 || a >= frames) return 0.0;
    if (a + 1 >= frames) return d[a];
    return d[a] + (d[a + 1] - d[a]) * f;
}

} // namespace

bool AkaiStretcher::process (const StretchRequest& q, const double* const* in, std::int64_t inFrames,
                             double* const* out, std::int64_t outFrames, const std::atomic<bool>* cancel)
{
    joins_.clear();
    if (! (q.timeRatio >= akaiMinRatio && q.timeRatio <= akaiMaxRatio) || q.pitchRatio != 1.0 || q.preserveFormants || ! (q.sampleRate > 0)
        || q.channels < 1 || inFrames < 1 || outFrames < 1 || cycle_ < akaiMinCycle || cycle_ > akaiMaxCycle)
        return false;
    ratio_ = q.timeRatio;
    const std::int64_t C = akaiCycleFrames (cycle_, q.sampleRate), fade = akaiFadeFrames (mode_, C);
    const std::int64_t range = mode_ == AkaiMode::revised ? std::max<std::int64_t> (1, C / 20) : 0;
    const std::int64_t compared = std::max<std::int64_t> (32, fade);

    std::vector<double> mix, before, around;
    if (range > 0)      // one guide for all channels, so they share their joins
    {
        mix.assign ((std::size_t) inFrames, 0.0);
        for (int c = 0; c < q.channels; ++c)
            for (std::int64_t i = 0; i < inFrames; ++i) mix[(std::size_t) i] += in[c][i];
        for (auto& v : mix) v /= (double) q.channels;
        before.resize ((std::size_t) compared);
        around.resize ((std::size_t) (compared + 2 * range));
    }

    Join last;          // where the previous cycle would have gone on
    for (std::int64_t o = 0; o < outFrames; o += C)
    {
        if ((cancel != nullptr && cancel->load()) || (cancelled && cancelled())) return false;
        const double ideal = (double) o / q.timeRatio;
        Join start { o, (std::int64_t) std::floor (ideal), 0.0 };
        start.fraction = ideal - (double) start.source;
        if (o > 0 && range > 0)
        {
            const std::int64_t centre = start.source;
            for (std::int64_t j = 0; j < compared; j += 2) before[(std::size_t) j] = readAt (mix.data(), inFrames, last.source + j, last.fraction);
            for (std::int64_t j = 0; j < compared + 2 * range; ++j)
                around[(std::size_t) j] = readAt (mix.data(), inFrames, centre - range + j, start.fraction);
            double best = -1e30;
            for (std::int64_t d = -range; d <= range; ++d)
            {
                if (centre + d < 0) continue;
                double xy = 0, xx = 0, yy = 0;
                for (std::int64_t j = 0; j < compared; j += 2)
                {
                    const double a = before[(std::size_t) j], b = around[(std::size_t) (range + d + j)];
                    xy += a * b; xx += a * a; yy += b * b;
                }
                if (const double r = xy / (std::sqrt (xx * yy) + 1e-12); r > best) { best = r; start.source = centre + d; }
            }
        }
        const std::int64_t n = std::min (C, outFrames - o);
        const std::int64_t blended = o > 0 && ! (start.source == last.source && start.fraction == last.fraction) ? std::min (fade, n) : 0;
        for (int c = 0; c < q.channels; ++c)
        {
            const double* x = in[c];
            double* y = out[c] + o;
            for (std::int64_t j = 0; j < n; ++j) y[j] = readAt (x, inFrames, start.source + j, start.fraction);
            for (std::int64_t j = 0; j < blended; ++j)
            {
                const double w = (double) (j + 1) / (double) (fade + 1);
                y[j] = y[j] * w + readAt (x, inFrames, last.source + j, last.fraction) * (1.0 - w);
            }
        }
        joins_.push_back (start);
        last = { o + n, start.source + n, start.fraction };
    }
    return true;
}

} // namespace sv::dsp
