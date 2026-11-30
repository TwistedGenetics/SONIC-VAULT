#pragma once
// Phase 1 signal measurements (R-5, R-24): levels, loudness, duration, silence, DC, clipping and a
// basic pitch estimate with confidence and stability. Streaming: add() blocks as they are decoded.
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace sv::analysis {

inline constexpr const char* featuresAlgoVersion = "features/1.1.0";

struct Features
{
    std::string algoVersion = featuresAlgoVersion;
    double durationMs = 0;
    std::optional<double> peakDbfs, truePeakDbtp, rmsDbfs, crestFactorDb;
    std::optional<double> loudnessLufs;            // integrated, gated (BS.1770-4 / EBU R 128); null when too short or silent
    std::optional<double> loudnessMaxMomentary;    // max 400 ms loudness
    std::optional<double> loudnessRangeLu;         // EBU Tech 3342; null under 3 s
    double dcOffset = 0;                           // largest |mean| over channels, linear
    // Clipping (SV-R16; thresholds documented in docs/registers/engineering-issues.md):
    std::int64_t clippedSamples = 0;               // samples inside suspected hard-clip runs
    std::int64_t fullScaleSamples = 0;             // samples within 1.5 LSB of full scale
    std::int64_t maxFullScaleRun = 0;              // longest run of consecutive full-scale samples
    std::int64_t hardClipEvents = 0;               // flat tops: >= 3 full-scale samples entered or left abruptly
    std::string clipStatus = "none";               // none, full_scale_peak, true_peak_over, suspected_hard_clipping,
                                                   // over_full_scale_float, inconclusive
    double leadSilenceMs = 0, tailSilenceMs = 0;   // below -60 dBFS on every channel
    std::optional<double> f0Hz, f0Confidence, pitchStabilityCents, detectedMidi;
    std::string pitchGate;                         // 'ok', 'too_short', 'atonal', 'unstable', 'silent'
};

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
    static constexpr int suspectedEvents = 3;           // flat tops needed to report suspected hard clipping
    static constexpr double pitchSeconds = 20.0;        // pitch looks at the first 20 s

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace sv::analysis
