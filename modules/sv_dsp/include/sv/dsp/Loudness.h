#pragma once
// Integrated loudness, method tg.loudness/1 (docs/research/editor/DSP-SPECIFICATIONS.md §4): ITU-R
// BS.1770-4 for one or two channels (weights 1). K-weighting coefficients from the analog-prototype
// parameters libebur128 uses (MIT; numbers only, no code), which reproduce BS.1770-4's published 48 kHz
// coefficients; tan, exp and log from DetMath, Direct Form I biquads in a fixed order, so the result is
// bit-identical on every platform. Not the product's analysis meter (sv_analysis uses libebur128).
#include <cstdint>
#include <optional>
#include <vector>

namespace sv::dsp {

inline constexpr const char* loudnessMethod = "tg.loudness/1";

struct Biquad { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };
struct KWeighting { Biquad shelf, highPass; };

/** The two K-weighting stages at `sampleRate`. */
KWeighting kWeighting (double sampleRate);

/** Block length round(0.4 fs) and hop round(0.1 fs), in frames (round half to even, exact for integer rates). */
std::int64_t loudnessBlockFrames (int sampleRate);
std::int64_t loudnessHopFrames (int sampleRate);

/** BS.1770-4 integrated loudness (LKFS) of one or two channels of equal length at an integer rate.
    nullopt when the signal is shorter than one block or no block passes the -70 LKFS gate. */
std::optional<double> integratedLoudness (const std::vector<std::vector<double>>& channels, int sampleRate);

} // namespace sv::dsp
