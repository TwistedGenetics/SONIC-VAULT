#pragma once
// Musical key detection: C++ port of the Python reference key/0.2.0-proto (prototypes/ai-dsp/svproto/
// key.py). Stream D, phase-4/ai-dsp. Not yet a registered production method (writes nothing). Validation
// and parity: docs/research/ai-dsp/PORT-VALIDATION.md.
//
// Method: resample to 22.05 kHz; 8192-point Hann STFT, hop 1024; median-filtering HPSS (17 frames x 81 bins),
// harmonic part only; tuning from the circular mean of peak deviations; peak chroma with harmonic weighting
// (a peak at harmonic h = 3, 5, 6 or 7 of a stronger lower peak counts 1/h; 2, 4 and 8 exempt: octave
// doublings); Pearson correlation with the 24 rotations of the Krumhansl-Kessler (default) or Temperley
// profiles. Gates (no key unless 'ok'): too_short (< 2 s), silent, percussive (harmonic part < 85 % of the
// energy), atonal (chroma entropy >= 0.985 or best correlation < 0.5), static_harmony (all 0.5 s segment
// chromas within cosine distance 0.15), ambiguous (margin < 0.02). Scores are raw correlations, not
// probabilities. Runs in the analysis worker (it allocates).
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace sv::analysis::ml {

inline constexpr const char* keyVersion = "key/0.2.0";   // port of key/0.2.0-proto

enum class KeyProfile { krumhansl, temperley };

struct KeyCandidate { int tonic = 0; bool minor = false; double r = 0; };

struct KeyResult
{
    std::string method = keyVersion;
    std::string gate;                       // ok | too_short | silent | percussive | atonal | static_harmony | ambiguous
    std::optional<int> tonic;               // pitch class, C = 0 (only when gate == ok)
    std::optional<bool> minor;
    std::optional<double> score, margin;    // best correlation; best minus second (raw)
    std::optional<double> tuningCents, harmonicRatio, harmonicChange;
    std::array<double, 12> chroma {};       // normalised to its maximum
    std::vector<KeyCandidate> candidates;   // best first, at most 5
    std::string name() const;               // "F# minor", or empty
};

KeyResult detectKey (const float* mono, std::int64_t frames, double sampleRate, KeyProfile profile = KeyProfile::krumhansl);

} // namespace sv::analysis::ml
