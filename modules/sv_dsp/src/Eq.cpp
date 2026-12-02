#include "sv/dsp/Eq.h"
#include "sv/dsp/DetMath.h"

namespace sv::dsp {

Biquad eqBand (EqKind kind, double f0, double gainDb, double q, double fs)
{
    const double w0 = 2.0 * det::pi * f0 / fs;
    const double c = det::sinQuarter (det::halfPi - w0), s = det::sinQuarter (w0), alpha = s / (2.0 * q);
    const double A = det::dbToGain (gainDb / 2.0), sqrtA = det::dbToGain (gainDb / 4.0);   // 10^(g/40), 10^(g/80)
    double b0 = 1, b1 = 0, b2 = 0, a0 = 1, a1 = 0, a2 = 0;
    switch (kind)
    {
        case EqKind::lowpass:
            b0 = (1.0 - c) / 2.0; b1 = 1.0 - c; b2 = (1.0 - c) / 2.0;
            a0 = 1.0 + alpha; a1 = -2.0 * c; a2 = 1.0 - alpha;
            break;
        case EqKind::highpass:
            b0 = (1.0 + c) / 2.0; b1 = -(1.0 + c); b2 = (1.0 + c) / 2.0;
            a0 = 1.0 + alpha; a1 = -2.0 * c; a2 = 1.0 - alpha;
            break;
        case EqKind::peak:
            b0 = 1.0 + alpha * A; b1 = -2.0 * c; b2 = 1.0 - alpha * A;
            a0 = 1.0 + alpha / A; a1 = -2.0 * c; a2 = 1.0 - alpha / A;
            break;
        case EqKind::lowShelf:
            b0 = A * ((A + 1.0) - (A - 1.0) * c + 2.0 * sqrtA * alpha);
            b1 = 2.0 * A * ((A - 1.0) - (A + 1.0) * c);
            b2 = A * ((A + 1.0) - (A - 1.0) * c - 2.0 * sqrtA * alpha);
            a0 = (A + 1.0) + (A - 1.0) * c + 2.0 * sqrtA * alpha;
            a1 = -2.0 * ((A - 1.0) + (A + 1.0) * c);
            a2 = (A + 1.0) + (A - 1.0) * c - 2.0 * sqrtA * alpha;
            break;
        case EqKind::highShelf:
            b0 = A * ((A + 1.0) + (A - 1.0) * c + 2.0 * sqrtA * alpha);
            b1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * c);
            b2 = A * ((A + 1.0) + (A - 1.0) * c - 2.0 * sqrtA * alpha);
            a0 = (A + 1.0) - (A - 1.0) * c + 2.0 * sqrtA * alpha;
            a1 = 2.0 * ((A - 1.0) - (A + 1.0) * c);
            a2 = (A + 1.0) - (A - 1.0) * c - 2.0 * sqrtA * alpha;
            break;
    }
    return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
}

void applyEqBand (std::vector<double>& x, EqKind kind, double f0, double gainDb, double q, double fs)
{
    if (gainDb == 0 && (kind == EqKind::peak || kind == EqKind::lowShelf || kind == EqKind::highShelf)) return;
    filterDf1 (x, eqBand (kind, f0, gainDb, q, fs));
}

} // namespace sv::dsp
