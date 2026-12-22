#pragma once
// Word-length conversion and WAV encoding of rendered audio (doc 11 §2.3; DSP-SPECIFICATIONS.md §5, §7),
// deterministic. Part of the pure core: no file-system header, no contract type that brings one in.
// Renderer 0.3.0: WAV only, no sample-rate conversion, no channel change, 16/24/32-bit integer with
// no dither or TPDF dither (tg.tpdf/1), or 32-bit float. Resolving contract RenderSettings into
// ResolvedSettings is the file-output adapter's job (Renderer.h).
#include "sv/render/Render.h"
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace sv::render {

/** Settings with every value explicit: the form that is hashed (method sv-render-settings/1). */
struct ResolvedSettings
{
    int sampleRate = 0;
    int bitDepth = 24;
    bool floatOutput = false;
    int channels = 0;
    std::string ditherMode = "none";
    std::string format = "wav";      // lower case; contract render/1.2 RenderSettings.format
    contracts::SampleMetadata metadata;   // written as a smpl chunk when not empty (SV-ENG-001); output frames in encodeWav()
};

/** SHA-256 (hex) of the canonical settings text, keys sorted:
    sv-render-settings/1:{"bit_depth":24,"channels":2,"dither":"none","float":false,"format":"wav","sample_rate":44100}
    With metadata to write (SV-ENG-001) the text is sv-render-settings/2, the same object with a last member
    "smpl":{"loop":[100,2000],"ping_pong":false,"root":36} (null where absent). Without, it is unchanged. */
std::string settingsHash (const ResolvedSettings&);

struct EncodeStats
{
    std::int64_t clippedSamples = 0;   // integer output: samples outside the integer range, clipped and counted
    std::int64_t overSamples = 0;      // float output: |x| > 1 (kept, not clipped)
};

/** True when every sample is already exactly an integer step at `bitDepth` (x * 2^(b-1) integral and
    in range), so integer output is a bit-perfect copy and TPDF dither would only add noise. Review 02 /
    E-115: dither only when reducing to integer PCM, never on unchanged bit-perfect copies. The renderer
    applies exactly the dither its settings ask for (a key's bytes never depend on this check); callers
    (export settings, the editor) use this to choose ditherMode "none" by default for such material. */
bool exactAtWordLength (const RenderedAudio& audio, int bitDepth);

/** The chunk a WAV with metadata ends with (SV-ENG-001): RIFF `smpl`, after `data`, so everything before it is
    what a file without metadata has. One loop at most, first and last frame included; type 0 forward, 1
    alternating (ping-pong). MIDI unity note: the root; when only a loop is known the note field must still
    hold something, so it is 60 and the product field is smplUnknownRootProduct (manufacturer 0), which
    sv_audio_io reads as "root not stated" (keep equal to the constant in its Readers.cpp). */
inline constexpr std::uint32_t smplUnknownRootProduct = 0x524E5653;   // "SVNR" in the file: Sonic Vault, no root
inline constexpr int smplUnknownRootNote = 60;

/** WAV bytes: RIFF/WAVE, "fmt " (PCM, or IEEE float with cbSize 0 and a "fact" chunk), "data".
    Integer conversion: q = round-half-even(x * 2^(bits-1)), clipped to [-2^(bits-1), 2^(bits-1) - 1],
    so 16-bit input decoded as q / 32768 is reproduced exactly. Then "smpl" if ResolvedSettings.metadata
    asks for one. No other chunks, no time stamps. */
std::vector<std::uint8_t> encodeWav (const RenderedAudio&, const ResolvedSettings&, EncodeStats* stats = nullptr,
                                     std::uint64_t ditherSeed = 0);

/** TPDF dither, method tg.tpdf/1 (ditherMode "tpdf", integer output only): before rounding, each
    sample gets d = u1 - u2 LSB, u1 and u2 uniform in [0, 1) from SplitMix64 (top 53 bits), two draws
    per sample in frame order, channels interleaved. The error q - x is then signal-independent with
    mean 0 and variance 1/4 LSB^2 (1/6 from the dither, 1/12 from rounding). The seed comes from the
    render key, so a render is still a pure function of its key. */
inline constexpr const char* ditherMethodVersion = "tg.tpdf/1";

/** The dither seed: the first 8 bytes (big-endian) of SHA-256 of
    "sv-dither/1\n" + sourcePcmHash + "\n" + recipeHash + "\n" + settingsHash + "\n" (method sv-dither/1). */
std::uint64_t ditherSeedOf (std::string_view sourcePcmHash, std::string_view recipeHash, std::string_view settingsHash);

} // namespace sv::render
