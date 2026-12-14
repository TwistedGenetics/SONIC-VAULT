#pragma once
// Musical key detection: C++ port of the Python references key/0.3.0-proto (the default), key/0.2.0-proto, key/0.4.0-proto,
// key/0.5.0-proto and key/0.6.0-proto
// (prototypes/ai-dsp/svproto/key.py). Stream D, phase-4/ai-dsp. Not yet a registered production method (writes nothing). Validation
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
// key/0.3.0 adds two rules (findings F-D11 and F-D12):
//   opening bass    when the best key is major and the lowest strong note (within 20 dB of the strongest
//                   partial, from 25 Hz) of the first frame within 10 dB of the loudest is the tonic of its
//                   relative minor, and that minor key correlates at least 0.5, the relative minor is reported
//                   (tonicEvidence "opening_bass"; score is its correlation, margin the relative pair's lead
//                   over every other key). Major to minor only.
//   single series   the harmony is also static when every loud 0.5 s segment is one harmonic series (>= 90 %
//                   of its partial energy within 30 cents of multiples of its lowest strong partial) on the
//                   same lowest partial (within 50 cents): one note, whatever its detune or beating.
// key/0.4.0 (port of key/0.4.0-proto; selectable, not the default until the reviewer has seen the evidence, E-116)
// applies the Review 02 policies: the first chord decides nothing (no opening-bass rule), and relative major/minor
// ambiguity is reported. When the best key's relative correlates at least 0.5, the pair is decided by the minor
// key's raised 7th (>= 0.15 of the strongest chroma value: "leading_tone") or by one tonic being the lowest strong
// note of frames within 20 dB of the loudest at least 3 times as often as the other ("bass"); otherwise the gate
// is relative_ambiguous and relativePair holds both keys. The margin is then the pair's lead over every other key.
// key/0.5.0 (port of key/0.5.0-proto; selectable, not the default, E-116; it has no untouched validation, since fresh9
// was declared used on 14 December 2026) adds two corrections to 0.4.0:
//   full segments   (F-D12) the harmonic-change and single-series tests use only full 0.5 s segments; the partial last
//                   segment (a release tail) is left out unless no segment is full;
//   scale fit       (F-D24, F-D25) before the profile chooses, the keys are narrowed to those whose scale (major; natural
//                   minor plus the raised 7th) leaves the least chroma energy outside it, with their relative keys; the
//                   best of them by the profile and its relative form the pair, decided as in 0.4.0 whatever the
//                   relative's correlation; the margin is the pair's lead over the best other narrowed key (1.0 when
//                   there is none), and the atonal gate uses the chosen key's correlation.
// key/0.6.0 (port of key/0.6.0-proto; selectable, not the default, E-116; judged once by fresh11) adds two rules to 0.5.0
// (findings F-D24 and F-D12):
//   scale ambiguity a pitch class is used when, in at least one loud full segment, it reaches 0.2 of that segment's
//                   strongest pitch class; when the used pitch classes lie in the scales (natural minor plus raised 7th,
//                   which holds the relative major's) of two or more relative pairs, the gate is scale_ambiguous: no
//                   key; scalePairs holds the pairs with the strongest presence outside each one's scale;
//   one chord       the harmony is also static when every used pitch class stays, in every loud full segment, at 0.2 or
//                   more of its own largest share (oneChord).
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace sv::analysis::ml {

inline constexpr const char* keyVersion = "key/0.3.0";      // port of key/0.3.0-proto (the default)
inline constexpr const char* keyVersion020 = "key/0.2.0";   // port of key/0.2.0-proto, kept selectable
inline constexpr const char* keyVersion040 = "key/0.4.0";   // port of key/0.4.0-proto, selectable (KeyMethod::v040)
inline constexpr const char* keyVersion050 = "key/0.5.0";   // port of key/0.5.0-proto, selectable (KeyMethod::v050)
inline constexpr const char* keyVersion060 = "key/0.6.0";   // port of key/0.6.0-proto, selectable (KeyMethod::v060)

enum class KeyProfile { krumhansl, temperley };
enum class KeyMethod { v020, v030, v040, v050, v060 };

struct KeyCandidate { int tonic = 0; bool minor = false; double r = 0; };
struct ScalePair { int majorTonic = 0; int minorTonic = 0; double outside = 0; };   // 0.6.0: strongest presence outside

struct KeyResult
{
    std::string method = keyVersion;
    std::string gate;                       // ok | too_short | silent | percussive | atonal | static_harmony | ambiguous
                                            // | relative_ambiguous (0.4.0) | scale_ambiguous (0.6.0)
    std::optional<int> tonic;               // pitch class, C = 0 (only when gate == ok)
    std::optional<bool> minor;
    std::optional<double> score, margin;    // best correlation; best minus second (raw)
    std::optional<double> tuningCents, harmonicRatio, harmonicChange;
    std::array<double, 12> chroma {};       // normalised to its maximum
    std::vector<KeyCandidate> candidates;   // best first, at most 5 (profile correlations)
    std::optional<int> openingBass;         // 0.3.0: pitch class of the opening's lowest strong note
    std::string tonicEvidence;              // 0.3.0: "profile" or "opening_bass"; 0.4.0: "profile", "leading_tone" or "bass"
    std::optional<bool> singleSeries;       // 0.3.0: every loud segment is one harmonic series
    std::vector<KeyCandidate> relativePair; // 0.4.0: the major and the minor key (in that order) when relative_ambiguous
    std::optional<std::array<double, 12>> bassChroma; // 0.4.0: share of counted frames whose lowest strong note has each pitch class
    std::vector<ScalePair> scalePairs;      // 0.6.0: the relative pairs whose scale holds every used pitch class, least first
    std::optional<bool> oneChord;           // 0.6.0: the chord tones sound in every loud full segment
    std::string name() const;               // "F# minor", or empty
};

KeyResult detectKey (const float* mono, std::int64_t frames, double sampleRate, KeyProfile profile = KeyProfile::krumhansl,
                     KeyMethod method = KeyMethod::v030);

} // namespace sv::analysis::ml
