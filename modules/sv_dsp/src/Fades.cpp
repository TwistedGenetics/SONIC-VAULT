#include "sv/dsp/Fades.h"
#include "sv/dsp/DetMath.h"
#include <algorithm>

namespace sv::dsp {

double fadeTension (double shape)
{
    shape = std::clamp (shape, -1.0, 1.0);
    return 5.0 * det::exp (2.0 * shape * det::ln2);   // 5 * 4^shape
}

namespace {
double expo (double x, double k) { return (det::exp (k * x) - 1.0) / (det::exp (k) - 1.0); }
}

double fadeGain (FadeCurve curve, double shape, double x)
{
    x = std::clamp (x, 0.0, 1.0);
    switch (curve)
    {
        case FadeCurve::linear: return x;
        case FadeCurve::equalPower: return det::sinQuarter (det::halfPi * x);
        case FadeCurve::sCurve: { const double s = det::sinQuarter (det::halfPi * x); return s * s; }
        case FadeCurve::exponential: return expo (x, fadeTension (shape));
        case FadeCurve::logarithmic: return 1.0 - expo (1.0 - x, fadeTension (shape));
    }
    return x;
}

void applyFadeIn (double* s, std::int64_t length, std::int64_t fadeFrames, FadeCurve curve, double shape)
{
    if (fadeFrames <= 0) return;
    const std::int64_t n = std::min (fadeFrames, length);
    for (std::int64_t k = 0; k < n; ++k)
        s[k] *= fadeGain (curve, shape, (double) k / (double) fadeFrames);
}

void applyFadeOut (double* s, std::int64_t length, std::int64_t fadeFrames, FadeCurve curve, double shape)
{
    if (fadeFrames <= 0) return;
    const std::int64_t n = std::min (fadeFrames, length);
    for (std::int64_t k = 0; k < n; ++k)
        s[length - 1 - k] *= fadeGain (curve, shape, (double) k / (double) fadeFrames);
}

} // namespace sv::dsp
