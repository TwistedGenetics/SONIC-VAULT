#pragma once
// Phase 1 signal measurements (R-5, R-24): levels, loudness, duration, silence, DC, clipping and a
// basic pitch estimate with confidence and stability. Streaming: add() blocks as they are decoded.
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace sv::analysis {

inline constexpr const char* featuresAlgoVersion = "features/1.2.0";
// Per-stage versions of the measurements made in one decode pass (SV-R22). A change to any of them
// re-runs the pass for that file; the stage table records each one so the interface can say which
// measurement is current, outdated, queued or unavailable.
inline constexpr const char* clippingVersion = "clipping/2.0";   // same-polarity flat plateaus (round 4, Q1)
inline constexpr const char* dcVersion = "dc/2.0";               // per channel, quiet passages or bounded whole-file mean (Q2)
inline constexpr const char* loudnessVersion = "loudness/1.0";   // BS.1770-4 via libebur128, dual mono
inline constexpr const char* pitchVersion = "pitch/1.0";         // YIN with confidence and stability gates

struct Features
{
    std::string algoVersion = featuresAlgoVersion;
    double durationMs = 0;
    std::optional<double> peakDbfs, truePeakDbtp, rmsDbfs, crestFactorDb;
    std::optional<double> loudnessLufs;            // integrated, gated (BS.1770-4 / EBU R 128); null when too short or silent
    std::optional<double> loudnessMaxMomentary;    // max 400 ms loudness
    std::optional<double> loudnessRangeLu;         // EBU Tech 3342; null under 3 s
    // DC offset (round 4, Q2): estimated per channel. Where the file has near-silent passages, the
    // offset is their mean (an offset persists in silence; a low note's asymmetry does not).
    // Otherwise it is the whole-file mean, with an uncertainty of peak / (pi * cycles) for the
    // incomplete or decaying cycles a short low sound contains. Thresholds are applied when shown.
    double dcOffset = 0;                           // signed estimate of the channel with the largest lower bound
    double dcUncertainty = 0;                      // estimated uncertainty for that channel (exact bound only for pure tones)
    std::string dcMethod;                          // "quiet_passages" or "whole_file"
    // Clipping (SV-R16, round 4 Q1). A plateau is a run of consecutive samples on one channel, of the
    // same polarity and the same value (within 1.5 LSB for integer PCM), at full scale. A plateau of
    // at least 3 samples entered or left abruptly is a flat top (a clipping event); values that merely
    // cross the full-scale threshold on a smooth crest are not.
    std::int64_t clippedSamples = 0;               // samples inside flat tops, all channels
    std::int64_t fullScaleSamples = 0;             // samples within 1.5 LSB of full scale
    std::int64_t maxFullScaleRun = 0;              // longest same-polarity plateau, samples
    std::int64_t hardClipEvents = 0;               // flat tops, all channels
    double clipEventDensity = 0;                   // flat tops per second
    double clipAffectedPercent = 0;                // samples inside flat tops / all samples, %
    double clipLongestMs = 0;                      // longest same-polarity plateau, ms
    std::string clipStatus = "none";               // none, full_scale_peak, true_peak_over, suspected_hard_clipping,
                                                   // over_full_scale_float, inconclusive. "Suspected" is a heuristic
                                                   // (>= 3 flat tops), never a definitive finding.
    struct Channel
    {
        double peak = 0;                           // linear sample peak
        std::optional<double> truePeakDbtp;
        double dc = 0, dcUncertainty = 0;
        std::string dcMethod;
        std::int64_t clipEvents = 0, clipSamples = 0, longestPlateau = 0, fullScaleSamples = 0;
    };
    std::vector<Channel> channels;
    double leadSilenceMs = 0, tailSilenceMs = 0;   // below -60 dBFS on every channel
    std::optional<double> f0Hz, f0Confidence, pitchStabilityCents, detectedMidi;
    std::string pitchGate;                         // 'ok', 'too_short', 'atonal', 'unstable', 'silent'
};

/** DC offset levels (round 4, Q2). Provisional thresholds, configurable, to be validated before
    they are treated as engineering criteria. The level uses the lower bound |dc| - uncertainty, so
    a short low sound's partial-cycle bias is not reported as an offset. */
struct DcThresholds { double info = 0.001, potential = 0.005, warning = 0.010, significant = 0.020; };
enum class DcLevel { none, info, potential, warning, significant };
DcLevel dcLevel (double dc, double uncertainty, const DcThresholds& t = {});
const char* dcLevelName (DcLevel level);

struct PitchEstimate { double hz = 0; double confidence = 0; };

/** YIN on a mono buffer, searching 30 Hz – 2 kHz in the loudest window of [begin, end). */
PitchEstimate detectPitch (const float* mono, std::int64_t begin, std::int64_t end, double sampleRate);

/** What the analyser needs to know about the source format to judge clipping. */
struct SourceFormat
{
    int bitDepth = 0;          // integer PCM bit depth; 0 = unknown or lossy
    bool isFloat = false;
    bool lossy = false;        // MP3, AAC, Vorbis: decoded peaks cannot establish clipping
};

class Analyser
{
public:
    Analyser (int sampleRate, int channels, SourceFormat format = {});
    ~Analyser();
    void add (const float* interleaved, std::int64_t frames);
    Features finish();

    static constexpr double silenceThreshold = 0.001;   // -60 dBFS
    static constexpr double clipThreshold = 0.9999;      // full scale when the bit depth is unknown
    static constexpr int hardClipMinRun = 3;            // a flat top: at least 3 consecutive full-scale samples
    static constexpr double abruptMargin = 0.002;       // entered or left from at least this far below full scale
    static constexpr int suspectedEvents = 3;           // flat tops needed to report suspected hard clipping (provisional)
    static constexpr double floatPlateauTolerance = 1e-6; // float sources: a plateau holds one value
    static constexpr double dcBlockSeconds = 0.010;     // DC: 10 ms blocks
    static constexpr double dcQuietStd = 0.001;         // a block is near-silent when its AC part is below -60 dBFS
    static constexpr int dcMinQuietBlocks = 10;         // at least 100 ms of near-silence to use the quiet-passage estimate
    static constexpr double pitchSeconds = 20.0;        // pitch looks at the first 20 s

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace sv::analysis
