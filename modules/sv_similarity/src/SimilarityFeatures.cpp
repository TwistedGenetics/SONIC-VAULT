#include "sv/similarity/SimilarityFeatures.h"

#include "PcmRead.h"
#include "sv/core/Hash.h"
#include "sv/similarity/PitchInvariant.h"
#include "sv/similarity/SpectralSummary.h"

#include <bit>
#include <cmath>
#include <cstring>
#include <string>

namespace sv::similarity {

Result<SimilarityFeatures> computeSimilarityFeatures (const contracts::PcmSource& source)
{
    auto read = detail::readMonoPrefix (source, SimilarityFeatures::readSeconds, PitchInvariantSummary::readBlockFrames);
    if (! read)
        return read.error();
    const auto& r = *read;
    SimilarityFeatures out;
    out.sampleRate = r.sampleRate;
    out.channels = source.info().channels;
    out.frames = r.totalFrames;
    // fingerprintMono takes the first 10 s; its duration is min(n / rate, 10), the same for the 11 s prefix
    // as for the whole source.
    out.fingerprint = fingerprintMono (r.mono.data(), (std::int64_t) r.mono.size(), (double) r.sampleRate);
    out.spectral = spectralSummaryMono (r.mono.data(), (std::int64_t) r.mono.size(), r.sampleRate);
    // pitchInvariantSummary(source) is exactly this: the 11 s mono prefix, then analysisSignal and summary.
    auto inv = pitchinv::summary (pitchinv::analysisSignal (r.mono, r.sampleRate));
    double norm = 0.0;
    for (float v : inv)
        norm += (double) v * (double) v;
    if (norm > 0.0 && std::isfinite (norm))
        out.pitchInvariant = std::move (inv);
    return out;
}

// ---- SVFP 1 ---------------------------------------------------------------------------------------------

namespace {

constexpr char magic[4] = { 'S', 'V', 'F', 'P' };
constexpr std::uint32_t version = 1;

void putU32 (std::vector<std::uint8_t>& b, std::uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back ((std::uint8_t) (v >> (8 * i))); }
void putU64 (std::vector<std::uint8_t>& b, std::uint64_t v) { for (int i = 0; i < 8; ++i) b.push_back ((std::uint8_t) (v >> (8 * i))); }
void putF64 (std::vector<std::uint8_t>& b, double d) { putU64 (b, std::bit_cast<std::uint64_t> (d)); }

struct Reader
{
    const std::uint8_t* p;
    std::size_t n, at = 0;
    bool ok = true;
    std::uint64_t u (int bytes)
    {
        if (at + (std::size_t) bytes > n) { ok = false; return 0; }
        std::uint64_t v = 0;
        for (int i = 0; i < bytes; ++i)
            v |= (std::uint64_t) p[at + (std::size_t) i] << (8 * i);
        at += (std::size_t) bytes;
        return v;
    }
    double f64() { return std::bit_cast<double> (u (8)); }
};

Error bad (const std::string& why) { return Error { "bad_fingerprint", "fingerprint cache entry: " + why }; }

} // namespace

std::vector<std::uint8_t> encodeFingerprint (const Fingerprint& f)
{
    std::vector<std::uint8_t> b;
    const std::size_t cells = (std::size_t) f.rows * (std::size_t) f.frames;
    b.reserve (128 + cells / 8 + cells / 32);
    b.insert (b.end(), magic, magic + 4);
    putU32 (b, version);
    const auto& p = f.params;
    putU32 (b, (std::uint32_t) p.sampleRate);
    putU32 (b, (std::uint32_t) p.nFft);
    putU32 (b, (std::uint32_t) p.hop);
    putF64 (b, p.fmin);
    putF64 (b, p.fmax);
    putF64 (b, p.maxSeconds);
    putF64 (b, p.clampDb);
    putF64 (b, p.maskDb);
    putU32 (b, (std::uint32_t) p.smoothBins);
    putU32 (b, (std::uint32_t) f.rows);
    putU32 (b, (std::uint32_t) f.frames);
    putF64 (b, f.durationSeconds);
    const auto masked = (std::uint64_t) f.maskedCells();
    putU64 (b, masked);
    // mask: every cell, frame-major, row-minor, least significant bit first
    std::uint8_t byte = 0;
    int bit = 0;
    auto push = [&] (bool v)
    {
        if (v) byte |= (std::uint8_t) (1u << bit);
        if (++bit == 8) { b.push_back (byte); byte = 0; bit = 0; }
    };
    auto flush = [&] { if (bit > 0) { b.push_back (byte); byte = 0; bit = 0; } };
    for (int fr = 0; fr < f.frames; ++fr)
        for (int r = 0; r < f.rows; ++r)
            push (f.maskAt (r, fr));
    flush();
    // signs of the cells within the mask, in the same order
    for (int fr = 0; fr < f.frames; ++fr)
        for (int r = 0; r < f.rows; ++r)
            if (f.maskAt (r, fr))
                push (f.signAt (r, fr));
    flush();
    const auto h = xxh3_128 (b.data(), b.size());
    b.insert (b.end(), h.bytes.begin(), h.bytes.end());
    return b;
}

Result<Fingerprint> decodeFingerprint (const std::uint8_t* data, std::size_t size)
{
    if (data == nullptr || size < 4 + 16 || std::memcmp (data, magic, 4) != 0)
        return bad ("not an SVFP entry");
    const auto body = size - 16;
    const auto h = xxh3_128 (data, body);
    if (std::memcmp (h.bytes.data(), data + body, 16) != 0)
        return bad ("checksum mismatch");
    Reader rd { data, body };
    rd.at = 4;
    if (rd.u (4) != version)
        return bad ("another format version");
    Fingerprint f;
    f.params.sampleRate = (int) rd.u (4);
    f.params.nFft = (int) rd.u (4);
    f.params.hop = (int) rd.u (4);
    f.params.fmin = rd.f64();
    f.params.fmax = rd.f64();
    f.params.maxSeconds = rd.f64();
    f.params.clampDb = rd.f64();
    f.params.maskDb = rd.f64();
    f.params.smoothBins = (int) rd.u (4);
    f.rows = (int) rd.u (4);
    f.frames = (int) rd.u (4);
    f.durationSeconds = rd.f64();
    const auto masked = rd.u (8);
    if (! rd.ok || f.rows < 0 || f.frames < 0 || f.rows > 100000 || f.frames > 10000000)
        return bad ("damaged header");
    const std::size_t cells = (std::size_t) f.rows * (std::size_t) f.frames;
    if (masked > cells || rd.at + (cells + 7) / 8 + (masked + 7) / 8 != body)
        return bad ("wrong size");
    f.wordsPerFrame = (f.rows + 63) / 64;
    f.sign.assign ((std::size_t) f.frames * (std::size_t) f.wordsPerFrame, 0);
    f.mask.assign (f.sign.size(), 0);
    const std::uint8_t* maskBits = data + rd.at;
    const std::uint8_t* signBits = maskBits + (cells + 7) / 8;
    std::size_t cell = 0, s = 0;
    for (int fr = 0; fr < f.frames; ++fr)
        for (int r = 0; r < f.rows; ++r, ++cell)
            if ((maskBits[cell >> 3] >> (cell & 7)) & 1u)
            {
                const auto w = (std::size_t) fr * (std::size_t) f.wordsPerFrame + (std::size_t) (r >> 6);
                f.mask[w] |= std::uint64_t { 1 } << (r & 63);
                if ((signBits[s >> 3] >> (s & 7)) & 1u)
                    f.sign[w] |= std::uint64_t { 1 } << (r & 63);
                ++s;
            }
    if (s != masked)
        return bad ("mask count mismatch");
    return f;
}

} // namespace sv::similarity
