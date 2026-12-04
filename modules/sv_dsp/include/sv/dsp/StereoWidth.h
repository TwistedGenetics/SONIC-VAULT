#pragma once
// Stereo width, method tg.width/1 (docs/research/editor/DSP-SPECIFICATIONS.md §11): L' = a L + b R,
// R' = b L + a R with a = (1 + w)/2, b = (1 - w)/2 (the mid kept, the side times w). w = 1 changes
// nothing. Bass mono is not part of /1 (refused by the renderer).
#include <vector>

namespace sv::dsp {

inline constexpr const char* widthMethod = "tg.width/1";

void applyStereoWidth (std::vector<double>& left, std::vector<double>& right, double width);

} // namespace sv::dsp
