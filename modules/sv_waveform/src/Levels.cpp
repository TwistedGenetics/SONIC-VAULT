#include "sv/waveform/Levels.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace sv::waveform {

// ---- builder ---------------------------------------------------------------------------------------
LevelBuilder::LevelBuilder (int ch, int sampleRate)
    : channels (std::max (1, ch)), stored (std::min (std::max (1, ch), maxChannels)), rate (sampleRate)
{
    cur.assign ((std::size_t) stored * 2, 0.0f);
}

void LevelBuilder::add (const float* x, std::int64_t n)
{
    for (std::int64_t f = 0; f < n; ++f)
    {
        const float* fr = x + f * channels;
        for (int c = 0; c < channels; ++c)
        {
            const float v = fr[c];
            const int s = std::min (c, stored - 1);       // extra channels fold into the last stored one
            float& lo = cur[(std::size_t) s * 2];
            float& hi = cur[(std::size_t) s * 2 + 1];
            if (inBlock == 0 && (c < stored)) { lo = v; hi = v; }
            else { lo = std::min (lo, v); hi = std::max (hi, v); }
            absMax = std::max (absMax, std::abs (v));
        }
        ++frames;
        if (++inBlock == blockFrames) closeBlock();
    }
}

void LevelBuilder::closeBlock()
{
    base.insert (base.end(), cur.begin(), cur.end());
    inBlock = 0;
    if ((std::int64_t) (base.size() / ((std::size_t) stored * 2)) >= baseBlockLimit) halve();
}

void LevelBuilder::halve()
{
    // Merge pairs of finished blocks; the block being filled continues at the new size (it holds
    // fewer frames than the old block size, so it fits).
    const std::size_t stride = (std::size_t) stored * 2;
    const std::size_t n = base.size() / stride;
    std::vector<float> out;
    out.reserve ((n / 2 + 1) * stride);
    for (std::size_t b = 0; b < n; b += 2)
        for (int c = 0; c < stored; ++c)
        {
            float lo = base[b * stride + (std::size_t) c * 2], hi = base[b * stride + (std::size_t) c * 2 + 1];
            if (b + 1 < n) { lo = std::min (lo, base[(b + 1) * stride + (std::size_t) c * 2]); hi = std::max (hi, base[(b + 1) * stride + (std::size_t) c * 2 + 1]); }
            out.push_back (lo); out.push_back (hi);
        }
    base = std::move (out);
    blockFrames *= 2;
}

Levels LevelBuilder::finish()
{
    if (inBlock > 0) { base.insert (base.end(), cur.begin(), cur.end()); inBlock = 0; }
    Levels L;
    L.frames = frames;
    L.sampleRate = rate;
    L.channels = stored;
    L.sourceChannels = channels;
    L.fullScale = std::max (1.0f, absMax);
    const std::size_t stride = (std::size_t) stored * 2;
    Level l0;
    l0.blockFrames = blockFrames;
    l0.blocks = (std::int64_t) (base.size() / stride);
    l0.data.resize (base.size());
    // Minima round down and maxima up, so quantising never makes a column smaller than its samples.
    for (std::size_t i = 0; i < base.size(); ++i)
    {
        const float v = base[i] / L.fullScale * 32767.0f;
        const float q = (i % 2 == 0) ? std::floor (v + 1e-3f) : std::ceil (v - 1e-3f);
        l0.data[i] = (std::int16_t) std::clamp (q, -32767.0f, 32767.0f);
    }
    L.levels.push_back (std::move (l0));
    while (L.levels.back().blocks > 64)
    {
        const Level& f = L.levels.back();
        Level c;
        c.blockFrames = f.blockFrames * levelFactor;
        c.blocks = (f.blocks + levelFactor - 1) / levelFactor;
        c.data.resize ((std::size_t) c.blocks * stride);
        for (std::int64_t b = 0; b < c.blocks; ++b)
            for (int ch = 0; ch < stored; ++ch)
            {
                std::int16_t lo = std::numeric_limits<std::int16_t>::max(), hi = std::numeric_limits<std::int16_t>::min();
                for (std::int64_t k = b * levelFactor; k < std::min (f.blocks, (b + 1) * levelFactor); ++k)
                {
                    lo = std::min (lo, f.data[(std::size_t) k * stride + (std::size_t) ch * 2]);
                    hi = std::max (hi, f.data[(std::size_t) k * stride + (std::size_t) ch * 2 + 1]);
                }
                c.data[(std::size_t) b * stride + (std::size_t) ch * 2] = lo;
                c.data[(std::size_t) b * stride + (std::size_t) ch * 2 + 1] = hi;
            }
        L.levels.push_back (std::move (c));
    }
    base.clear(); base.shrink_to_fit();
    return L;
}

// ---- levels ----------------------------------------------------------------------------------------
std::size_t Levels::bytes() const
{
    std::size_t n = sizeof (Levels);
    for (auto& l : levels) n += sizeof (Level) + l.data.size() * sizeof (std::int16_t);
    return n;
}

const Level& Levels::levelFor (double framesPerColumn) const
{
    const double target = std::max (1.0, framesPerColumn / 4.0);
    const Level* best = &levels.front();
    for (auto& l : levels) if ((double) l.blockFrames <= target) best = &l;
    return *best;
}

