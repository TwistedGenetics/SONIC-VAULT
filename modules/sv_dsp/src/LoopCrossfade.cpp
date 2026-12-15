// Ported from Paula's Revenge, Source/engine/SampleTools.cpp prv::crossfadeLoop, commit
// e9348ec2723df1138a1425829bb9d2944d6b3e27 (see LoopCrossfade.h for what changed).
#include "sv/dsp/LoopCrossfade.h"
#include "sv/dsp/DetMath.h"

namespace sv::dsp {

void loopCrossfadeWeights (FadeCurve curve, double t, double& wEnd, double& wStart)
{
    switch (curve)
    {
        case FadeCurve::linear: wEnd = 1.0 - t; wStart = t; return;
        case FadeCurve::equalPower:
            wStart = det::sinQuarter (det::halfPi * t);
            wEnd = det::sinQuarter (det::halfPi * (1.0 - t));
            return;
        default:
        {
            const double g = fadeGain (curve, 0.0, t);
            wEnd = 1.0 - g; wStart = g;
            return;
        }
    }
}

bool loopCrossfadeFits (std::int64_t loopStart, std::int64_t loopEnd, std::int64_t fade)
{
    return fade > 0 && loopStart >= 0 && loopEnd > loopStart && fade <= loopStart && fade <= (loopEnd - loopStart) / 2;
}

bool applyLoopCrossfade (double* d, std::int64_t length, std::int64_t ls, std::int64_t le, std::int64_t fade, FadeCurve curve)
{
    if (! loopCrossfadeFits (ls, le, fade) || le > length) return false;
    // what plays just before the loop end turns into what played just before the loop start, so
    // jumping from the end to the start continues the same sound
    for (std::int64_t k = 0; k < fade; ++k)
    {
        const double t = (double) (k + 1) / (double) fade;
        double wEnd = 0, wStart = 0;
        loopCrossfadeWeights (curve, t, wEnd, wStart);
        const std::int64_t dst = le - fade + k, src = ls - fade + k;
        d[dst] = d[dst] * wEnd + d[src] * wStart;
    }
    return true;
}

} // namespace sv::dsp
