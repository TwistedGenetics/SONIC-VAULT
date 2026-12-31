// PROTOTYPE, never shipped (D-70). The frame of modules/sv_dsp/src/AkaiStretch.cpp (its own provenance: Twisted Genetics' Paula's Revenge,
// Source/engine/TimeStretch.cpp, commit e9348ec2723df1138a1425829bb9d2944d6b3e27, D-19); only the choice of the place is new.
#include "AkaiStretch2.h"
#include <algorithm>
#include <cmath>

namespace sv::dsp::proto {

const char* akaiMethod2 (AkaiMode m)
{
    return m == AkaiMode::classic ? "tg.akai.classic/2" : m == AkaiMode::revised ? "tg.akai.revised/2" : "tg.akai.hard/2";
}

StretchInfo AkaiStretcher2::info() const { return { akaiMethod2 (mode_), "Twisted Genetics (own code)", true, true }; }

namespace {

inline double readAt (const double* d, std::int64_t frames, std::int64_t a, double f)
{
    if (a < 0 || a >= frames) return 0.0;
    if (a + 1 >= frames) return d[a];
    return d[a] + (d[a + 1] - d[a]) * f;
}

/** `out.size()` values of the guide from frame a + f on, as whole numbers up to 2^20: the block's greatest frame decides the scale (a power of two). */
void readWhole (const std::vector<double>& guide, std::int64_t a, double f, std::vector<std::int64_t>& scaled, std::vector<std::int64_t>& out)
{
    const auto frames = (std::int64_t) guide.size(), m = (std::int64_t) out.size();
    auto at = [&] (std::int64_t i) { return i < 0 || i >= frames ? 0.0 : guide[(std::size_t) i]; };
    double peak = 0;
    for (std::int64_t i = 0; i <= m; ++i) peak = std::max (peak, std::abs (at (a + i)));
    int e = 0;
    (void) std::frexp (peak, &e);
    scaled.resize ((std::size_t) m + 1);
    for (std::int64_t i = 0; i <= m; ++i) scaled[(std::size_t) i] = peak > 0 ? std::llround (std::ldexp (at (a + i), 20 - e)) : 0;
    constexpr std::int64_t one = 1 << 20;
    const auto phi = (std::int64_t) std::floor (f * (double) one + 0.5);
    for (std::int64_t i = 0; i < m; ++i)
    {
        const auto x = scaled[(std::size_t) i], y = scaled[(std::size_t) i + 1];
        out[(std::size_t) i] = a + i < 0 ? 0 : a + i + 1 >= frames ? x : (x * (one - phi) + y * phi + one / 2) >> 20;      // C++20: rounds down
    }
}

} // namespace

bool AkaiStretcher2::process (const StretchRequest& q, const double* const* in, std::int64_t inFrames,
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

    std::vector<double> guide, scores;
    std::vector<std::int64_t> before, around, scaled;
    if (range > 0)
    {
        guide.assign ((std::size_t) inFrames, 0.0);
        for (int c = 0; c < q.channels; ++c)
            for (std::int64_t i = 0; i < inFrames; ++i) guide[(std::size_t) i] += in[c][i];
        for (auto& v : guide) v /= (double) q.channels;
        before.resize ((std::size_t) compared);
        around.resize ((std::size_t) (compared + 2 * range));
        scores.resize ((std::size_t) (2 * range + 1));
    }

    Join last;
    for (std::int64_t o = 0; o < outFrames; o += C)
    {
        if (cancel != nullptr && cancel->load()) return false;
        const double ideal = (double) o / q.timeRatio;
        Join start { o, (std::int64_t) std::floor (ideal), 0.0 };
        start.fraction = ideal - (double) start.source;
        if (o > 0 && range > 0)
        {
            const std::int64_t first = std::max<std::int64_t> (0, range - start.source);       // a cycle never begins before the sound
            readWhole (guide, last.source, last.fraction, scaled, before);
            readWhole (guide, start.source - range, start.fraction, scaled, around);
            std::int64_t xx = 0;
            for (std::int64_t j = 0; j < compared; j += 2) xx += before[(std::size_t) j] * before[(std::size_t) j];
            for (std::int64_t d = first; d <= 2 * range; ++d)
            {
                std::int64_t xy = 0, yy = 0;                        // below 2^53, so exact as doubles too
                for (std::int64_t j = 0; j < compared; j += 2)
                {
                    const auto a = before[(std::size_t) j], b = around[(std::size_t) (d + j)];
                    xy += a * b; yy += b * b;
                }
                const double r = (double) xy, s = yy > 0 ? r * r / (double) yy : 0.0;
                scores[(std::size_t) d] = xy < 0 ? -s : s;
            }
            const double enough = *std::max_element (scores.begin() + first, scores.end()) - (double) xx / 4096.0;
            std::int64_t d = first;
            while (scores[(std::size_t) d] < enough) ++d;
            start.source += d - range;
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

} // namespace sv::dsp::proto