void Levels::envelope (std::int64_t start, std::int64_t end, int columns, int channel, std::vector<Column>& out) const
{
    out.assign ((std::size_t) std::max (0, columns), Column());
    if (levels.empty() || columns <= 0 || end <= start) return;
    start = std::max<std::int64_t> (0, start);
    end = std::min (end, frames);
    if (end <= start) return;
    const double span = (double) (end - start);
    const Level& l = levelFor (span / columns);
    const std::size_t stride = (std::size_t) channels * 2;
    const int c0 = channel < 0 ? 0 : std::min (channel, channels - 1);
    const int c1 = channel < 0 ? channels : c0 + 1;
    const float k = fullScale / 32767.0f;
    for (int col = 0; col < columns; ++col)
    {
        const std::int64_t a = start + (std::int64_t) std::floor (span * col / columns);
        const std::int64_t b = start + (std::int64_t) std::floor (span * (col + 1) / columns);
        if (b <= a) continue;
        const std::int64_t b0 = std::clamp<std::int64_t> (a / l.blockFrames, 0, l.blocks - 1);
        const std::int64_t b1 = std::clamp<std::int64_t> ((b - 1) / l.blockFrames, 0, l.blocks - 1);
        int lo = 32767, hi = -32767;
        for (std::int64_t blk = b0; blk <= b1; ++blk)
            for (int ch = c0; ch < c1; ++ch)
            {
                lo = std::min (lo, (int) l.data[(std::size_t) blk * stride + (std::size_t) ch * 2]);
                hi = std::max (hi, (int) l.data[(std::size_t) blk * stride + (std::size_t) ch * 2 + 1]);
            }
        auto& o = out[(std::size_t) col];
        o.min = (float) lo * k; o.max = (float) hi * k; o.empty = false;
    }
}

float Levels::sample (std::int64_t frame, int channel) const
{
    if (! sampleExact() || frame < 0 || frame >= levels[0].blocks) return 0.0f;
    const int ch = std::clamp (channel, 0, channels - 1);
    const auto& d = levels[0].data;
    const std::size_t i = ((std::size_t) frame * (std::size_t) channels + (std::size_t) ch) * 2;
    return 0.5f * ((float) d[i] + (float) d[i + 1]) * fullScale / 32767.0f;
}

// ---- encoding ----------------------------------------------------------------------------------------
namespace {
void put (std::vector<std::uint8_t>& o, const void* p, std::size_t n) { auto* b = (const std::uint8_t*) p; o.insert (o.end(), b, b + n); }
template <typename T> void putv (std::vector<std::uint8_t>& o, T v) { put (o, &v, sizeof v); }
template <typename T> bool getv (const std::uint8_t*& p, const std::uint8_t* e, T& v)
{ if ((std::size_t) (e - p) < sizeof v) return false; std::memcpy (&v, p, sizeof v); p += sizeof v; return true; }
constexpr std::uint32_t magic = 0x46575653;   // "SVWF"
constexpr std::uint8_t formatVersion = 1;
}

std::vector<std::uint8_t> Levels::encode() const
{
    std::vector<std::uint8_t> o;
    o.reserve (bytes() + 64);
    putv (o, magic); putv (o, formatVersion);
    putv (o, (std::int64_t) frames); putv (o, (std::int32_t) sampleRate);
    putv (o, (std::uint8_t) channels); putv (o, (std::uint8_t) std::min (255, sourceChannels));
    putv (o, fullScale); putv (o, (std::uint8_t) levels.size());
    for (auto& l : levels)
    {
        putv (o, (std::int64_t) l.blockFrames); putv (o, (std::int64_t) l.blocks);
        put (o, l.data.data(), l.data.size() * sizeof (std::int16_t));   // little-endian hosts only (macOS, Linux, Windows on x86/ARM)
    }
    return o;
}

std::optional<Levels> Levels::decode (const std::uint8_t* p, std::size_t size)
{
    const std::uint8_t* e = p + size;
    std::uint32_t m = 0; std::uint8_t v = 0, ch = 0, src = 0, nl = 0;
    std::int64_t frames = 0; std::int32_t rate = 0; float fs = 1;
    if (! getv (p, e, m) || m != magic || ! getv (p, e, v) || v != formatVersion) return std::nullopt;
    if (! getv (p, e, frames) || ! getv (p, e, rate) || ! getv (p, e, ch) || ! getv (p, e, src) || ! getv (p, e, fs) || ! getv (p, e, nl)) return std::nullopt;
    if (ch == 0 || ch > maxChannels || frames < 0 || ! (fs >= 1.0f) || nl == 0) return std::nullopt;
    Levels L;
    L.frames = frames; L.sampleRate = rate; L.channels = ch; L.sourceChannels = src; L.fullScale = fs;
    for (int i = 0; i < nl; ++i)
    {
        Level l;
        if (! getv (p, e, l.blockFrames) || ! getv (p, e, l.blocks) || l.blockFrames < 1 || l.blocks < 0) return std::nullopt;
        const std::size_t count = (std::size_t) l.blocks * ch * 2;
        if ((std::size_t) (e - p) < count * sizeof (std::int16_t)) return std::nullopt;
        l.data.resize (count);
        std::memcpy (l.data.data(), p, count * sizeof (std::int16_t));
        p += count * sizeof (std::int16_t);
        L.levels.push_back (std::move (l));
    }
    if (p != e || L.levels[0].blocks == 0) return std::nullopt;
    return L;
}

} // namespace sv::waveform
