#include "sv/waveform/Levels.h"
#include "sv/core/Hash.h"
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
            float v = fr[c];
            float vlo = v, vhi = v;
            if (! std::isfinite (v))
            {
                // SV-R39: a NaN or infinite sample is never a number on screen: infinities are drawn
                // at full scale with their sign, a NaN over the full height, and they are counted.
                ++nonFinite;
                const float big = std::numeric_limits<float>::max();
                if (std::isnan (v)) { vlo = -big; vhi = big; }
                else { vlo = vhi = v > 0 ? big : -big; }
            }
            else absMax = std::max (absMax, std::abs (v));
            const int s = std::min (c, stored - 1);       // extra channels fold into the last stored one
            float& lo = cur[(std::size_t) s * 2];
            float& hi = cur[(std::size_t) s * 2 + 1];
            if (inBlock == 0 && (c < stored)) { lo = vlo; hi = vhi; }
            else { lo = std::min (lo, vlo); hi = std::max (hi, vhi); }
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
    L.nonFinite = nonFinite;
    const std::size_t stride = (std::size_t) stored * 2;
    Level l0;
    l0.blockFrames = blockFrames;
    l0.blocks = (std::int64_t) (base.size() / stride);
    l0.data.resize (base.size());
    // SV-R39: minima round down and maxima up, in double precision and with no allowance, so a
    // quantised block always contains its samples exactly (and by less than one step more).
    const double scale = 32767.0 / (double) L.fullScale;
    for (std::size_t i = 0; i < base.size(); ++i)
    {
        const double v = (double) base[i] * scale;
        const double q = (i % 2 == 0) ? std::floor (v) : std::ceil (v);
        l0.data[i] = (std::int16_t) std::clamp (q, -32767.0, 32767.0);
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

void Levels::accumulate (std::size_t level, std::int64_t a, std::int64_t b, int c0, int c1, int& lo, int& hi) const
{
    // Frames [a, b) at this level: whole blocks here, the partial blocks at either edge from the
    // level below (SV-R39). At the finest level a partial block is used whole: that is the only
    // overreach, at most one finest block at each edge, and none when it holds single samples.
    if (a >= b) return;
    const Level& l = levels[level];
    const std::size_t stride = (std::size_t) channels * 2;
    const std::int64_t B = l.blockFrames;
    auto take = [&] (std::int64_t first, std::int64_t last)   // block indices, inclusive
    {
        first = std::max<std::int64_t> (first, 0);
        last = std::min<std::int64_t> (last, l.blocks - 1);
        for (std::int64_t blk = first; blk <= last; ++blk)
            for (int ch = c0; ch < c1; ++ch)
            {
                lo = std::min (lo, (int) l.data[(std::size_t) blk * stride + (std::size_t) ch * 2]);
                hi = std::max (hi, (int) l.data[(std::size_t) blk * stride + (std::size_t) ch * 2 + 1]);
            }
    };
    if (level == 0) { take (a / B, (b - 1) / B); return; }
    const std::int64_t fa = (a + B - 1) / B * B;   // first whole block's start
    const std::int64_t fb = b / B * B;             // last whole block's end
    if (fa >= fb) { accumulate (level - 1, a, b, c0, c1, lo, hi); return; }
    take (fa / B, fb / B - 1);
    accumulate (level - 1, a, fa, c0, c1, lo, hi);
    accumulate (level - 1, fb, b, c0, c1, lo, hi);
}

void Levels::envelope (std::int64_t start, std::int64_t end, int columns, int channel, std::vector<Column>& out) const
{
    out.assign ((std::size_t) std::max (0, columns), Column());
    if (levels.empty() || columns <= 0 || end <= start || channels <= 0) return;
    start = std::max<std::int64_t> (0, start);
    end = std::min (end, frames);
    if (end <= start) return;
    const double span = (double) (end - start);
    // The level whose blocks are at most a quarter column: few whole blocks per column, and the
    // edges refined from the levels below.
    const Level& chosen = levelFor (span / columns);
    const std::size_t top = (std::size_t) (&chosen - levels.data());
    const int c0 = channel < 0 ? 0 : std::min (channel, channels - 1);
    const int c1 = channel < 0 ? channels : c0 + 1;
    const double k = (double) fullScale / 32767.0;
    for (int col = 0; col < columns; ++col)
    {
        const std::int64_t a = start + (std::int64_t) std::floor (span * col / columns);
        const std::int64_t b = start + (std::int64_t) std::floor (span * (col + 1) / columns);
        if (b <= a) continue;
        int lo = 32767, hi = -32767;
        accumulate (top, a, b, c0, c1, lo, hi);
        if (lo > hi) continue;   // no block (cannot happen with decoded or built levels)
        // Rounded outwards to float, so the bound stays exact.
        const double dlo = lo * k, dhi = hi * k;
        float flo = (float) dlo, fhi = (float) dhi;
        if ((double) flo > dlo) flo = std::nextafter (flo, -std::numeric_limits<float>::infinity());
        if ((double) fhi < dhi) fhi = std::nextafter (fhi, std::numeric_limits<float>::infinity());
        auto& o = out[(std::size_t) col];
        o.min = flo; o.max = fhi; o.empty = false;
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

// ---- encoding (SV-R40) --------------------------------------------------------------------------------
// Little-endian layout (macOS, Linux and Windows on x86 and ARM):
//   magic "SVWF", format version, frames, sample rate, channels stored, source channels, full scale,
//   non-finite samples, level count, then per level its block size, block count and min/max values,
//   then xxh3-128 of everything before it.
namespace {
void put (std::vector<std::uint8_t>& o, const void* p, std::size_t n) { auto* b = (const std::uint8_t*) p; o.insert (o.end(), b, b + n); }
template <typename T> void putv (std::vector<std::uint8_t>& o, T v) { put (o, &v, sizeof v); }
template <typename T> bool getv (const std::uint8_t*& p, const std::uint8_t* e, T& v)
{ if ((std::size_t) (e - p) < sizeof v) return false; std::memcpy (&v, p, sizeof v); p += sizeof v; return true; }
constexpr std::uint32_t magic = 0x46575653;   // "SVWF"
constexpr std::uint8_t formatVersion = 2;
constexpr std::size_t checksumBytes = 16;
constexpr std::int64_t maxFrames = (std::int64_t) 1 << 40;   // far beyond 24 hours at 768 kHz
constexpr int maxLevels = 40;
}

std::vector<std::uint8_t> Levels::encode() const
{
    std::vector<std::uint8_t> o;
    o.reserve (bytes() + 96);
    putv (o, magic); putv (o, formatVersion);
    putv (o, (std::int64_t) frames); putv (o, (std::int32_t) sampleRate);
    putv (o, (std::uint8_t) channels); putv (o, (std::uint8_t) std::clamp (sourceChannels, 0, 255));
    putv (o, fullScale); putv (o, (std::int64_t) nonFinite); putv (o, (std::uint8_t) levels.size());
    for (auto& l : levels)
    {
        putv (o, (std::int64_t) l.blockFrames); putv (o, (std::int64_t) l.blocks);
        put (o, l.data.data(), l.data.size() * sizeof (std::int16_t));
    }
    const auto h = xxh3_128 (o.data(), o.size());
    put (o, h.bytes.data(), checksumBytes);
    return o;
}

std::optional<Levels> Levels::decode (const std::uint8_t* data, std::size_t size)
{
    if (! data || size < checksumBytes + 4) return std::nullopt;
    // The checksum first: a damaged or altered entry is rejected before anything is read from it.
    const std::size_t body = size - checksumBytes;
    const auto h = xxh3_128 (data, body);
    if (std::memcmp (h.bytes.data(), data + body, checksumBytes) != 0) return std::nullopt;
    const std::uint8_t* p = data;
    const std::uint8_t* e = data + body;
    std::uint32_t m = 0; std::uint8_t v = 0, ch = 0, src = 0, nl = 0;
    std::int64_t frames = 0, nonFinite = 0; std::int32_t rate = 0; float fs = 1;
    if (! getv (p, e, m) || m != magic || ! getv (p, e, v) || v != formatVersion) return std::nullopt;
    if (! getv (p, e, frames) || ! getv (p, e, rate) || ! getv (p, e, ch) || ! getv (p, e, src) || ! getv (p, e, fs)
        || ! getv (p, e, nonFinite) || ! getv (p, e, nl)) return std::nullopt;
    if (ch == 0 || ch > maxChannels || src < ch || frames < 1 || frames > maxFrames || rate < 1 || rate > 10'000'000
        || ! std::isfinite (fs) || fs < 1.0f || nonFinite < 0 || nl == 0 || nl > maxLevels) return std::nullopt;
    Levels L;
    L.frames = frames; L.sampleRate = rate; L.channels = ch; L.sourceChannels = src; L.fullScale = fs; L.nonFinite = nonFinite;
    const std::size_t stride = (std::size_t) ch * 2;
    for (int i = 0; i < nl; ++i)
    {
        Level l;
        if (! getv (p, e, l.blockFrames) || ! getv (p, e, l.blocks)) return std::nullopt;
        // Every count follows from the frame count: the finest block size is a power of two, each
        // coarser level's is four times the one below, and the block count covers the frames exactly.
        const std::int64_t expectedBlock = i == 0 ? l.blockFrames : L.levels.back().blockFrames * levelFactor;
        if (l.blockFrames < 1 || l.blockFrames > maxFrames || l.blockFrames != expectedBlock) return std::nullopt;
        if (i == 0 && (l.blockFrames & (l.blockFrames - 1)) != 0) return std::nullopt;
        if (l.blocks != (frames + l.blockFrames - 1) / l.blockFrames) return std::nullopt;
        if (i == 0 && l.blocks > baseBlockLimit) return std::nullopt;
        const std::size_t remaining = (std::size_t) (e - p);
        if ((std::uint64_t) l.blocks > remaining / (stride * sizeof (std::int16_t))) return std::nullopt;   // no overflow
        const std::size_t count = (std::size_t) l.blocks * stride;
        l.data.resize (count);
        std::memcpy (l.data.data(), p, count * sizeof (std::int16_t));
        p += count * sizeof (std::int16_t);
        for (std::size_t k = 0; k < count; k += 2)
            if (l.data[k] < -32767 || l.data[k + 1] < -32767 || l.data[k] > l.data[k + 1]) return std::nullopt;
        if (i > 0)
        {
            // Each block merges the (up to) four below it, exactly.
            const Level& f = L.levels.back();
            for (std::int64_t b = 0; b < l.blocks; ++b)
                for (std::size_t c = 0; c < (std::size_t) ch; ++c)
                {
                    int lo = 32767, hi = -32767;
                    for (std::int64_t k = b * levelFactor; k < std::min (f.blocks, (b + 1) * levelFactor); ++k)
                    {
                        lo = std::min (lo, (int) f.data[(std::size_t) k * stride + c * 2]);
                        hi = std::max (hi, (int) f.data[(std::size_t) k * stride + c * 2 + 1]);
                    }
                    if (lo != l.data[(std::size_t) b * stride + c * 2] || hi != l.data[(std::size_t) b * stride + c * 2 + 1]) return std::nullopt;
                }
        }
        L.levels.push_back (std::move (l));
    }
    if (p != e) return std::nullopt;
    // The coarsest level is the first with at most 64 blocks, as the builder makes them.
    if (L.levels.back().blocks > 64) return std::nullopt;
    for (std::size_t i = 0; i + 1 < L.levels.size(); ++i) if (L.levels[i].blocks <= 64) return std::nullopt;
    return L;
}

} // namespace sv::waveform
