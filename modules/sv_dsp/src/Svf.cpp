#include "sv/dsp/Svf.h"
#include "sv/dsp/DetMath.h"
#include <algorithm>
#include <cmath>

namespace sv::dsp {

namespace {
constexpr double tiny = 0x1p-100;                          // below this a state or a result becomes 0 (section 3)
constexpr double ln40 = 3.68887945411393630285;
constexpr double butterworth = 0.54119610014619698440;     // 1 / (2 cos (pi / 8)), the first stage of low and high at 24
constexpr double narrow = 0.64359425290558262474;          // sqrt (sqrt 2 - 1): two equal stages as wide as one
double flushed (double v) { return std::abs (v) < tiny ? 0.0 : v; }
} // namespace

double svfMaxCutoff (double sampleRate) { return std::min (30000.0, 0.45 * sampleRate); }

SvfStage::SvfStage (double cutoffHz, double q, double sampleRate)
{
    const double g = det::tan (det::pi * cutoffHz / sampleRate);
    k = 1.0 / q;
    a1 = 1.0 / (1.0 + g * (g + k));
    a2 = g * a1;
    a3 = g * a2;
}

double SvfStage::process (double x, SvfShape shape)
{
    const double v3 = x - s2;
    const double v1 = a1 * s1 + a2 * v3;
    const double v2 = s2 + a2 * s1 + a3 * v3;
    s1 = flushed (2.0 * v1 - s1);
    s2 = flushed (2.0 * v2 - s2);
    switch (shape)
    {
        case SvfShape::lowpass: return flushed (v2);
        case SvfShape::highpass: return flushed ((x - k * v1) - v2);
        case SvfShape::bandpass: return flushed (k * v1);
        case SvfShape::notch: break;
    }
    return flushed (x - k * v1);
}

Svf::Svf (SvfShape s, double cutoffHz, double resonance, int slope, double sampleRate) : shape (s), count (slope == 24 ? 2 : 1)
{
    const double q = 0.5 * det::exp (resonance * ln40);    // 0.5 x 40^resonance
    double first = q, second = q;
    if (count == 2) switch (shape)
    {
        case SvfShape::lowpass:
        case SvfShape::highpass: first = butterworth; second = q / butterworth; break;    // the level at the cut-off stays Q
        case SvfShape::bandpass: first = second = q * narrow; break;                       // the -3 dB width stays cut-off / Q
        case SvfShape::notch: first = second = q / narrow; break;
    }
    stage[0] = SvfStage (cutoffHz, first, sampleRate);
    stage[1] = SvfStage (cutoffHz, second, sampleRate);
}

void applySvf (std::vector<double>& x, SvfShape shape, double cutoffHz, double resonance, int slope, double sampleRate)
{
    Svf f (shape, cutoffHz, resonance, slope, sampleRate);
    for (auto& v : x) v = f.process (v);
}

} // namespace sv::dsp
