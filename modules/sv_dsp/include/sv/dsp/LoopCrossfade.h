#pragma once
// Baked loop crossfade (recipe stage 7), method tg.loop-xfade/1.
//
// Ported from Paula's Revenge (repository TwistedGenetics/Paula-s-Revenge, path
// Source/engine/SampleTools.cpp, function prv::crossfadeLoop, commit
// e9348ec2723df1138a1425829bb9d2944d6b3e27; Twisted Genetics, all rights reserved, reuse approved by
// D-19). Kept: the alignment. The `fade` frames before the loop end are blended towards the `fade`
// frames before the loop start, with t = (k + 1) / fade, so the last frame before the loop end becomes
// the frame before the loop start and the jump from loop end to loop start continues the sound that
// precedes the loop start. Room: fade <= loop start (audio before it) and fade <= loop length / 2.
// Changed: float64 planar buffers instead of int16 instrument data (no 16-bit clipping); no
// Instrument type; curves: linear (the original), equal power (cos/sin, for uncorrelated material),
// and the other tg.fade/1 curves as equal-gain blends; deterministic maths (DetMath); refuses instead
// of silently shortening when there is no room.
#include "sv/dsp/Fades.h"
#include <cstdint>

namespace sv::dsp {

inline constexpr const char* loopCrossfadeMethodVersion = "tg.loop-xfade/1";

/** Blend weights at position t in (0, 1]: the frame before the loop end gets
    a = wEnd(t) * end + wStart(t) * pre-loop-start. Linear: 1 - t, t. Equal power: cos, sin of pi t / 2.
    Others: 1 - g(t), g(t) with g the tg.fade/1 curve (shape 0). */
void loopCrossfadeWeights (FadeCurve curve, double t, double& wEnd, double& wStart);

/** True when a crossfade of `fade` frames fits: 0 < fade <= loopStart and fade <= (loopEnd - loopStart) / 2. */
bool loopCrossfadeFits (std::int64_t loopStart, std::int64_t loopEnd, std::int64_t fade);

/** Crossfades one channel in place; [loopStart, loopEnd) in this buffer's frames. False (and nothing
    changed) when it does not fit. */
bool applyLoopCrossfade (double* samples, std::int64_t length, std::int64_t loopStart, std::int64_t loopEnd, std::int64_t fade, FadeCurve curve);

} // namespace sv::dsp
