#pragma once
// Parametric EQ bands, method tg.eq.biquad/1 (docs/research/editor/DSP-SPECIFICATIONS.md §10): the W3C
// Audio EQ Cookbook (R. Bristow-Johnson) biquads in their "Q" form, minimum phase, coefficients from
// DetMath so they are bit-identical on every platform.
#include "sv/dsp/Biquad.h"

namespace sv::dsp {

inline constexpr const char* eqMethod = "tg.eq.biquad/1";

enum class EqKind { peak, lowShelf, highShelf, highpass, lowpass };

/** The cookbook band for f0 < sampleRate / 2 (the caller refuses the rest), divided by a0. gainDb is
    ignored for highpass and lowpass (the caller refuses a nonzero one). */
Biquad eqBand (EqKind kind, double f0, double gainDb, double q, double sampleRate);

/** One band applied to x: a peak or shelf band with gain 0 dB is the identity and is skipped (Direct
    Form I would add up to ~1e-12 of rounding, §10); otherwise filterDf1 with eqBand. */
void applyEqBand (std::vector<double>& x, EqKind kind, double f0, double gainDb, double q, double sampleRate);

} // namespace sv::dsp
