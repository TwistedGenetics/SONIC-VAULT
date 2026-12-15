#pragma once
// Peaks for drawing a waveform at any zoom straight from PCM (the editor's zoomed views; never from
// the overview cache, SHARED-ARCHITECTURE §3.3). Column k covers frames
// [start + floor(k * len / columns), start + floor((k + 1) * len / columns)), len = end - start, so
// every frame belongs to exactly one column. When there are more columns than frames, a column
// with no frame shows the frame at its left boundary (min = max = that sample).
#include <cstdint>
#include <vector>

namespace sv::dsp {

struct ColumnPeak { float min = 0, max = 0; };

std::vector<ColumnPeak> columnPeaks (const float* samples, std::int64_t frames, std::int64_t start, std::int64_t end, int columns);

} // namespace sv::dsp
