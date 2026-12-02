#pragma once
// Onset detection for breakbeat slicing, method tg.onset.flux/1 (analysis: its results are slice
// points the user can edit; they are not a hashed render path, so the C library's log/cos are used).
//
//  1. Mono mix (mean of the channels).
//  2. STFT, Hann window N = 1024 frames (2048 above 64 kHz), hop N/16, frames centred on c = f * hop.
//  3. Log-compressed magnitudes L = log(1 + (4000 / N) |X|), bins 1 .. N/2.
//  4. Spectral flux with a 2-frame lag and a 3-bin maximum filter on the reference frame
//     (SuperFlux-style: Boeck and Widmer, DAFx 2013; an independent implementation).
//  4b. The flux is summed in three bands (below 150 Hz, 150 Hz - 2 kHz, above 2 kHz), each band divided
//     by its own maximum, so a kick (a few low bins) counts as much as a snare or a hat.
//  5. Peaks: the largest value within +/- minGap/2 that exceeds
//     0.8 * local mean (+/- 50 ms) + delta * global maximum, delta = 0.04 - 0.04 * sensitivity.
//  6. Each peak is placed on the frame, from 3N/4 before to N after its frame centre, where the most
//     new energy starts: the energy of the next 1 ms against the loudest 0.5 ms of the 15 ms before,
//     taken separately for x^2 (lows) and (x[n] - x[n-1])^2 (highs), the larger ratio counting. A peak
//     whose best ratio is below 1.3 is a flux bump in a decay and is dropped. A peak within minGap of the
//     previous kept onset is the same hit (a flam) and is dropped: the onset is the earlier one.
// Slice points are then usually snapped back to a zero crossing (see ZeroCrossing.h).
#include "sv/dsp/ZeroCrossing.h"
#include <cstdint>
#include <vector>

namespace sv::dsp {

inline constexpr const char* onsetMethodVersion = "tg.onset.flux/1";

struct OnsetParams
{
    double sensitivity = 0.5;   // 0..1, higher finds quieter hits
    double minGapMs = 30.0;     // hits closer than this are one onset
};

struct Onset
{
    std::int64_t frame = 0;     // the frame the hit starts on
    double strength = 0;        // flux at the peak relative to the largest peak (0..1)
};

std::vector<Onset> detectOnsets (const PlanarView& pcm, double sampleRate, const OnsetParams& = {});

/** Moves a point back to the nearest zero crossing at or before it, within maxBack frames (the slice
    keeps the whole attack). Returns the point unchanged when there is none. */
std::int64_t snapBackToZeroCrossing (const PlanarView& pcm, std::int64_t frame, std::int64_t maxBack, Slope slope = Slope::any);

} // namespace sv::dsp
