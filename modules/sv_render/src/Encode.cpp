#include "sv/render/Encode.h"
#include "sv/core/Hash.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace sv::render {

std::string settingsHash (const ResolvedSettings& s)
{
    const bool plain = s.metadata.empty();
    std::string smpl;
    if (! plain)
        smpl = ",\"smpl\":{\"loop\":" + (s.metadata.loop ? "[" + std::to_string (s.metadata.loop->first) + "," + std::to_string (s.metadata.loop->second) + "]" : std::string ("null"))
             + ",\"loop_type\":" + std::to_string (s.metadata.loopType) + ",\"pitch_fraction\":" + std::to_string (s.metadata.pitchFraction)
             + ",\"play_count\":" + std::to_string (s.metadata.playCount) + ",\"root\":" + (s.metadata.rootMidi ? std::to_string (*s.metadata.rootMidi) : std::string ("null")) + "}";
    const std::string text = std::string ("sv-render-settings/") + (plain ? "1" : "2") + ":{\"bit_depth\":" + std::to_string (s.bitDepth) + ",\"channels\":" + std::to_string (s.channels)
                             + ",\"dither\":\"" + s.ditherMode + "\",\"float\":" + (s.floatOutput ? "true" : "false")
                             + ",\"format\":\"" + s.format + "\",\"sample_rate\":" + std::to_string (s.sampleRate) + smpl + "}";
    return sha256Hex (text);
}

std::uint64_t ditherSeedOf (std::string_view sourcePcmHash, std::string_view recipeHash, std::string_view settingsHashText)
{
    Sha256 h;
    const std::string t = "sv-dither/1\n" + std::string (sourcePcmHash) + "\n" + std::string (recipeHash) + "\n" + std::string (settingsHashText) + "\n";
    h.update (t.data(), t.size());
    const auto d = h.digest();
    std::uint64_t seed = 0;
    for (int i = 0; i < 8; ++i) seed = (seed << 8) | d[(std::size_t) i];
    return seed;
}

namespace {
struct SplitMix64
{
    std::uint64_t s;
    std::uint64_t next() { std::uint64_t z = (s += 0x9E3779B97F4A7C15ull); z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull; z = (z ^ (z >> 27)) * 0x94D049BB133111EBull; return z ^ (z >> 31); }
    double uniform() { return (double) (next() >> 11) * 0x1.0p-53; }
};
void put16 (std::vector<std::uint8_t>& o, std::uint32_t v) { o.push_back ((std::uint8_t) v); o.push_back ((std::uint8_t) (v >> 8)); }
void put32 (std::vector<std::uint8_t>& o, std::uint32_t v) { for (int i = 0; i < 4; ++i) o.push_back ((std::uint8_t) (v >> (8 * i))); }
void tag (std::vector<std::uint8_t>& o, const char* t) { o.insert (o.end(), t, t + 4); }
}

