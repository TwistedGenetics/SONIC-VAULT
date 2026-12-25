#include "sv/dsp/SideLevel.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace sv::dsp {

std::optional<SideLevel> measureSideLevel (const float* left, const float* right, std::int64_t frames, const std::atomic<bool>* cancelled)
{
    SideLevel out;
    if (frames <= 0) return out;
    constexpr std::int64_t part = 1 << 16;
    double offsetM = 0, offsetS = 0;
    for (std::int64_t at = 0; at < frames; at += part)
    {
        if (cancelled != nullptr && cancelled->load (std::memory_order_relaxed)) return std::nullopt;
        double m = 0, s = 0, meanM = 0, meanS = 0;
        for (std::int64_t i = at, end = std::min (frames, at + part); i < end; ++i)
        {
            const double l = left[i], r = right[i], a = (l + r) / 2, b = (l - r) / 2;      // equal samples give exactly 0
            m += a * a;
            s += b * b;
            meanM += a;
            meanS += b;
        }
        out.middle += m;
        out.side += s;
        offsetM += meanM;
        offsetS += meanS;
    }
    const double n = (double) frames;
    out.identical = out.side == 0;
    auto withoutOffset = [n] (double sum, double offset)
    {
        const double all = sum / n, rest = all - (offset / n) * (offset / n);
        return rest > all * 1e-12 ? rest : 0.0;                  // 120 dB below the offset is the arithmetic's own rounding
    };
    out.middle = withoutOffset (out.middle, offsetM);
    out.side = withoutOffset (out.side, offsetS);
    return out;
}

double SideLevel::decibels() const
{
    if (side <= 0) return -std::numeric_limits<double>::infinity();
    if (middle <= 0) return std::numeric_limits<double>::infinity();
    return 10 * std::log10 (side / middle);
}

StereoContent SideLevel::content() const
{
    if (middle <= 0 && side <= 0) return StereoContent::silent;
    if (identical) return StereoContent::same;
    return decibels() <= littleStereoDb ? StereoContent::little : StereoContent::stereo;
}

} // namespace sv::dsp
