#pragma once
// Pitch-invariant summary vector `pitch-invariant-summary/0.1-proto`: the C++ port of
// prototypes/similarity/pitch_invariant.py (summary_from_audio), a candidate source for pitch variants
// (B-13, A-11; docs/research/similarity/ARCHITECTURE.md section 4.7). It decides nothing by itself.
//
// Input: contract C1 PCM only (sv::contracts::PcmSource), so it can run in the analysis worker; the
// first 11 s of the source are read in blocks.
// Pipeline (each step as in the Python reference):
// 1. Analysis signal: mono mean of the channels, the first round(11 * rate) frames, polyphase resampling
//    to 22,050 Hz at Fraction(22050, rate).limit_denominator(4000) (the fingerprint's resamplePoly, the
//    same design as scipy.signal.resample_poly), rounded to float32.
// 2. Log spectrum: |FFT|^2 of the Hann-windowed signal, zero-padded to max(2^15, the next power of two),
//    integrated (trapezoids) and averaged over log-frequency bands of 1/96 octave from 30 Hz to 11 kHz,
//    in dB relative to the loudest band, clamped at -60 dB (818 bands).
// 3. Spectral part: magnitudes of Fourier coefficients 1..128 of the mean-removed log spectrum, unit length.
// 4. Envelope part: frame levels (dB, 512-sample frames, hop 128, centred), from the first frame above
//    -30 dB to the last above -40 dB relative to the loudest, floor -50 dB, resampled to 32 points on a
//    normalised time axis, divided by 50, weighted 0.5.
// 5. The 160 values, scaled to unit length, as float32.
// The FFT is the module's own radix-2 FFT (src/Fft.h); no dependency. Parity with Python and its stated
// tolerances: tests/streams/similarity/test_pitch_invariant.cpp and RESULTS.md section 4.2.
#include "sv/contracts/PcmAccess.h"
#include "sv/core/Result.h"

#include <cstdint>
#include <vector>

namespace sv::similarity {

struct PitchInvariantSummary
{
    static constexpr const char* method = "pitch-invariant-summary/0.1-proto";
    static constexpr int dimension = 160;
    static constexpr int coefficients = 128;
    static constexpr int envelopePoints = 32;
    static constexpr double envelopeWeight = 0.5;
    static constexpr int analysisRate = 22050;
    static constexpr double maxSeconds = 11.0;
    static constexpr double fmin = 30.0;
    static constexpr double fmax = 11000.0;
    static constexpr int stepsPerOctave = 96;
    static constexpr double clampDb = 60.0;
    static constexpr int envelopeFrame = 512;
    static constexpr int envelopeHop = 128;
    static constexpr double onsetDb = -30.0;
    static constexpr double endDb = -40.0;
    static constexpr double floorDb = -50.0;
    static constexpr std::int64_t readBlockFrames = 65536;
};

/** The vector (unit length, PitchInvariantSummary::dimension values) of the first 11 s of a C1 source.
    Errors: the source's own read errors (read_range, read_error, source_changed), passed through;
    "invalid_pcm" when info() has no channels or a sample rate that is not a positive whole number;
    "too_short" when the source has no frames. Allocates; never call it on the audio thread. */
Result<std::vector<float>> pitchInvariantSummary (const contracts::PcmSource& source);

// ---- building blocks, exposed for the parity tests ---------------------------------------------------
namespace pitchinv {

/** Step 1 from the mono mix-down (all frames given; truncation to 11 s happens here). */
std::vector<float> analysisSignal (const std::vector<double>& mono, int sampleRate);
/** Step 2: the 818 band levels in dB. */
std::vector<double> logSpectrum (const std::vector<float>& y);
/** Step 3: 128 values, unit length. */
std::vector<double> shiftInvariant (const std::vector<double>& logSpectrum);

struct Envelope
{
    std::vector<double> shape;     // envelopePoints values, already divided by 50 (not yet weighted)
    int onsetFrame = 0;
    int endFrame = 0;
    int frames = 0;
};
/** Step 4. */
Envelope envelope (const std::vector<float>& y);
/** Steps 2 to 5 from the analysis signal. */
std::vector<float> summary (const std::vector<float>& y);

} // namespace pitchinv
} // namespace sv::similarity
