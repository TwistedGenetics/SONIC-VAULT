#pragma once
// Test helpers: an independent WAV writer (not dr_wav, so decoder tests do not test a library
// against itself), signal generators and a temporary directory.
#include "sv/core/Util.h"
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <optional>
#include <random>
#include <string>
#include <vector>

namespace svtest {

namespace fs = std::filesystem;

struct TempDir
{
    fs::path path;
    TempDir() { path = fs::temp_directory_path() / ("sv-test-" + sv::newUuid()); fs::create_directories (path); }
    ~TempDir() { std::error_code ec; fs::remove_all (path, ec); }
};

inline constexpr double pi = 3.14159265358979323846;

/** Interleaved sine: every channel identical unless phaseStep is set. */
inline std::vector<float> sine (double hz, double amplitude, double seconds, int rate, int channels = 1, double dc = 0)
{
    const auto n = (std::size_t) std::llround (seconds * rate);
    std::vector<float> v (n * (std::size_t) channels);
    for (std::size_t i = 0; i < n; ++i)
        for (int c = 0; c < channels; ++c)
            v[i * (std::size_t) channels + (std::size_t) c] = (float) (amplitude * std::sin (2 * pi * hz * (double) i / rate) + dc);
    return v;
}

inline std::vector<float> saw (double hz, double amplitude, double seconds, int rate)
{
    const auto n = (std::size_t) std::llround (seconds * rate);
    std::vector<float> v (n);
    for (std::size_t i = 0; i < n; ++i) { const double ph = std::fmod (hz * (double) i / rate, 1.0); v[i] = (float) (amplitude * (2 * ph - 1)); }
    return v;
}

inline std::vector<float> noise (double amplitude, double seconds, int rate, unsigned seed = 1)
{
    std::mt19937 g (seed);
    std::uniform_real_distribution<float> d (-1.0f, 1.0f);
    std::vector<float> v ((std::size_t) std::llround (seconds * rate));
    for (auto& x : v) x = (float) amplitude * d (g);
    return v;
}

inline std::vector<float> silence (double seconds, int rate, int channels = 1)
{
    return std::vector<float> ((std::size_t) std::llround (seconds * rate) * (std::size_t) channels, 0.0f);
}

inline void append (std::vector<float>& a, const std::vector<float>& b) { a.insert (a.end(), b.begin(), b.end()); }

struct WavOptions
{
    int bits = 16;                 // 16, 24, 32 (int) or 32 float when isFloat
    bool isFloat = false;
    std::optional<int> smplRoot;   // writes a smpl chunk
    std::optional<float> acidTempo;
    std::optional<int> acidRoot;
    bool acidOneShot = false;
};

inline void put16 (std::string& s, std::uint16_t v) { s += (char) (v & 0xff); s += (char) (v >> 8); }
inline void put32 (std::string& s, std::uint32_t v) { for (int i = 0; i < 4; ++i) s += (char) ((v >> (8 * i)) & 0xff); }

inline void writeWav (const fs::path& file, const std::vector<float>& interleaved, int rate, int channels, WavOptions o = {})
{
    std::string data;
    const int bytes = o.bits / 8;
    for (float f : interleaved)
    {
        if (o.isFloat) { std::uint32_t u; std::memcpy (&u, &f, 4); put32 (data, u); continue; }
        const double maxv = std::ldexp (1.0, o.bits - 1) - 1;
        auto q = (std::int64_t) std::llround (std::max (-1.0, std::min (1.0, (double) f)) * maxv);
        for (int b = 0; b < bytes; ++b) data += (char) ((q >> (8 * b)) & 0xff);
    }
    std::string chunks;
    chunks += "fmt "; put32 (chunks, 16);
    put16 (chunks, o.isFloat ? 3 : 1); put16 (chunks, (std::uint16_t) channels); put32 (chunks, (std::uint32_t) rate);
    put32 (chunks, (std::uint32_t) (rate * channels * bytes)); put16 (chunks, (std::uint16_t) (channels * bytes)); put16 (chunks, (std::uint16_t) o.bits);
    if (o.smplRoot)
    {
        chunks += "smpl"; put32 (chunks, 36 + 24);
        put32 (chunks, 0); put32 (chunks, 0); put32 (chunks, (std::uint32_t) (1000000000.0 / rate));
        put32 (chunks, (std::uint32_t) *o.smplRoot); put32 (chunks, 0); put32 (chunks, 0); put32 (chunks, 0);
        put32 (chunks, 1); put32 (chunks, 0);                                   // one loop
        put32 (chunks, 0); put32 (chunks, 0); put32 (chunks, 100); put32 (chunks, 999); put32 (chunks, 0); put32 (chunks, 0);
    }
    if (o.acidTempo || o.acidRoot)
    {
        chunks += "acid"; put32 (chunks, 24);
        std::uint32_t flags = (o.acidOneShot ? 1u : 0u) | (o.acidRoot ? 2u : 0u);
        put32 (chunks, flags); put16 (chunks, (std::uint16_t) o.acidRoot.value_or (60)); put16 (chunks, 0x8000);
        put32 (chunks, 0); put32 (chunks, 4); put16 (chunks, 4); put16 (chunks, 4);
        float t = o.acidTempo.value_or (120.0f); std::uint32_t u; std::memcpy (&u, &t, 4); put32 (chunks, u);
    }
    chunks += "data"; put32 (chunks, (std::uint32_t) data.size()); chunks += data;
    if (data.size() % 2) chunks += '\0';
    std::string out = "RIFF"; put32 (out, (std::uint32_t) (4 + chunks.size())); out += "WAVE"; out += chunks;
    fs::create_directories (file.parent_path());
    std::ofstream (file, std::ios::binary).write (out.data(), (std::streamsize) out.size());
}

inline fs::path sourceDir() { return fs::path (SV_SOURCE_DIR); }

} // namespace svtest
