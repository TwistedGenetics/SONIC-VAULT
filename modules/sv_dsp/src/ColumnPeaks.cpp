#include "sv/dsp/ColumnPeaks.h"
#include <algorithm>

namespace sv::dsp {

std::vector<ColumnPeak> columnPeaks (const float* s, std::int64_t frames, std::int64_t start, std::int64_t end, int columns)
{
    std::vector<ColumnPeak> out;
    start = std::clamp<std::int64_t> (start, 0, frames);
    end = std::clamp<std::int64_t> (end, start, frames);
    if (columns <= 0 || end <= start) return out;
    const std::int64_t len = end - start;
    out.resize ((std::size_t) columns);
    for (int k = 0; k < columns; ++k)
    {
        const std::int64_t a = start + (std::int64_t) k * len / columns, b = start + (std::int64_t) (k + 1) * len / columns;
        if (b <= a) { const float v = s[std::min (a, end - 1)]; out[(std::size_t) k] = { v, v }; continue; }
        float lo = s[a], hi = s[a];
        for (std::int64_t i = a + 1; i < b; ++i) { lo = std::min (lo, s[i]); hi = std::max (hi, s[i]); }
        out[(std::size_t) k] = { lo, hi };
    }
    return out;
}

} // namespace sv::dsp