std::vector<std::uint8_t> encodeWav (const RenderedAudio& a, const ResolvedSettings& s, EncodeStats* stats, std::uint64_t seed)
{
    SplitMix64 rng { seed };
    const bool dither = s.ditherMode == "tpdf" && ! s.floatOutput;
    EncodeStats st;
    const int ch = (int) a.channels.size();
    const std::int64_t frames = a.frames();
    const int bytes = s.bitDepth / 8;
    const std::uint64_t dataBytes = (std::uint64_t) frames * (std::uint64_t) ch * (std::uint64_t) bytes;

    std::vector<std::uint8_t> o;
    o.reserve ((std::size_t) dataBytes + 64);
    const std::uint32_t fmtSize = s.floatOutput ? 18 : 16;
    const std::uint32_t factSize = s.floatOutput ? 12 : 0;
    const auto& meta = s.metadata;
    const std::uint32_t smplSize = meta.empty() ? 0 : 36 + (meta.loop ? 24 : 0);
    const std::uint32_t riffSize = (std::uint32_t) (4 + (8 + fmtSize) + factSize + 8 + dataBytes + (dataBytes & 1) + (smplSize ? 8 + smplSize : 0));
    tag (o, "RIFF"); put32 (o, riffSize); tag (o, "WAVE");
    tag (o, "fmt "); put32 (o, fmtSize);
    put16 (o, s.floatOutput ? 3 : 1);
    put16 (o, (std::uint32_t) ch);
    put32 (o, (std::uint32_t) s.sampleRate);
    put32 (o, (std::uint32_t) (s.sampleRate * ch * bytes));
    put16 (o, (std::uint32_t) (ch * bytes));
    put16 (o, (std::uint32_t) s.bitDepth);
    if (s.floatOutput) { put16 (o, 0); tag (o, "fact"); put32 (o, 4); put32 (o, (std::uint32_t) frames); }
    tag (o, "data"); put32 (o, (std::uint32_t) dataBytes);

    const double scale = std::ldexp (1.0, s.bitDepth - 1);
    const double hi = scale - 1, lo = -scale;
    for (std::int64_t i = 0; i < frames; ++i)
        for (int c = 0; c < ch; ++c)
        {
            const double x = a.channels[(std::size_t) c][(std::size_t) i];
            if (s.floatOutput)
            {
                if (std::abs (x) > 1.0) ++st.overSamples;
                const float f = (float) x;
                std::uint32_t u;
                std::memcpy (&u, &f, 4);
                put32 (o, u);
                continue;
            }
            double scaled = x * scale;
            if (dither) { const double u1 = rng.uniform(), u2 = rng.uniform(); scaled += u1 - u2; }
            double q = std::nearbyint (scaled);   // round half to even (default rounding mode)
            if (q > hi) { q = hi; ++st.clippedSamples; }
            else if (q < lo) { q = lo; ++st.clippedSamples; }
            const auto v = (std::uint32_t) (std::int32_t) (std::int64_t) q;
            for (int b = 0; b < bytes; ++b) o.push_back ((std::uint8_t) (v >> (8 * b)));
        }
    if (dataBytes & 1) o.push_back (0);
    if (smplSize)   // Encode.h, smplUnknownRootProduct
    {
        tag (o, "smpl"); put32 (o, smplSize);
        put32 (o, 0);                                                       // manufacturer: none
        put32 (o, meta.rootMidi ? 0 : smplUnknownRootProduct);
        put32 (o, (std::uint32_t) ((1000000000ll + s.sampleRate / 2) / s.sampleRate));   // sample period, ns
        put32 (o, (std::uint32_t) meta.rootMidi.value_or (smplUnknownRootNote));
        put32 (o, meta.rootMidi ? meta.pitchFraction : 0); put32 (o, 0); put32 (o, 0);   // pitch fraction, SMPTE format and offset
        put32 (o, meta.loop ? 1 : 0); put32 (o, 0);                          // loops, sampler data size
        if (meta.loop)
        {
            // End exclusive here, inclusive in the chunk. A loop that a shorter output rounds to nothing keeps one frame.
            const std::int64_t last = std::clamp<std::int64_t> (meta.loop->second - 1, 0, std::max<std::int64_t> (frames - 1, 0));
            const std::int64_t first = std::clamp<std::int64_t> (meta.loop->first, 0, last);
            put32 (o, 0); put32 (o, meta.loopType);                          // cue point id, type
            put32 (o, (std::uint32_t) first); put32 (o, (std::uint32_t) last);
            put32 (o, 0); put32 (o, meta.playCount);                         // fraction, play count (0: for ever)
        }
    }
    if (stats) *stats = st;
    return o;
}

bool exactAtWordLength (const RenderedAudio& audio, int bitDepth)
{
    if (bitDepth < 2 || bitDepth > 32) return false;
    const double scale = std::ldexp (1.0, bitDepth - 1), lo = -scale, hi = scale - 1;
    for (const auto& c : audio.channels)
        for (const double x : c)
        {
            const double q = x * scale;   // exact (power-of-two scaling)
            if (q != std::floor (q) || q < lo || q > hi) return false;
        }
    return true;
}

} // namespace sv::render
