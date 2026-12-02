#pragma once
// Deterministic offline renderer (doc 11 §2, contract render/1.0). The core is a pure function of
// (source PCM, recipe, settings): no globals, clock, randomness or thread-order dependence, float64
// throughout, deterministic arithmetic (sv::dsp::det) and -ffp-contract=off. It reads PCM (contract
// C1), never the waveform overview cache. No GUI, database or ML code.
//
// Renderer 0.3.0 implements stages 1, 2, 4, 5a repitch (r8brain), 7 (loop points and the baked
// crossfade), 8 (fades), 9 and 10 (peak and true peak); export conversion adds TPDF dither. A recipe that asks for
// any other stage is refused with "unsupported_stage", never rendered approximately: DC removal,
// channel modes other than preserve, polarity, pitch shift keeping the length, time stretching,
// active effects, amplitude envelope, loudness normalisation. 0.3.0 renders every recipe 0.1.0 and
// 0.2.0 rendered to the same bytes.
#include "sv/recipe/Recipe.h"
#include <atomic>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace sv::render {

/** Renderer version: part of every render key. A change to any output byte changes it. */
inline constexpr std::string_view rendererVersion = "0.3.0";
/** Versions whose recipes this renderer reproduces exactly (render_version pinned in recipes). */
inline constexpr std::string_view compatibleRenderVersions[] = { "0.1.0", "0.2.0", "0.3.0" };
/** Resampler ids this renderer reproduces (engine.algorithms.resampler, used by repitch). */
inline constexpr std::string_view repitchResampler = "r8brain.24/7.7";

struct Error
{
    std::string code;      // stable: invalid_recipe, source_mismatch, source_changed, unsupported_stage, ...
    std::string message;   // precise and human-readable
};

template <typename T>
class Result
{
public:
    Result (T v) : v_ (std::move (v)) {}
    Result (Error e) : v_ (std::move (e)) {}
    bool ok() const { return v_.index() == 0; }
    explicit operator bool() const { return ok(); }
    const T& value() const { return std::get<0> (v_); }
    T& value() { return std::get<0> (v_); }
    const Error& error() const { return std::get<1> (v_); }
private:
    std::variant<T, Error> v_;
};

/** Cooperative cancellation: checked between stages and every 64k frames. */
class CancelToken
{
public:
    void cancel() noexcept { flag.store (true, std::memory_order_relaxed); }
    bool cancelled() const noexcept { return flag.load (std::memory_order_relaxed); }
private:
    std::atomic<bool> flag { false };
};

/** A whole source as decoded: planar float32, exactly the decoder's output (contract C1). */
struct SourcePcm
{
    int sampleRate = 0;
    std::vector<std::vector<float>> channels;
    std::int64_t frames() const { return channels.empty() ? 0 : (std::int64_t) channels[0].size(); }
};

/** The canonical PCM identity the scanner stores in sample_files.audio_hash and recipes carry in
    source.audio_hash: xxh3-128 of "sv-pcm-f32le/1:<rate>:<channels>" followed by the interleaved
    float32 samples (little-endian), as "xxh3-128:<32 hex>". */
std::string pcmAudioHash (const SourcePcm& pcm);

/** Rendered audio before export conversion: float64, planar. */
struct RenderedAudio
{
    int sampleRate = 0;
    std::vector<std::vector<double>> channels;
    std::int64_t frames() const { return channels.empty() ? 0 : (std::int64_t) channels[0].size(); }
    /** Loop points mapped to output frames [start, end), when the recipe's loop is enabled. */
    std::optional<std::pair<std::int64_t, std::int64_t>> loop;
    /** Peak |sample| before normalisation (after gain) and the normalisation gain applied (1 = none). */
    double peakBeforeNormalise = 0, normaliseGain = 1;
    /** True peak of the result (tg.truepeak/1, linear): reported before word-length conversion. */
    double truePeak = 0;
    /** Methods used, e.g. "tg.fade/1" (method-version register). */
    std::vector<std::string> methods;
};

struct RenderOptions
{
    /** Render a recipe whose engine.render_version is not one this renderer reproduces exactly. The
        caller must have warned the user first (doc 09 §1.4). */
    bool acceptVersionMismatch = false;
    /** Render the stages defined in docs/research/editor/DSP-SPECIFICATIONS.md but not yet reviewed:
        DC removal (tg.dc-remove/1, §1) and channel modes and polarity (tg.channels/1, §2). Off by
        default: such recipes are refused until ChatGPT has reviewed the definitions. */
    bool enableProposedMethods = false;
};

/** Checks the recipe, verifies the source (rate, channels, frames, audio hash) and renders it. */
Result<RenderedAudio> renderAudio (const SourcePcm& source, const recipe::Recipe& recipe, const RenderOptions& = {},
                                   const CancelToken* cancel = nullptr);

/** Problems that stop this renderer from rendering the recipe (empty = renderable), without audio. */
std::vector<Error> checkRenderable (const recipe::Recipe& recipe, const RenderOptions& = {});

// ---- frame mapping (doc 09 §1.5; marker remapping, generalised from Paula's Revenge pitchBy) ------
/** Output channel count after stage 3b. */
std::int64_t channelsOut (const recipe::Recipe& r);
/** Repitch ratio 2^((transpose + cents / 100) / 12) (deterministic arithmetic); 1 when unchanged. */
double pitchRatio (const recipe::Recipe& r);
/** Output frame length: round-half-even(region length / pitch ratio) (doc 09 §3; no time stage yet). */
std::int64_t outputFrames (const recipe::Recipe& r);
/** Maps a boundary between source frames (start <= p <= end of the region) to the boundary between
    output frames: offset into the region (from its end when reversed) / pitch ratio, rounded half to
    even. nullopt outside the region. */
std::optional<std::int64_t> sourceToOutputBoundary (const recipe::Recipe& r, std::int64_t sourceBoundary);
/** The inverse (exact without repitch; with repitch, rounded the same way). */
std::optional<std::int64_t> outputToSourceBoundary (const recipe::Recipe& r, std::int64_t outputBoundary);

} // namespace sv::render
