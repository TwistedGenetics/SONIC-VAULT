#pragma once
// Pitch-variant check `pitch-variant/0.1-proto` (B-13): the C++ port of prototypes/similarity/
// pitch_variants.py. A pitch variant is the same recording at another pitch, repitched like a sampler
// (varispeed: pitch and duration change together) or pitch-shifted with its duration kept. Until the
// owner's decision 7 it is its own kind, "pitch_variant": a pair suggestion with a score, the estimated
// shift and the likely mode. Nothing here groups items, deletes, moves or merges anything, or writes
// anywhere; a suggestion carries no automatic action (ARCHITECTURE.md sections 3 and 4.7).
//
// Per item, from contract C1 PCM only (preparePitchVariantItem): the mono mean of the first 11 s,
// resampled to 22,050 Hz as float32 (the pitch-invariant summary's analysis signal), the whole file's
// duration, its fingerprint/0.1-proto, and its log spectrum (1/96 octave, 40 Hz to 10 kHz, dB).
// Per pair (verifyPitchVariant), as the Python reference:
// 1. shift candidates: the 3 highest local maxima (parabola-refined) of the log spectra's Pearson
//    correlation over +/-12.5 semitones, at least 0.5 semitone from zero, and the duration ratio;
// 2. timbre gate: a candidate is kept if the log spectra correlate by at least 0.9 at that shift;
// 3. restoration: b is read at a sample rate r times lower and resampled to the fingerprint's 11,025 Hz,
//    by the chosen Restorer;
// 4. the fingerprint compared as it is (varispeed) and with its frames rescaled by 1/r (duration kept);
// 5. the score counts only above the pair's unshifted fingerprint score (effective());
// 6. the likely mode from the durations (within 0.3 semitone): varispeed, keep_duration or unknown.
// Parity with Python and its stated tolerances: RESULTS.md section 4.3, tests/streams/similarity/
// test_pitch_variant.cpp.
#include "sv/contracts/PcmAccess.h"
#include "sv/core/Result.h"
#include "sv/similarity/Fingerprint.h"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace sv::similarity {

struct PitchVariantParams
{
    static constexpr const char* method = "pitch-variant/0.1-proto";
    static constexpr const char* kind = "pitch_variant";
    static constexpr double minShiftSemitones = 0.5;
    static constexpr double maxShiftSemitones = 12.5;
    static constexpr double logFmin = 40.0;
    static constexpr double logFmax = 10000.0;
    static constexpr int stepsPerOctave = 96;
    static constexpr double clampDb = 60.0;
    static constexpr int spectralCandidates = 3;
    static constexpr double rhoMin = 0.9;
    static constexpr double modeToleranceSemitones = 0.3;
    static constexpr int storeRate = 22050;
    static constexpr double maxSeconds = 11.0;            // fingerprint maxSeconds + 1, as pitch_variants.prepare
    static constexpr std::int64_t readBlockFrames = 65536;
    static constexpr std::int64_t restoreMaxDenominator = 1000;
};

/** pitch-variant/0.2-proto (E-113): the 0.1 verification unchanged; only "the shift must beat no shift" needs
    a margin, score - unshifted >= tieMargin, instead of the strict comparison that rounding decides when both
    scores are 1.0. The margin was chosen on the design seeds only (prototypes/similarity/pitch_variants.py).
    0.1 stays frozen and is the default everywhere a version is not named. */
struct PitchVariantParamsV02
{
    static constexpr const char* method = "pitch-variant/0.2-proto";
    static constexpr double tieMargin = 0.001;
};

enum class PitchVariantVersion { v01, v02 };
const char* pitchVariantMethod (PitchVariantVersion v) noexcept;

/** How b is resampled by the implied ratio. polyphase: the module's resamplePoly (the same design as
    scipy.signal.resample_poly) at limitDenominatorReal(11025 r / 22050, 1000), the Python reference's
    arithmetic, for parity. r8brain: r8brain-free-src's CDSPResampler24 at the exact ratio, the product's
    resampler (ARCHITECTURE.md section 4.7). Both are used for every fingerprint of the check, including
    the unshifted ones (r = 1). */
enum class Restorer { polyphase, r8brain };
/** The arithmetic behind Restorer::r8brain (ADR-0045): since 31 December 2026 without fused multiply-add on every system. On Apple Silicon
    earlier builds may have given scores with other last digits; none was ever stored. */
inline constexpr const char* r8brainArithmetic = "r8brain.24/7.7, unfused";

struct PitchVariantItem
{
    std::vector<float> analysis;          // mono, 22,050 Hz, float32, at most 11 s
    double durationSeconds = 0.0;         // of the whole file
    Fingerprint fingerprint;              // of `analysis` read at its own rate (r = 1)
    std::vector<double> logSpectrum;      // 765 bands
    Restorer restorer = Restorer::r8brain;
};

