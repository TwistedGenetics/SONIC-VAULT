#pragma once
// True-peak measurement after ITU-R BS.1770-4 Annex 2, method tg.truepeak/1: oversample 4x with a
// linear-phase low-pass interpolator, take the largest absolute value, report it in dBTP.
//
// The interpolator is this method's own (the Annex's 48-tap example filter is not copied): a 97-tap
// Kaiser-windowed sinc (beta 8), cut-off at the input Nyquist, split into four 24/25-tap phases, each
// phase normalised to unity gain at DC. Phase 0 is exactly the input samples (the sinc's zeros fall on
// them), so the true peak is never below the sample peak. Signals are taken as zero outside the
// buffer. The float input is not attenuated by 12.04 dB as the Annex does for fixed-point
// arithmetic. Coefficients come from deterministic arithmetic (DetMath), so the result is identical
// on every platform. Any 4x meter under-reads a sine of frequency f by up to cos(pi f / (4 fs)) (its
// peak can fall midway between oversampled points): 0.05 dB at fs/8, 0.38 dB at 0.75 Nyquist.
// Checked against the analytic amplitude of sines and against libebur128 (tests).
#include <cstdint>

namespace sv::dsp {

inline constexpr const char* truePeakMethodVersion = "tg.truepeak/1";

/** Largest |x| of the 4x-oversampled signal (linear). */
double truePeak (const double* samples, std::int64_t frames);
double truePeak (const float* samples, std::int64_t frames);

} // namespace sv::dsp
