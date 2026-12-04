#include "sv/dsp/StereoWidth.h"

namespace sv::dsp {

void applyStereoWidth (std::vector<double>& left, std::vector<double>& right, double width)
{
    if (width == 1.0) return;   // unchanged, even the sign of a zero
    const double a = (1.0 + width) / 2.0, b = (1.0 - width) / 2.0;
    for (std::size_t n = 0; n < left.size() && n < right.size(); ++n)
    {
        const double l = left[n], r = right[n];
        left[n] = a * l + b * r;
        right[n] = b * l + a * r;
    }
}

} // namespace sv::dsp
