#pragma once
// Stream C test helpers: data files, an exact 16-bit WAV writer (integer samples written as they are,
// so a decoded sample is exactly v / 32768), file hashing, and integer signal generators that the
// Python reference (tools/make_render_reference.py) reproduces bit for bit.
#include "TestSupport.h"
#include "sv/core/Hash.h"
#include "sv/core/Json.h"
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace svtest::editor {

namespace fs = std::filesystem;

inline std::string readText (const fs::path& p)
{
    std::ifstream in (p, std::ios::binary);
    if (! in) throw std::runtime_error ("cannot read " + p.string());
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}

inline fs::path dataDir() { return sourceDir() / "tests" / "streams" / "editor" / "data"; }

inline sv::json::Value readJson (const fs::path& p)
{
    sv::json::ParseError e;
    auto v = sv::json::parse (readText (p), &e);
    if (! v) throw std::runtime_error ("bad JSON in " + p.string() + ": " + e.message);
    return *v;
}

/** SHA-256 of a file's bytes (to prove sources are unchanged). */
inline std::string fileSha256 (const fs::path& p) { return sv::sha256Hex (readText (p)); }

/** Every regular file under a directory with its SHA-256, sorted by path. */
inline std::vector<std::pair<std::string, std::string>> snapshot (const fs::path& dir)
{
    std::vector<std::pair<std::string, std::string>> out;
    for (auto& e : fs::recursive_directory_iterator (dir))
        if (e.is_regular_file()) out.emplace_back (e.path().string(), fileSha256 (e.path()));
    std::sort (out.begin(), out.end());
    return out;
}

/** 16-bit PCM WAV from integer samples (interleaved), written exactly. */
inline void writeWav16 (const fs::path& file, const std::vector<std::int16_t>& interleaved, int rate, int channels)
{
    std::string data;
    for (auto s : interleaved) put16 (data, (std::uint16_t) s);
    std::string chunks;
    chunks += "fmt "; put32 (chunks, 16);
    put16 (chunks, 1); put16 (chunks, (std::uint16_t) channels); put32 (chunks, (std::uint32_t) rate);
    put32 (chunks, (std::uint32_t) (rate * channels * 2)); put16 (chunks, (std::uint16_t) (channels * 2)); put16 (chunks, 16);
    chunks += "data"; put32 (chunks, (std::uint32_t) data.size()); chunks += data;
    std::string out = "RIFF"; put32 (out, (std::uint32_t) (4 + chunks.size())); out += "WAVE"; out += chunks;
    fs::create_directories (file.parent_path());
    std::ofstream (file, std::ios::binary).write (out.data(), (std::streamsize) out.size());
}

/** Integer test signals shared with the Python reference. Values stay in [-32767, 32767].
    "lcg":  x <- (1103515245 x + 12345) mod 2^31 per sample and channel (seed + channel), s = (x >> 15) - 32768, clamped
    "ramp": s = ((n * step + c * 7919) mod 65535) - 32767
    "pulse": s = 30000 for n mod period < width, -20000 otherwise; channel c scales by (c + 1) / channels */
inline std::vector<std::int16_t> integerSignal (const std::string& kind, std::int64_t frames, int channels, std::int64_t param)
{
    std::vector<std::int16_t> v ((std::size_t) (frames * channels));
    for (int c = 0; c < channels; ++c)
    {
        std::uint64_t x = (std::uint64_t) (param + c);
        for (std::int64_t n = 0; n < frames; ++n)
        {
            std::int64_t s = 0;
            if (kind == "lcg")
            {
                x = (1103515245ull * x + 12345ull) % 2147483648ull;
                s = (std::int64_t) (x >> 15) - 32768;
            }
            else if (kind == "ramp") s = ((n * param + c * 7919) % 65535) - 32767;
            else if (kind == "pulse") s = (n % param < param / 4 ? 30000 : -20000) * (c + 1) / channels;
            else throw std::runtime_error ("unknown signal " + kind);
            s = std::max<std::int64_t> (-32767, std::min<std::int64_t> (32767, s));
            v[(std::size_t) (n * channels + c)] = (std::int16_t) s;
        }
    }
    return v;
}

} // namespace svtest::editor
