#include "sv/render/PeakReport.h"
#include "sv/dsp/DetMath.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace sv::render {

PeakReport peakReport (const RenderedAudio& a)
{
    PeakReport r;
    r.truePeak = a.truePeak;
    // as encodeWav: rounded half to even, then cut at the ends of the integer range
    const auto cut = [] (double x, double scale) { const double q = std::nearbyint (x * scale); return q > scale - 1 || q < -scale; };
    for (std::size_t c = 0; c < a.channels.size(); ++c)
        for (std::size_t n = 0; n < a.channels[c].size(); ++n)
        {
            const double x = a.channels[c][n], v = std::abs (x);
            ++r.samples;
            if (! std::isfinite (x)) { ++r.notFinite; continue; }
            if (v > r.peak) { r.peak = v; r.channel = (int) c; r.frame = (std::int64_t) n; }
            if (v < 0.99) continue;                                    // no word length cuts these
            r.overFullScale += v > 1.0;
            r.clipped16 += cut (x, 32768.0);
            r.clipped24 += cut (x, 8388608.0);
        }
    return r;
}

double levelDb (double v) { return v > 0 ? dsp::det::gainToDb (v) : -std::numeric_limits<double>::infinity(); }

double exchangePeakBound (double a, double b) { return std::sqrt (a * a + b * b); }

} // namespace sv::render
