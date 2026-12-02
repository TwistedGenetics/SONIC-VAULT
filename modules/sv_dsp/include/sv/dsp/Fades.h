#pragma once
// Fade curves, method version tg.fade/1 (proposed; for review by the DSP authority).
//
// A curve maps the position x in [0, 1] to a gain g(x), with g(0) = 0 and g(1) = 1, non-decreasing:
//   linear       g = x
//   equal_power  g = sin(pi x / 2)                       (fade-in^2 + fade-out^2 = 1 across a crossfade)
//   s_curve      g = sin^2(pi x / 2) = (1 - cos(pi x)) / 2   (raised cosine)
//   exponential  g = (e^(k x) - 1) / (e^k - 1), k = 5 * 4^shape   (slow start; shape -1..1 -> k 1.25..20)
//   logarithmic  g = 1 - expo(1 - x) with the same k      (fast start; the mirror image)
// shape defaults to 0 (k = 5: -22 dB at the midpoint).
//
// Placement over N frames (stage 8, output frames):
//   fade-in:  frame k = 0 .. N-1 of the output gets g(k / N)      -> the first frame is silent and the
//             frame after the fade has gain 1;
//   fade-out: frame L-1-k (k = 0 .. N-1 from the end) gets g(k / N) -> the last frame is silent.
// So a fade-out is the time-reverse of a fade-in, and reverse(fade_in(x)) == fade_out(reverse(x)).
// When the fades overlap their gains multiply.
#include <cstdint>

namespace sv::dsp {

enum class FadeCurve { linear, equalPower, exponential, logarithmic, sCurve };

inline constexpr const char* fadeMethodVersion = "tg.fade/1";

/** k for the exponential and logarithmic curves. */
double fadeTension (double shape);

/** g(x) for x in [0, 1] (clamped). Deterministic (DetMath). */
double fadeGain (FadeCurve curve, double shape, double x);

/** Multiplies frames [0, n) of `samples` by the fade-in gains for an N-frame fade (n = min(N, length)). */
void applyFadeIn (double* samples, std::int64_t length, std::int64_t fadeFrames, FadeCurve curve, double shape);
/** Multiplies the last N frames by the fade-out gains. */
void applyFadeOut (double* samples, std::int64_t length, std::int64_t fadeFrames, FadeCurve curve, double shape);

} // namespace sv::dsp
