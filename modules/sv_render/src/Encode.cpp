#include "sv/render/Encode.h"
#include "sv/core/Hash.h"
#include <cmath>
#include <cstring>

namespace sv::render {

Result<ResolvedSettings> resolveSettings (const RenderSettings& s, int renderedRate, int renderedChannels)
{
    ResolvedSettings r;
    auto refuse = [] (std::string m) { return Error { "unsupported_settings", std::move (m) }; };
    if (s.sampleRate == 0) r.sampleRate = renderedRate;
    else if (s.sampleRate != (double) renderedRate)
        return refuse ("sample-rate conversion to " + std::to_string (s.sampleRate) + " Hz is not in renderer " + std::string (rendererVersion)
                       + " (the render is " + std::to_string (renderedRate) + " Hz)");
    else r.sampleRate = renderedRate;
    if (s.channels == 0 || s.channels == renderedChannels) r.channels = renderedChannels;
    else return refuse ("channel conversion to " + std::to_string (s.channels) + " channels is not in renderer " + std::string (rendererVersion));
    r.floatOutput = s.floatOutput;
    r.bitDepth = s.bitDepth;
    if (s.floatOutput ? s.bitDepth != 32 : (s.bitDepth != 16 && s.bitDepth != 24 && s.bitDepth != 32))
        return refuse ("bit depth " + std::to_string (s.bitDepth) + (s.floatOutput ? " float" : " integer") + " is not supported (16, 24, 32 integer; 32 float)");
    if (s.ditherMode != "none")
        return refuse ("dither \"" + s.ditherMode + "\" is not in renderer " + std::string (rendererVersion) + " (only \"none\")");
    r.ditherMode = s.ditherMode;
    return r;
}

std::string settingsHash (const ResolvedSettings& s)
{
    const std::string text = "sv-render-settings/1:{\"bit_depth\":" + std::to_string (s.bitDepth) + ",\"channels\":" + std::to_string (s.channels)
                             + ",\"dither\":\"" + s.ditherMode + "\",\"float\":" + (s.floatOutput ? "true" : "false")
                             + ",\"format\":\"wav\",\"sample_rate\":" + std::to_string (s.sampleRate) + "}";
    return sha256Hex (text);
}

std::string RenderKey::digest() const
{
    return sha256Hex ("sv-render-key/1\n" + sourceContentHash + "\n" + recipeHash + "\n" + settingsHash + "\n" + rendererVersion + "\n");
}

namespace {
void put16 (std::vector<std::uint8_t>& o, std::uint32_t v) { o.push_back ((std::uint8_t) v); o.push_back ((std::uint8_t) (v >> 8)); }
void put32 (std::vector<std::uint8_t>& o, std::uint32_t v) { for (int i = 0; i < 4; ++i) o.push_back ((std::uint8_t) (v >> (8 * i))); }
void tag (std::vector<std::uint8_t>& o, const char* t) { o.insert (o.end(), t, t + 4); }
}

std::vector<std::uint8_t> encodeWav (const RenderedAudio& a, const ResolvedSettings& s, EncodeStats* stats)
{
    EncodeStats st;
    const int ch = (int) a.channels.size();
    const std::int64_t frames = a.frames();
    const int bytes = s.bitDepth / 8;
    const std::uint64_t dataBytes = (std::uint64_t) frames * (std::uint64_t) ch * (std::uint64_t) bytes;

    std::vector<std::uint8_t> o;
    o.reserve ((std::size_t) dataBytes + 64);
    const std::uint32_t fmtSize = s.floatOutput ? 18 : 16;
    const std::uint32_t factSize = s.floatOutput ? 12 : 0;
    const std::uint32_t riffSize = (std::uint32_t) (4 + (8 + fmtSize) + factSize + 8 + dataBytes + (dataBytes & 1));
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
            double q = std::nearbyint (x * scale);   // round half to even (default rounding mode)
            if (q > hi) { q = hi; ++st.clippedSamples; }
            else if (q < lo) { q = lo; ++st.clippedSamples; }
            const auto v = (std::uint32_t) (std::int32_t) (std::int64_t) q;
            for (int b = 0; b < bytes; ++b) o.push_back ((std::uint8_t) (v >> (8 * b)));
        }
    if (dataBytes & 1) o.push_back (0);
    if (stats) *stats = st;
    return o;
}

} // namespace sv::render
