#include "sv/audio_io/Peaks.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace sv::audio {

static std::int8_t q (float v) { return (std::int8_t) std::lround (std::clamp (v, -1.0f, 1.0f) * 127.0f); }

std::vector<std::uint8_t> OverviewPeaks::encode() const
{
    const auto n = (std::uint16_t) columns();
    std::vector<std::uint8_t> out;
    out.reserve (3 + 2 * (std::size_t) n);
    out.push_back ((std::uint8_t) version);
    out.push_back ((std::uint8_t) (n & 0xff)); out.push_back ((std::uint8_t) (n >> 8));
    for (auto v : minv) out.push_back ((std::uint8_t) v);
    for (auto v : maxv) out.push_back ((std::uint8_t) v);
    return out;
}

OverviewPeaks OverviewPeaks::decode (const std::uint8_t* d, std::size_t size)
{
    OverviewPeaks p;
    if (size < 3 || d[0] != version) return p;
    const std::size_t n = (std::size_t) d[1] | ((std::size_t) d[2] << 8);
    if (size != 3 + 2 * n) return p;
    p.minv.assign (reinterpret_cast<const std::int8_t*> (d + 3), reinterpret_cast<const std::int8_t*> (d + 3 + n));
    p.maxv.assign (reinterpret_cast<const std::int8_t*> (d + 3 + n), reinterpret_cast<const std::int8_t*> (d + 3 + 2 * n));
    return p;
}

PeakBuilder::PeakBuilder (int ch, int framesPerChunk) : channels (std::max (1, ch)), chunk (std::max (1, framesPerChunk)) {}

void PeakBuilder::add (const float* x, std::int64_t frames)
{
    for (std::int64_t f = 0; f < frames; ++f)
    {
        float lo = x[f * channels], hi = lo;
        for (int c = 1; c < channels; ++c) { const float v = x[f * channels + c]; lo = std::min (lo, v); hi = std::max (hi, v); }
        if (inChunk == 0) { curMin = lo; curMax = hi; }
        else { curMin = std::min (curMin, lo); curMax = std::max (curMax, hi); }
        if (++inChunk == chunk) { mins.push_back (curMin); maxs.push_back (curMax); inChunk = 0; }
    }
}

OverviewPeaks PeakBuilder::finish (int columns) const
{
    std::vector<float> mn = mins, mx = maxs;
    if (inChunk > 0) { mn.push_back (curMin); mx.push_back (curMax); }
    OverviewPeaks p;
    if (mn.empty()) return p;
    columns = std::max (1, columns);
    p.minv.resize ((std::size_t) columns); p.maxv.resize ((std::size_t) columns);
    const std::size_t n = mn.size();
    for (int c = 0; c < columns; ++c)
    {
        // Columns map to chunk ranges; with fewer chunks than columns a chunk spans several columns.
        std::size_t a = (std::size_t) ((double) c * n / columns);
        std::size_t b = (std::size_t) ((double) (c + 1) * n / columns);
        a = std::min (a, n - 1); b = std::max (b, a + 1); b = std::min (b, n);
        float lo = mn[a], hi = mx[a];
        for (std::size_t i = a + 1; i < b; ++i) { lo = std::min (lo, mn[i]); hi = std::max (hi, mx[i]); }
        p.minv[(std::size_t) c] = q (lo); p.maxv[(std::size_t) c] = q (hi);
    }
    return p;
}

} // namespace sv::audio
