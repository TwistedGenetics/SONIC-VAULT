#pragma once
// Internal to sv_similarity: the one place of the module that resamples with r8brain (ADR-0045). Not a public header.
#include <vector>

namespace sv::similarity::detail {

/** `y` read at `fromRate`, at `toRate`: r8brain-free-src 7.7, CDSPResampler24, `outLength` frames, in blocks of at most `maxBlock`. */
std::vector<double> resampleR8brain (const std::vector<double>& y, double fromRate, double toRate, int outLength, int maxBlock);

} // namespace sv::similarity::detail
