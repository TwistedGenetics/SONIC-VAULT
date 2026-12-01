#include "sv/dsp/DetMath.h"
#include <cmath>

namespace sv::dsp::det {

double exp (double x)
{
    if (x != x) return x;
    if (x > 709.0) return 1.7976931348623157e308;
    if (x < -745.0) return 0.0;
    // x = n ln2 + r, |r| <= ln2 / 2. Cody-Waite split of ln2: the high part has 32 significant bits,
    // so n * ln2Hi is exact for |n| < 2^20.
    constexpr double ln2Hi = 6.93147180369123816490e-01;
    constexpr double ln2Lo = 1.90821492927058770002e-10;
    const double n = std::nearbyint (x / ln2);                  // IEEE round to nearest, exact operation
    const double r = (x - n * ln2Hi) - n * ln2Lo;
    // e^r by its Taylor series to r^17/17! (truncation below 1e-19 for |r| <= 0.347), Horner form
    double p = 1.0;
    for (int k = 17; k >= 1; --k) p = 1.0 + p * r / (double) k;
    return std::ldexp (p, (int) n);                             // exact scaling by 2^n (normal range)
}

double sinQuarter (double x)
{
    // fold into [0, pi/2]: sin(-x) = -sin(x), sin(pi - x) = sin(x)
    double sign = 1.0;
    if (x < 0) { x = -x; sign = -1.0; }
    while (x > pi) x -= 2 * pi;
    if (x < 0) { x = -x; sign = -sign; }
    if (x > halfPi) x = pi - x;
    // Taylor series to x^25/25! (truncation below 1e-20 on [0, pi/2]), nested Horner form in x^2
    const double x2 = x * x;
    double p = 1.0;
    for (int k = 12; k >= 1; --k) p = 1.0 - p * x2 / (double) ((2 * k) * (2 * k + 1));
    return sign * x * p;
}

double dbToGain (double db) { return exp (db * ln10Over20); }

} // namespace sv::dsp::det
