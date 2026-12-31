#pragma once
// Deterministic offline renderer (doc 11 §2, contract render/1.2). The core is a pure function of
// (source PCM, recipe, settings): no globals, clock, randomness or thread-order dependence, float64
// throughout, deterministic arithmetic (sv::dsp::det) and -ffp-contract=off. It reads PCM (contract
// C1), never the waveform overview cache. No GUI, database or ML code.
//
// Renderer 0.3.0 implements stages 1, 2, 4, 5a repitch (r8brain), 5b with the Classic Akai style stretch
// (tg.akai.classic/1, revised/1, hard/1, since 29 December; TimeStage.cpp), 6 (eq tg.eq.biquad/1, stereo width
// tg.width/1, and since 15 December the vintage sampler's SP-1200, MPC60 and S1000 styles, tg.vintage/1, and since 30 December
// the filter, tg.svf/1, and the transient shaper, tg.transient/1: FilterStage.cpp, TransientStage.cpp), 7 (loop points and the baked crossfade), 8 (fades), 9 and 10 (peak and true peak);
// export conversion adds TPDF dither and, in
// convert() only, sample-rate and channel conversion (DSP-SPECIFICATIONS §9). DC removal, channel modes
// and polarity (tg.channels/1, unless channelsByDefault), and loudness normalisation are proposed: rendered
// only with enableProposedMethods. A
// recipe that asks for any other stage is refused with "unsupported_stage", never rendered
// approximately: pitch shift keeping the length, the other time stretches, other effects, amplitude envelope.
// 0.3.0 renders every recipe 0.1.0 and 0.2.0 rendered to the same bytes. 0.3.1 (ADR-0045) is the same definition: the key of what
// r8brain has touched, compiled without fused arithmetic everywhere.
//
// This is the pure core: it includes no file-system header (SHARED-ARCHITECTURE §3 rule 1). Results are
// sv::Result / sv::Error (sv_core); sources are C1 PcmSources (sv/contracts/PcmAccess.h, which has no
// file-system header either). The file-output adapter is Renderer.h.
#include "sv/contracts/PcmAccess.h"
#include "sv/contracts/SampleMetadata.h"
#include "sv/core/Result.h"
#include "sv/recipe/Recipe.h"
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace sv::render {

/** The renderer's definition: what recipes are written for (render_version) and what refusals name. */
inline constexpr std::string_view rendererVersion = "0.3.0";
/** ADR-0045 (SV-ENG-053): the identity of every render r8brain has touched, since r8brain is compiled without fused arithmetic in the whole
    app. On Apple Silicon 0.3.0 may have given other last bits there (and Classic Akai behind it other joins). Never seen by the user. */
inline constexpr std::string_view resamplingRendererVersion = "0.3.1";
/** The version that goes into a render key: the oldest renderer that gives these bytes. A change to any output byte changes it, and only
    for the renders whose bytes change, so that every other stored render stays valid. */
std::string_view keyVersion (const recipe::Recipe& r);                          // render(): with a repitch, resamplingRendererVersion
std::string_view conversionKeyVersion (int sourceRate, int targetRate);         // convert(): with a change of rate, the same
/** Versions whose recipes this renderer renders by the same definition (render_version pinned in recipes). To the same bytes too, but for
    a repitch rendered on Apple Silicon before ADR-0045. */
inline constexpr std::string_view compatibleRenderVersions[] = { "0.1.0", "0.2.0", "0.3.0" };
/** Resampler ids this renderer reproduces (engine.algorithms.resampler, used by repitch). */
inline constexpr std::string_view repitchResampler = "r8brain.24/7.7";

/** How the core polls for cancellation (between stages, and per channel in the longer stages). The
    file-output adapter passes its C4 CancelToken through `context`; an empty check never cancels.
    No allocation and no file-system header. */
struct CancelCheck
{
    const void* context = nullptr;
    bool (*poll) (const void* context) = nullptr;
    bool operator()() const { return poll != nullptr && poll (context); }
};

/** A whole source as decoded: planar float32, exactly the decoder's output (contract C1). */
struct SourcePcm
{
    int sampleRate = 0;
    std::vector<std::vector<float>> channels;
    std::int64_t frames() const { return channels.empty() ? 0 : (std::int64_t) channels[0].size(); }
};

/** The canonical PCM hash (C1 pcmHash, method sv-pcm-f32le/1) of PCM held in memory: the scanner's
    sample_files.audio_hash and the recipe's source.audio_hash, as "xxh3-128:<32 hex>". */
std::string pcmHash (const SourcePcm& pcm);

/** Every frame of a C1 source, in memory (the editor's buffer; whole-source tools such as slicing).
    Errors: the source's own (read_error, source_changed), source_unreadable, source_too_long. */
Result<SourcePcm> readAll (const contracts::PcmSource& source, std::int64_t maxFrames = 48000LL * 60 * 30);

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
    /** Loudness normalisation (tg.loudness/1, proposed): integrated loudness before the gain (nullopt when
        no block passes the -70 LKFS gate: then nothing is changed), and whether the true-peak ceiling
        lowered the gain (the result is then quieter than the target). */
    std::optional<double> loudnessBeforeLufs;
    bool loudnessCeilingApplied = false;
    /** Methods used, e.g. "tg.fade/1" (method-version register). */
    std::vector<std::string> methods;
};

