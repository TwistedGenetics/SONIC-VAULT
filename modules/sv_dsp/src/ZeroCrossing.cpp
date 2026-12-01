#include "sv/dsp/ZeroCrossing.h"
#include <algorithm>

namespace sv::dsp {

namespace {

double probe (const PlanarView& v, std::int64_t frame, ProbeChannels p)
{
    if (p.channel >= 0) return (double) v.channels[p.channel][frame];
    double s = 0;
    for (int c = 0; c < v.numChannels; ++c) s += (double) v.channels[c][frame];
    return s;
}

} // namespace

bool isZeroCrossing (const PlanarView& v, std::int64_t i, Slope slope, ProbeChannels p)
{
    if (i < 1 || i >= v.frames || v.numChannels <= 0 || p.channel >= v.numChannels) return false;
    const double a = probe (v, i - 1, p), b = probe (v, i, p);
    const bool rising = a < 0 && b >= 0;
    const bool falling = a >= 0 && b < 0;
    switch (slope)
    {
        case Slope::rising: return rising;
        case Slope::falling: return falling;
        case Slope::any: return rising || falling;
    }
    return false;
}

std::optional<std::int64_t> nearestZeroCrossing (const PlanarView& v, std::int64_t boundary, std::int64_t maxDistance,
                                                 Slope slope, ProbeChannels p)
{
    for (std::int64_t d = 0; d <= maxDistance; ++d)
    {
        const std::int64_t below = boundary - d, above = boundary + d;
        if (below < 1 && above >= v.frames) break;
        if (isZeroCrossing (v, below, slope, p)) return below;
        if (d > 0 && isZeroCrossing (v, above, slope, p)) return above;
    }
    return std::nullopt;
}

std::optional<std::int64_t> nextZeroCrossing (const PlanarView& v, std::int64_t boundary, int direction, std::int64_t limit,
                                              Slope slope, ProbeChannels p)
{
    const std::int64_t step = direction >= 0 ? 1 : -1;
    for (std::int64_t d = 1; d <= limit; ++d)
    {
        const std::int64_t i = boundary + step * d;
        if (i < 1 || i >= v.frames) break;
        if (isZeroCrossing (v, i, slope, p)) return i;
    }
    return std::nullopt;
}

} // namespace sv::dsp
