#pragma once
// Contract C4, render/1.4: deterministic offline rendering of a recipe (or a conversion-only render of
// an original) to a file. Provider: Stream C (sv_render's file-output adapter, FileRenderer).
// Consumers: Stream F (export, packs, through the C6 cache), audition of processed samples.
// Shape adopted from Stream C's header (a C1 PcmSource instead of PcmInfo), plus the conversion-only
// entry point Stream F asked for; see INTEGRATION-CONTRACTS.md (C4) for what changed from 1.0.
//
// Guarantees:
// - Determinism. A render is a pure function of its RenderKey: the same key gives a byte-identical file
//   on the same build and platform (SHARED-ARCHITECTURE §3 rule 4). Differences between platforms are
//   measured, not assumed away.
// - Source verification. render() refuses a source whose rate, channels, frames or PCM hash differ from
//   the recipe's source (source_mismatch, source_changed). The key's sourcePcmHash is that verified
//   hash, so a metadata-only change to the source file keeps its renders.
// - Writes. Only `outputDirectory` is written: it must exist, must not lie inside a protected root (a
//   registered library) and must not be the source's own folder. The file is written under a temporary
//   name in that directory and renamed into place, so a cancelled or failed render leaves nothing
//   behind. Sources are read through C1 and never written. In the application the directory is the
//   render store's staging area (C6); the renderer never chooses a location itself.
// - Output file name: renderKeyDigest(key) + "." + settings.format (lower case).
// - Nothing is rendered approximately: a stage or setting the renderer cannot do exactly is refused
//   (unsupported_stage, unsupported_settings).
// - Cancellation is cooperative (checked between stages and at least every 64k frames); a cancelled
//   render returns `cancelled` and leaves no file.
// - Runs on a worker thread; never on the audio thread or the message thread.
// - 1.2 (Stream F's request, 2 December 2026): keyFor() and conversionKeyFor() give the key render() and
//   convert() would give, before rendering, so the render store (C6) can look a render up first. They
//   read no audio and write nothing. They check the recipe and settings exactly as render() does (same
//   errors), and the source only by its PcmInfo. When keyFor() succeeds and render() then succeeds on a
//   source with that PcmInfo, the two keys are equal. Defaults return unsupported_operation, so a 1.1
//   provider still compiles; the application's provider must implement both.
// - Errors (sv::Error::code) include: invalid_recipe, source_mismatch, source_changed, source_unreadable,
//   unsupported_stage, unsupported_settings, output_directory_missing, output_in_library,
//   output_next_to_source, too_large_for_wav, write_failed, cancelled.
//
// The file-system types appear here because this is the file-output adapter's interface. The pure
// render core (renderAudio, encodeWav) has no file-system header; see SHARED-ARCHITECTURE §3 rule 1.
//
// - 1.3 (SV-ENG-001, 22 December 2026, accepted by the lead): RenderSettings.writeRecipeMetadata and .metadata,
//   RenderResult.metadataNotWritten, recipeMetadata(). Additive; with nothing to write, bytes and keys are as in 1.2.
// - 1.4 (D-59, 23 December 2026, accepted by the lead; ADR-0037): RenderSettings.sourceRoot and the same argument of
//   recipeMetadata(). Additive; without it, bytes and keys are as in 1.3.
//
// Header-only; depends on C1 and sv_core (Result, sha256Hex).
#include "sv/contracts/PcmAccess.h"
#include "sv/contracts/SampleMetadata.h"
#include "sv/core/Hash.h"
#include "sv/core/Result.h"
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>

namespace sv::recipe { struct Recipe; }   // Stream C, sv_recipe (recipe/1.0.0, doc 09)