struct RenderOptions
{
    /** Render a recipe whose engine.render_version is not one this renderer reproduces exactly. The
        caller must have warned the user first (doc 09 §1.4). */
    bool acceptVersionMismatch = false;
    /** Render the stages defined in docs/research/editor/DSP-SPECIFICATIONS.md but not yet reviewed:
        DC removal (tg.dc-remove/1, §1), channel modes and polarity (tg.channels/1, §2; not needed when
        channelsByDefault is true) and loudness normalisation (tg.loudness/1, §4). Off by default: such
        recipes are refused until the definitions are reviewed. */
    bool enableProposedMethods = false;
    /** Render break to tempo by slices (stage 5b, SliceStage.h, recipe 1.1, ADR-0041). Hidden: false everywhere in the app, and a source check keeps it so (Review 11, section 4). For validation. */
    bool enableSlices = false;
};

/** Whether tg.channels/1 (stage 3b channel modes and polarity; convert()'s C -> 1 and 1 -> 2) renders
    without enableProposedMethods. Measured for enabling on 15 December (DSP-SPECIFICATIONS §2.1). Held
    false: target (Ca) was not met as written (19 of 8,820 frames of the float32 sines do not reconstruct
    exactly, where L + R or L - R is not exact in double; every mode equals its formula bit for bit).
    Turning it on waits for the lead's decision on the disclosed amendment (§2.1); the tests follow it. */
inline constexpr bool channelsByDefault = false;

/** Checks the recipe, verifies the source held in memory (rate, channels, frames, and its PCM hash,
    computed here) and renders it. */
Result<RenderedAudio> renderAudio (const SourcePcm& source, const recipe::Recipe& recipe, const RenderOptions& = {},
                                   CancelCheck cancelled = {});

/** The same render from a C1 source: verified by its info() (rate, channels, frames, pcmHash, which C1
    guarantees describes exactly what read() returns), then only the region is read (random access).
    Gives the same bytes as renderAudio on the same frames. */
Result<RenderedAudio> renderSource (const contracts::PcmSource& source, const recipe::Recipe& recipe, const RenderOptions& = {},
                                    CancelCheck cancelled = {});

/** Problems that stop this renderer from rendering the recipe (empty = renderable), without audio. */
std::vector<Error> checkRenderable (const recipe::Recipe& recipe, const RenderOptions& = {});
/** One of those problems as a person reads it (D-59): "The fade out (5.65 s) is longer than the sound (2.83 s)." The
    error's own message stays the technical text, for logs and files; it is returned where there is no plainer one yet. */
std::string inPlainWords (const Error& problem, const recipe::Recipe& recipe);

