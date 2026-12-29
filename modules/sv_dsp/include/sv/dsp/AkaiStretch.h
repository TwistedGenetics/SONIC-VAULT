#pragma once
// The "Classic Akai style" time stretch: fixed cycles of the source, each read from the place the output has
// reached in source time, joined in one of three ways. A character stage (DSP-SPECIFICATIONS §8, §13): the cycle
// rate that is heard is intended. The name says a style; nothing here claims to emulate a machine (D-41).
//
// Ported from Twisted Genetics' own code (D-19), changed to double precision and without its pitch shift:
//   repository  TwistedGenetics/Paula-s-Revenge
//   path        Source/engine/TimeStretch.h, Source/engine/TimeStretch.cpp (cyclicStretch, cycleSamples)
//   commit      e9348ec2723df1138a1425829bb9d2944d6b3e27
// That file's fourth mode is left out: its licence is not cleared.
#include "sv/dsp/Stretcher.h"
#include <functional>
#include <vector>

namespace sv::dsp {

/** classic: a straight-line cross-fade over 2/3 of a cycle. revised: each cycle's start moved by at most 1/20 of a
    cycle to where the wave matches best, and a cross-fade over 0.3 of a cycle. hard: cycles butted, joins can click. */
enum class AkaiMode { classic, revised, hard };

inline constexpr double akaiMinRatio = 0.25, akaiMaxRatio = 4.0;
/** The cycle length is in samples at 44.1 kHz (recipe time.akai.cycle_length, 20 to 2000). */
inline constexpr int akaiMinCycle = 20, akaiMaxCycle = 2000, akaiDefaultCycle = 1000;

/** "tg.akai.classic/1", "tg.akai.revised/1", "tg.akai.hard/1". */
const char* akaiMethod (AkaiMode);
/** The cycle in frames at `sampleRate`: round (cycleLength x sampleRate / 44100), at least 4. */
std::int64_t akaiCycleFrames (int cycleLength, double sampleRate);
/** The cross-fade at the start of every cycle but the first, in frames (0 for hard). */
std::int64_t akaiFadeFrames (AkaiMode, std::int64_t cycleFrames);

class AkaiStretcher : public OfflineStretcher
{
public:
    AkaiStretcher (AkaiMode mode, int cycleLength) : mode_ (mode), cycle_ (cycleLength) {}
    /** Where a cycle begins: its output frame, and the source position it reads from (frame + fraction). */
    struct Join { std::int64_t out = 0, source = 0; double fraction = 0; };

    StretchInfo info() const override;
    /** False when cancelled, or for a ratio outside 0.25 to 4, a cycle length outside 20 to 2000, a pitch ratio
        other than 1, formants kept, or empty audio. All channels use the same joins. */
    bool process (const StretchRequest&, const double* const* in, std::int64_t inFrames,
                  double* const* out, std::int64_t outFrames, const std::atomic<bool>* cancel) override;
    /** Asked before every cycle, as well as the flag of process(): true stops it. */
    std::function<bool()> cancelled;
    double mapPosition (double inputFrame) const override { return inputFrame * ratio_; }
    /** The cycles of the last request, in order. */
    const std::vector<Join>& joins() const { return joins_; }

private:
    AkaiMode mode_;
    int cycle_;
    double ratio_ = 1;
    std::vector<Join> joins_;
};

} // namespace sv::dsp
