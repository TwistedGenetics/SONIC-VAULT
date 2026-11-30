#pragma once
// Phase 1 signal measurements (R-5, R-24): levels, loudness, duration, silence, DC, clipping and a
// basic pitch estimate with confidence and stability. Streaming: add() blocks as they are decoded.
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace sv::analysis {

inline constexpr const char* featuresAlgoVersion = "features/1.0.0";

struct Features
{
    std::string algoVersion = featuresAlgoVersion;
    double durationMs = 0;
    std::optional<double> peakDbfs, truePeakDbtp, rmsDbfs, crestFactorDb;
    std::optional<double> loudnessLufs;            // integrated, gated (BS.1770-4 / EBU R 128); null when too short or silent
    std::optional<double> loudnessMaxMomentary;    // max 400 ms loudness
    std::optional<double> loudnessRangeLu;         // EBU Tech 3342; null under 3 s
    double dcOffset = 0;                           // largest |mean| over channels, linear
    std::int64_t clippedSamples = 0;               // samples in runs (>= 2) at or above 0.9999 full scale
    double leadSilenceMs = 0, tailSilenceMs = 0;   // below -60 dBFS on every channel
    std::optional<double> f0Hz, f0Confidence, pitchStabilityCents, detectedMidi;
    std::string pitchGate;                         // 'ok', 'too_short', 'atonal', 'unstable', 'silent'
};

struct PitchEstimate { double hz = 0; double confidence = 0; };

/** YIN on a mono buffer, searching 30 Hz – 2 kHz in the loudest window of [begin, end). */
PitchEstimate detectPitch (const float* mono, std::int64_t begin, std::int64_t end, double sampleRate);

class Analyser
{
public:
    Analyser (int sampleRate, int channels);
    ~Analyser();
    void add (const float* interleaved, std::int64_t frames);
    Features finish();

    static constexpr double silenceThreshold = 0.001;   // -60 dBFS
    static constexpr double clipThreshold = 0.9999;
    static constexpr double pitchSeconds = 20.0;        // pitch looks at the first 20 s

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace sv::analysis