/** Errors: those of contracts::PcmSource::read (passed through); invalid_pcm; too_short. */
Result<PitchVariantItem> preparePitchVariantItem (const contracts::PcmSource& source, Restorer restorer = Restorer::r8brain);

struct PitchVariantCandidate
{
    double semitones = 0.0;               // b relative to a (positive: b is higher)
    std::string source;                   // "spectrum" or "duration"
    double rho = -1.0;                    // timbre-gate correlation at this shift
    bool kept = false;
    std::int64_t up = 0, down = 0;        // the polyphase fraction (0 for r8brain)
    int restoredFrames = 0;
    double varispeedScore = 0.0;          // fingerprint scores of the two hypotheses (kept candidates only)
    double keepDurationScore = 0.0;
};

struct PitchVariantMatch
{
    double score = 0.0;                   // best fingerprint score after restoration; 0 if no candidate is kept
    double semitones = 0.0;
    std::string mode = "unknown";         // from the durations: varispeed, keep_duration, unknown
    std::string matchedAs;                // the hypothesis that scored best
    std::string source;                   // spectrum or duration
    double rho = -1.0;
    int candidates = 0;
    int kept = 0;
    double unshifted = 0.0;               // the plain fingerprint score of the pair
    std::vector<PitchVariantCandidate> detail;

    /** The score as a pitch variant: 0 unless a shift of at least 0.5 semitone was verified and explains
        the pair better than no shift. */
    double effective() const;
    /** pitch-variant/0.2-proto: as effective(), with score - unshifted >= PitchVariantParamsV02::tieMargin. */
    double effectiveV02() const;
    double effective (PitchVariantVersion v) const { return v == PitchVariantVersion::v02 ? effectiveV02() : effective(); }
};

/** Both items must have been prepared with the same Restorer (throws std::invalid_argument otherwise). */
PitchVariantMatch verifyPitchVariant (const PitchVariantItem& a, const PitchVariantItem& b);

/** The two separately identified relationships a verified pitch variant is shown as (Review 02; ARCHITECTURE.md
    section 4.8). Neither is one of the four duplicate kinds, neither is ever grouped, and neither leads to any
    automatic removal, move or merge.
    - repitchedCopy ("Repitched copy"): the durations scale with the shift (mode varispeed), which is evidence
      of one recording played at another speed;
    - sameSoundOtherNote ("Same sound, other note"): the durations do not scale (mode keep_duration or
      unknown): a duration-kept pitch shift of the same recording or another note of the same instrument,
      which the audio alone cannot tell apart (limitation L6). */
enum class PitchRelation { none, repitchedCopy, sameSoundOtherNote };

/** none below the threshold (m.effective() < threshold); otherwise by the likely mode, as above. */
PitchRelation pitchRelation (const PitchVariantMatch& m, double threshold, PitchVariantVersion v = PitchVariantVersion::v01);
/** "Repitched copy", "Same sound, other note", or "" for none (proposed wording, with the owner). */
const char* pitchRelationLabel (PitchRelation r) noexcept;
/** "repitched_copy", "same_sound_other_note" or "none": the stable identifier for storage and tests. */
const char* pitchRelationId (PitchRelation r) noexcept;

/** A pair for review: kind "pitch_variant", never a group, and no automatic action of any kind. */
struct PitchVariantSuggestion
{
    static constexpr const char* kind = PitchVariantParams::kind;
    static constexpr const char* method = PitchVariantParams::method;   // the default version (0.1)
    static constexpr bool automaticAction = false;
    const char* methodVersion = PitchVariantParams::method;            // the version that made this suggestion
    PitchRelation relation = PitchRelation::none;
    double score = 0.0;
    double semitones = 0.0;
    std::string mode;
    double threshold = 0.0;
};

/** The suggestion when m.effective() >= threshold, otherwise nothing. */
std::optional<PitchVariantSuggestion> pitchVariantSuggestion (const PitchVariantMatch& m, double threshold,
                                                             PitchVariantVersion v = PitchVariantVersion::v01);

// ---- building blocks, exposed for the parity tests ---------------------------------------------------
namespace pitchvar {

std::vector<std::pair<double, std::string>> shiftCandidates (const PitchVariantItem& a, const PitchVariantItem& b);
double spectralCorrelation (const PitchVariantItem& a, const PitchVariantItem& b, double semitones);
std::string likelyMode (const PitchVariantItem& a, const PitchVariantItem& b, double semitones);
/** Fingerprint of `analysis` read at a sample rate r times lower; `up`/`down` receive the polyphase
    fraction (0 for r8brain). */
Fingerprint restoredFingerprint (const std::vector<float>& analysis, double r, Restorer restorer, std::int64_t* up = nullptr,
                                 std::int64_t* down = nullptr);
/** The fingerprint with its time axis shrunk by `factor` (nearest frame, ties to even). */
Fingerprint warpFrames (const Fingerprint& fp, double factor);

} // namespace pitchvar
} // namespace sv::similarity
