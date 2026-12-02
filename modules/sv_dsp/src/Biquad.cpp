#include "sv/dsp/Biquad.h"

namespace sv::dsp {

void filterDf1 (std::vector<double>& x, const Biquad& f)
{
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    for (auto& v : x)
    {
        const double y = f.b0 * v + f.b1 * x1 + f.b2 * x2 - f.a1 * y1 - f.a2 * y2;
        x2 = x1; x1 = v; y2 = y1; y1 = y;
        v = y;
    }
}

} // namespace sv::dsp
