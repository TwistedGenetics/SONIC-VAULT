#pragma once
// Deterministic elementary functions for hashed render paths (doc 11 §2.1: no std:: maths whose
// results differ between C libraries in code whose output is hashed). Only IEEE-754 double +, -, *, /
// (correctly rounded everywhere), exact scaling by powers of two and round-to-nearest are used, in a
// fixed order, so results are bit-identical on every compiler and platform that builds with
// -ffp-contract=off and without fast-math. Accuracy against the C library is tested (a few ulp).
#include <cstdint>

namespace sv::dsp::det {

inline constexpr double pi = 3.14159265358979323846;
inline constexpr double halfPi = 1.57079632679489661923;
inline constexpr double ln2 = 0.69314718055994530942;
inline constexpr double ln10Over20 = 0.11512925464970228420;   // ln(10) / 20: dB -> natural log of gain

/** e^x for |x| <= 700 (larger magnitudes saturate to 0 or the largest finite double). */
double exp (double x);
/** sin(x) for x in [0, pi/2] (the range the fade curves use); other x are folded into it by symmetry. */
double sinQuarter (double x);
/** 10^(dB/20). */
double dbToGain (double db);
/** Natural logarithm for x > 0 (exact frexp reduction, atanh series); -inf for 0, NaN below. */
double log (double x);
/** 20 log10(x) for x > 0 (gain to dB); -inf for 0. */
double gainToDb (double x);
/** tan(x) for x in [0, pi/2): sinQuarter(x) / sinQuarter(pi/2 - x) (the K-weighting filter design). */
double tan (double x);

} // namespace sv::dsp::det
