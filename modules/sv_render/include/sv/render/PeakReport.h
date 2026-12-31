#pragma once
// How loud a finished render is, before anything of it is played or written (D-71, Review 11 section 5; docs/research/editor/D71-D-CONTROLS.md). It only
// measures: nothing here, and nothing that calls it, turns a sound down, limits it or normalises it. No interface shows it yet.
//
// Two things are kept apart:
//   over full scale    a value above 1 in magnitude (0 dBFS). The edit still holds it exactly, and so does a 32-bit float file
//   clipped            a sample that encodeWav has to cut off, because a 16- or 24-bit file ends one step below +1. So +1.0 exactly is clipped (by one step) and is
//                      not over full scale, and a value a hair under -1 is over full scale and is not clipped
// What a device gets is a third thing (notes add up, a volume follows, an exchange adds up to 3.01 dB) and is not measured here.
#include "sv/render/Render.h"
#include <cstdint>

namespace sv::render {

struct PeakReport
{
    double peak = 0;                       // the largest |sample|, linear
    int channel = 0;                       // where it is first reached
    std::int64_t frame = -1;               // -1: no sound (no frames, or silence)
    double truePeak = 0;                   // tg.truepeak/1, as the render gives it: between the samples too; never below peak
    std::int64_t samples = 0;              // of all channels together
    std::int64_t overFullScale = 0;        // |x| > 1: EncodeStats::overSamples of a 32-bit float file
    std::int64_t clipped16 = 0, clipped24 = 0;   // EncodeStats::clippedSamples of a file without dither. Dither can move a sample beside the end by one step
    std::int64_t notFinite = 0;            // never, in a render; counted, so that it can never pass for quiet
};

/** Reads the render once. Any thread but the audio thread: it is a pass over the whole sound. */
PeakReport peakReport (const RenderedAudio&);
/** 20 log10 of a level; minus infinity for 0. */
double levelDb (double linear);
/** The most an equal-power exchange between two sounds of these peaks can reach: a sin t + b cos t, at most sqrt (a^2 + b^2). 3.01 dB over the louder at equal peaks. */
double exchangePeakBound (double a, double b);

} // namespace sv::render
