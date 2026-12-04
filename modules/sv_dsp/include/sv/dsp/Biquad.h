#pragma once
// A second-order section in Direct Form I, double precision, zero initial state:
//   y[n] = b0 x[n] + b1 x[n-1] + b2 x[n-2] - a1 y[n-1] - a2 y[n-2], evaluated left to right
// (coefficients already divided by a0). Used by tg.loudness/1 (K-weighting) and tg.eq.biquad/1; the
// fixed order of operations keeps the output bit-identical on every platform (-ffp-contract=off).
#include <vector>

namespace sv::dsp {

struct Biquad { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };

/** Filters x in place, from a zero state. */
void filterDf1 (std::vector<double>& x, const Biquad& f);

} // namespace sv::dsp
