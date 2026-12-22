#pragma once
// PROPOSAL, EVALUATION COPY ONLY (D-52 §3; reviewer package docs/parallel/review-04/stream-C.md, item H1).
// This is NOT the T2 instrument. SineFit.h, the S-5 test, its thresholds and its verdict are unchanged, and the
// H1 finding test stays gating. Nothing in the harness, sv_s5_eval or sv_s5_pghi calls this file.
// The proposal the reviewer is asked to decide: start the criterion's four-parameter fit (SineFit.h, unchanged
// and called as it is) from the harness's zero-crossing estimate instead of from the nominal frequency.
#include "SineFit.h"
#include "eval/StretchHarness.h"

namespace svtest::eval::proposal {

/** fitMiddle started at the zero-crossing frequency of the same signal; at the nominal frequency if the signal
    has fewer than two rising zero crossings in its middle 80 %. */
inline svtest::sinefit::Fit fitMiddleFromZeroCrossings (const std::vector<double>& y, double nominalHz, int rate)
{
    const double z = svtest::eval::detail::frequency (y, rate);
    return svtest::sinefit::fitMiddle (y, z > 0 ? z : nominalHz, rate);
}

} // namespace svtest::eval::proposal
