#pragma once
// The filter, method tg.svf/1 (docs/research/editor/SPEC-SVF-1.md): a trapezoidal (topology-preserving) state-variable filter in
// double precision, one or two stages, coefficients from DetMath, so the bytes are the same on every platform. Fixed parameters only: the
// proof of stability covers nothing else. It never limits, clips or changes the level: at resonance 1 a tone can grow by 26 dB.
// Not transparent for very quiet sound: a result or a state under 2^-100 becomes 0, also where the source holds an ordinary float there (addendum 2).
#include <array>
#include <vector>

namespace sv::dsp {

inline constexpr const char* svfMethod = "tg.svf/1";

enum class SvfShape { lowpass, highpass, bandpass, notch };

inline constexpr double svfMinCutoff = 20;
/** The highest cut-off at a sample rate: 0.45 of it, at most 30 kHz. */
double svfMaxCutoff (double sampleRate);
/** The slopes of tg.svf/1: 12 (one stage) and 24 (two). For band and notch these are 2 and 4 poles, not slopes. */
constexpr bool svfHasSlope (long long dbPerOctave) { return dbPerOctave == 12 || dbPerOctave == 24; }

/** One stage and its state for one channel. */
struct SvfStage
{
    double k = 0, a1 = 0, a2 = 0, a3 = 0;
    double s1 = 0, s2 = 0;
    SvfStage() = default;
    SvfStage (double cutoffHz, double q, double sampleRate);
    double process (double x, SvfShape shape);
};

/** The stages in their order; the second is used at 24 only. */
struct Svf
{
    /** cutoffHz within the limits above, resonance 0..1, slope 12 or 24: the caller refuses the rest. */
    Svf (SvfShape shape, double cutoffHz, double resonance, int slope, double sampleRate);
    double process (double x)
    {
        x = stage[0].process (x, shape);
        return count == 2 ? stage[1].process (x, shape) : x;
    }
    /** Every state is exactly 0. */
    bool atRest() const { return stage[0].s1 == 0 && stage[0].s2 == 0 && (count == 1 || (stage[1].s1 == 0 && stage[1].s2 == 0)); }

    SvfShape shape;
    int count;
    std::array<SvfStage, 2> stage;
};

/** A whole channel in place, from rest. */
void applySvf (std::vector<double>& x, SvfShape shape, double cutoffHz, double resonance, int slope, double sampleRate);

} // namespace sv::dsp