/** Everything renderSource() checks before it reads a frame: checkRenderable (its errors combined into
    one, as the render returns them), then stage 1 by the source's info (source_mismatch for rate,
    channels or frames, source_changed for the PCM hash). renderSource() and FileRenderer::keyFor() both
    use it, so a key computed before rendering raises exactly the render's errors. Reads no audio. */
Result<void> checkSource (const contracts::PcmInfo& source, const recipe::Recipe& recipe, const RenderOptions& = {});

// ---- export conversion (DSP-SPECIFICATIONS §9): used by convert() only --------------------------------
/** The export rates: convert() changes the sample rate only to these (§9). */
inline constexpr int exportRates[] = { 44100, 48000, 96000 };
/** The source rates convert() takes to an export rate (whole Hz, inclusive; §9.1): 8 kHz to 192 kHz. */
inline constexpr int minConvertSourceRate = 8000, maxConvertSourceRate = 192000;
/** Whether convert() turns sourceRate x sourceChannels into targetRate x targetChannels (resolved, so
    never 0): unsupported_settings with the reason when not. No change at all always passes. A rate change
    needs a whole-Hz export rate as the target and a source rate from minConvertSourceRate to
    maxConvertSourceRate. Checks the rate first, then the channels: C -> 1 (mono_sum) and 1 -> 2 (mono_to_stereo) only, and only with
    proposed methods enabled unless channelsByDefault (tg.channels/1, §2.1). */
Result<void> checkConversion (int sourceRate, int sourceChannels, double targetRate, int targetChannels, const RenderOptions& = {});
/** round-half-even(frames * targetRate / sourceRate), computed exactly in integers. */
std::int64_t convertedFrames (std::int64_t frames, int sourceRate, int targetRate);
/** Channel conversion, then sample-rate conversion (r8brain, the repitch filter settings), of audio that
    passed checkConversion. Appends the methods used ("tg.channels/1", "r8brain.24/7.7"). */
Result<RenderedAudio> convertAudio (RenderedAudio audio, int targetRate, int targetChannels, CancelCheck cancelled = {});

// ---- frame mapping (doc 09 §1.5; marker remapping, generalised from Paula's Revenge pitchBy) ------
/** Output channel count after stage 3b. */
std::int64_t channelsOut (const recipe::Recipe& r);
/** Repitch ratio 2^((transpose + cents / 100) / 12) (deterministic arithmetic); 1 when unchanged. */
double pitchRatio (const recipe::Recipe& r);
/** Stage 5b's ratio, its output length over its input length (after any repitch); 1 when time.mode is none. */
double timeRatio (const recipe::Recipe& r);
/** Source frames that pass in one output frame: pitch ratio / time ratio. */
double timelineRatio (const recipe::Recipe& r);
/** Output frame length: round-half-even(region length / pitch ratio x time ratio) (doc 09 §3), rounded once;
    exactly target_frames for fit_frames. */
std::int64_t outputFrames (const recipe::Recipe& r);
/** Maps a boundary between source frames (start <= p <= end of the region) to the boundary between
    output frames: offset into the region (from its end when reversed) / pitch ratio x time ratio, rounded
    half to even. nullopt outside the region. */
/** What the recipe asks to be written into its render (metadata_out, SV-ENG-001): the loop in output frames of
    the render when write_loop_points and an enabled loop; the root when write_root_note and a root note, as
    the note the output sounds (root + transpose, as virtual_samples.out_root_midi; fine cents are not a
    note), absent outside 0..127. Never invented. A write_ field the recipe lacks
    counts as true (the schema's default). The recipe is one checkRenderable() accepts.
    sourceRoot (D-59): the source's established root; it stands in for the recipe's when that holds none, moved the same way. */
contracts::SampleMetadata recipeMetadata (const recipe::Recipe& r, std::optional<int> sourceRoot = std::nullopt);
std::optional<std::int64_t> sourceToOutputBoundary (const recipe::Recipe& r, std::int64_t sourceBoundary);
/** The inverse (exact without repitch and stretch; otherwise rounded the same way). */
std::optional<std::int64_t> outputToSourceBoundary (const recipe::Recipe& r, std::int64_t outputBoundary);

} // namespace sv::render
