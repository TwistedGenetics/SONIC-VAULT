#pragma once
// Breaks for the onset instrument tg.eval.onset/2. The generators are those of the slicing evaluation and of B5 (HeldOutBreaks.h), with more variety of spacing, level and decay in the separated set.
// The seeds are not here: development uses 910000 and 920000, the held-out ones are registered in PREREGISTRATION.md before they are used.
#include "../slicefit/HeldOutBreaks.h"

namespace svtest::onset2 {

/** 24 dense breaks: every pattern (rolls, ghosts, busy hats), humanised, flams, room, 12 bit, mono, 44.1, 48 and 96 kHz, noise floor -80 or -50 dB. The same mixture as B5's set D. */
inline std::vector<breaks::Break> dense (std::uint64_t firstSeed, double tempoOffset) { return slicefit::dense (firstSeed, tempoOffset); }

/** 24 separated breaks: B5's set S. */
inline std::vector<breaks::Break> separated (std::uint64_t firstSeed, double tempoOffset) { return slicefit::separated (firstSeed, tempoOffset); }

} // namespace svtest::onset2
