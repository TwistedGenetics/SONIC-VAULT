#pragma once
// Export conversion of rendered audio to file bytes (doc 11 §2.3), deterministic, and the render key
// (contract render/1.0). Renderer 0.1.0: WAV only, no sample-rate conversion, no channel change,
// 16/24-bit integer without dither or 32-bit float.
#include "sv/render/Render.h"
#include <cstdint>
#include <string>
#include <vector>

namespace sv::render {

/** As contract render/1.0. 0 in sampleRate or channels means "as rendered". */
struct RenderSettings
{
    double sampleRate = 0;
    int bitDepth = 24;
    bool floatOutput = false;
    int channels = 0;
    std::string ditherMode = "none";
};

/** Settings with every value explicit, the form that is hashed. */
struct ResolvedSettings
{
    int sampleRate = 0;
    int bitDepth = 24;
    bool floatOutput = false;
    int channels = 0;
    std::string ditherMode = "none";
};

/** Fills "as rendered" values and refuses what renderer 0.1.0 cannot do (code unsupported_settings). */
Result<ResolvedSettings> resolveSettings (const RenderSettings&, int renderedRate, int renderedChannels);

/** SHA-256 (hex) of the canonical settings text
    sv-render-settings/1:{"bit_depth":24,"channels":2,"dither":"none","float":false,"format":"wav","sample_rate":44100} */
std::string settingsHash (const ResolvedSettings&);

struct EncodeStats
{
    std::int64_t clippedSamples = 0;   // integer output: samples outside the integer range, clipped and counted
    std::int64_t overSamples = 0;      // float output: |x| > 1 (kept, not clipped)
};

/** WAV bytes: RIFF/WAVE, "fmt " (PCM, or IEEE float with cbSize 0 and a "fact" chunk), "data".
    Integer conversion: q = round-half-even(x * 2^(bits-1)), clipped to [-2^(bits-1), 2^(bits-1) - 1],
    so 16-bit input decoded as q / 32768 is reproduced exactly. No other chunks, no time stamps. */
std::vector<std::uint8_t> encodeWav (const RenderedAudio&, const ResolvedSettings&, EncodeStats* stats = nullptr);

/** Determinism key (contract render/1.0). */
struct RenderKey
{
    std::string sourceContentHash;   // the verified source.audio_hash (canonical PCM)
    std::string recipeHash;          // SHA-256 of the canonical recipe
    std::string settingsHash;        // settingsHash()
    std::string rendererVersion;
    /** SHA-256 (hex) of "sv-render-key/1\n" + the four fields, each followed by "\n": the file name stem. */
    std::string digest() const;
};

} // namespace sv::render
