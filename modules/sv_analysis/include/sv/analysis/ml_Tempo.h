#pragma once
// Tempo (BPM) estimation: C++ port of the Python reference tempo/0.2.0-proto (prototypes/ai-dsp/svproto/
// tempo.py). Stream D, phase-4/ai-dsp. Not yet a registered production method: it writes nothing and is
// not called by the scanner; its version names the reference it ports. Validation and parity:
// docs/research/ai-dsp/PORT-VALIDATION.md.
//
// Method (details in the reference): resample to 22.05 kHz; spectral-flux onset strength (1024-point Hann,
// hop 128); biased autocorrelation; salience = mean ACF over up to 8 multiples of the beat period within
// 0.7 of the envelope; the maximum over one preferred octave [lo, 2 lo) (default 88-176 BPM, an open owner
// question) with parabolic refinement; half and double kept as candidates; loop snapping to 60 n / duration
// (n = 8, 16, 32, 64 beats) when within 1.5 % and the loop seam correlates >= 0.7.
// Gates: too_short (< 2 s), silent (< -60 dBFS), not_rhythmic (< 4 onsets; or, with >= 8 onsets, the best
// salience over {T/2, T, 2T} < 0.2; with fewer, the salience at T < 0.2).
// Runs in the analysis worker, never on the audio or message thread (it allocates).
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace sv::analysis::ml {

inline constexpr const char* tempoVersion = "tempo/0.2.0";   // port of tempo/0.2.0-proto

struct TempoCandidate { double bpm = 0; std::optional<double> salience; };

struct TempoResult
{
    std::string method = tempoVersion;
    std::string gate;                      // ok | too_short | silent | not_rhythmic
    std::optional<double> bpm;
    std::optional<double> score;           // salience at the chosen tempo (raw, uncalibrated)
    std::optional<double> familyScore;     // best salience over {T/2, T, 2T}
    std::optional<double> unsnappedBpm;
    bool snapped = false;
    int loopBeats = 0;
    std::optional<double> seamCorrelation;
    std::vector<TempoCandidate> candidates; // T/2, T, 2T
    int onsets = 0;
};

struct TempoSettings
{
    double preferredLo = 88.0;
    bool snap = true;
};

/** mono: frames samples at sampleRate (integer rates). */
TempoResult estimateTempo (const float* mono, std::int64_t frames, double sampleRate, const TempoSettings& settings = {});

/** Onset strength at 22.05 kHz / 128 (172.27 frames per second), N_FFT zeros prepended. Exposed for tests. */
std::vector<double> onsetStrength (const std::vector<double>& x, double sampleRate);

} // namespace sv::analysis::ml