namespace sv::contracts {

inline constexpr const char* renderContractVersion = "render/1.4";

/** Target format of a render. 0 in sampleRate or channels means "as rendered" (no conversion). The
    provider resolves every value before hashing (method sv-render-settings/1, Stream C), so "as
    rendered" and the explicit equal value give the same settingsHash. */
struct RenderSettings
{
    double sampleRate = 0;
    int bitDepth = 24;                 // 16 or 24 (integer), 32 (integer, or float with floatOutput)
    bool floatOutput = false;
    int channels = 0;
    std::string ditherMode = "none";
    std::string format = "wav";        // container written; part of settingsHash
    // SV-ENG-001. Both leave the bytes, the settingsHash and so the key as they were when there is nothing to
    // write; when there is, it is part of the settingsHash, so a render without it is never served for it.
    bool writeRecipeMetadata = false;  // render(): write the loop and root the recipe holds and its metadata_out asks for
    SampleMetadata metadata;           // convert(): written into the file; loop in the source's frames
    /** 1.4 (D-59, ADR-0037). render(), with writeRecipeMetadata: the source's established root note, before the recipe's repitch.
        Used only when the recipe holds none; its metadata_out can forbid it as it can its own. The recipe, its hash and the audio do
        not change; only what the file states, and with it the settingsHash. */
    std::optional<int> sourceRoot;
};

/** Method of the key digest (method-version register). */
inline constexpr const char* renderKeyMethod = "sv-render-key/1";
/** recipeHash of a conversion-only render (convert()): no recipe, the whole source as decoded. Not a
    SHA-256, so it can never equal a recipe's hash. */
inline constexpr const char* conversionOnlyRecipeHash = "sv-conversion-only/1";

/** The determinism key. */
struct RenderKey
{
    std::string sourcePcmHash;     // C1 hash text of the verified source PCM ("xxh3-128:<32 hex>")
    std::string recipeHash;        // SHA-256 hex of the canonical recipe, or conversionOnlyRecipeHash
    std::string settingsHash;      // SHA-256 hex of the resolved settings (sv-render-settings/1)
    std::string rendererVersion;   // the oldest renderer version that gives these bytes (semver; ADR-0045)
    bool operator== (const RenderKey&) const = default;
};

/** The exact text the key digest is taken over: "sv-render-key/1\n" followed by the four fields in the
    order above, each followed by "\n". */
inline std::string renderKeyText (const RenderKey& k)
{
    return std::string (renderKeyMethod) + "\n" + k.sourcePcmHash + "\n" + k.recipeHash + "\n" + k.settingsHash + "\n"
         + k.rendererVersion + "\n";
}

/** SHA-256 (64 lower-case hex digits) of renderKeyText(): the render's file name stem and its id in the
    render store (C6). */
inline std::string renderKeyDigest (const RenderKey& k) { return sha256Hex (renderKeyText (k)); }

/** Cooperative cancellation, shared between the caller and a render on another thread. */
class CancelToken
{
public:
    void cancel() noexcept { flag.store (true, std::memory_order_relaxed); }
    bool cancelled() const noexcept { return flag.load (std::memory_order_relaxed); }
private:
    std::atomic<bool> flag { false };
};

struct RenderResult
{
    RenderKey key;
    std::filesystem::path file;                                  // inside outputDirectory
    std::string outputSha256;                                    // of the file's bytes
    std::int64_t frames = 0;                                     // output frames
    std::optional<std::pair<std::int64_t, std::int64_t>> loop;   // output frames [start, end), when the recipe loops
    std::int64_t clippedSamples = 0;                             // integer output: clipped and counted, never hidden
    std::int64_t overSamples = 0;                                // float output: |x| > 1, kept and counted
    /** render(): the recipe asks for its loop or root in the file, but the caller did not set writeRecipeMetadata,
        so `file` states neither (SV-ENG-001). Right for an intermediate file; anywhere else a mistake. */
    bool metadataNotWritten = false;
};

class Renderer
{
public:
    virtual ~Renderer() = default;
    /** Renders `recipe` applied to `source` (whose PcmInfo must match the recipe's source). */
    virtual Result<RenderResult> render (const PcmSource& source, const recipe::Recipe& recipe, const RenderSettings& settings,
                                         const std::filesystem::path& outputDirectory, const CancelToken& cancel) = 0;
    /** Conversion-only render (export of an original the target cannot take as it is): the whole source
        as decoded, converted to `settings`, with no recipe. Key: { source.info().pcmHash,
        conversionOnlyRecipeHash, settingsHash, rendererVersion }. Same guarantees as render(). */
    virtual Result<RenderResult> convert (const PcmSource& source, const RenderSettings& settings,
                                          const std::filesystem::path& outputDirectory, const CancelToken& cancel) = 0;

    // ---- 1.2 -----------------------------------------------------------------------------------------
    /** The key render() would give for this source, recipe and settings, computed without reading audio
        or writing anything. Same recipe and settings errors as render(). */
    virtual Result<RenderKey> keyFor (const PcmInfo& source, const recipe::Recipe& recipe, const RenderSettings& settings) const
    {
        (void) source; (void) recipe; (void) settings;
        return Error { "unsupported_operation", "this renderer gives no key before rendering (render/1.2)" };
    }
    /** What render() writes for this recipe with writeRecipeMetadata, its loop in the render's output frames: a
        caller that renders in two steps gives it to convert() (SV-ENG-001). Default: nothing. */
    virtual SampleMetadata recipeMetadata (const recipe::Recipe& recipe, std::optional<int> sourceRoot = std::nullopt) const
    { (void) recipe; (void) sourceRoot; return {}; }
    /** The key convert() would give for this source and these settings. */
    virtual Result<RenderKey> conversionKeyFor (const PcmInfo& source, const RenderSettings& settings) const
    {
        (void) source; (void) settings;
        return Error { "unsupported_operation", "this renderer gives no key before rendering (render/1.2)" };
    }
};

} // namespace sv::contracts
