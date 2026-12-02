#pragma once
// Adapter interface for pitch shifting and time stretching (recipe stages 5a "shift"/"shift_formant"
// and 5b), ADR-0004 and D-11. Interface only: no library is chosen or linked. The choice is made by
// the S-5 evaluation (docs/research/editor/S5-EVALUATION-PLAN.md) under the licence register: no GPL,
// AGPL or non-commercial code; Rubber Band only under a commercial licence the owner approves.
//
// Contract for implementations:
// - Offline, whole buffer, one instance per render; never on the audio thread.
// - Output length is decided by the caller: outFrames = round-half-even(inFrames * timeRatio), and
//   the implementation fills exactly that many frames (padding or trimming its own latency).
// - Deterministic: the same input and request give the same output bits on the same build and
//   platform (doc 11 §2.1). An implementation that cannot promise this says so in info().
// - Positions (markers, loop points, slices) are mapped by mapPosition(), monotonic non-decreasing.
#include <atomic>
#include <cstdint>
#include <string>

namespace sv::dsp {

struct StretchRequest
{
    double sampleRate = 0;
    int channels = 0;
    double timeRatio = 1;            // output length / input length
    double pitchRatio = 1;           // frequency ratio, independent of time
    bool preserveFormants = false;   // pitch.mode = shift_formant
    bool preserveTransients = true;  // time.transient_preserve
};

struct StretchInfo
{
    std::string algorithmId;         // as pinned in recipes, e.g. "signalsmith.stretch/1.1", "tg.akai.classic/1"
    std::string licence;             // SPDX identifier or "commercial: <terms>"
    bool deterministic = false;      // bit-identical repeated runs on one build and platform
    bool character = false;          // a character mode (Akai, ...), judged by its own criteria
};

class OfflineStretcher
{
public:
    virtual ~OfflineStretcher() = default;
    virtual StretchInfo info() const = 0;
    /** in: planar, inFrames per channel; out: planar, outFrames per channel. False if cancelled or
        the request is outside what the algorithm supports (the renderer then refuses the recipe). */
    virtual bool process (const StretchRequest& request, const double* const* in, std::int64_t inFrames,
                          double* const* out, std::int64_t outFrames, const std::atomic<bool>* cancel) = 0;
    /** Output position of an input position for the last processed request. */
    virtual double mapPosition (double inputFrame) const = 0;
};

} // namespace sv::dsp
