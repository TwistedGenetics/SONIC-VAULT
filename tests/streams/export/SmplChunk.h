#pragma once
// Stream F's own `smpl` chunk writer for test fixtures. The shared test WAV writer (tests/unit/TestSupport.h,
// Phase 1) always writes one forward loop (frames 100-999) with a root note, so it cannot make a file
// with a root note and no loop. This writes the WAV through the shared writer without its smpl chunk, then
// inserts a smpl chunk built here: the root note, and a loop only when one is given.
// smpl layout (RIFF/WAVE, Microsoft and IBM 1991): manufacturer, product, sample period (ns), MIDI unity
// note, MIDI pitch fraction, SMPTE format, SMPTE offset, number of loops, sampler data size (9 x uint32),
// then per loop: cue point id, type (0 = forward), start, end, fraction, play count (6 x uint32).
#include "TestSupport.h"

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace svtest::exp {

struct SmplLoop { std::uint32_t start = 0, end = 0; };   // frames, end inclusive (as the smpl chunk stores it)

inline void writeWavWithSmpl (const std::filesystem::path& file, const std::vector<float>& interleaved, int rate, int channels,
                              WavOptions options, int rootMidi, std::optional<SmplLoop> loop)
{
    options.smplRoot.reset();   // the shared writer must not write its own smpl chunk
    writeWav (file, interleaved, rate, channels, options);
    std::string bytes;
    {
        std::ifstream in (file, std::ios::binary);
        bytes.assign (std::istreambuf_iterator<char> (in), {});
    }
    auto u32 = [&] (std::size_t at) { std::uint32_t v; std::memcpy (&v, bytes.data() + at, 4); return v; };   // little-endian hosts
    if (bytes.size() < 12 || bytes.compare (0, 4, "RIFF") != 0 || bytes.compare (8, 4, "WAVE") != 0)
        throw std::runtime_error ("writeWavWithSmpl: not a RIFF/WAVE file");
    // Walk the chunks to find "data" (never search the bytes: audio can contain the four letters).
    std::size_t pos = 12, dataAt = 0;
    while (pos + 8 <= bytes.size())
    {
        if (bytes.compare (pos, 4, "data") == 0) { dataAt = pos; break; }
        const auto size = u32 (pos + 4);
        pos += 8 + size + (size & 1);
    }
    if (dataAt == 0) throw std::runtime_error ("writeWavWithSmpl: no data chunk");
    std::string chunk = "smpl";
    const std::uint32_t loops = loop ? 1u : 0u;
    put32 (chunk, 36 + 24 * loops);
    put32 (chunk, 0);                                                 // manufacturer
    put32 (chunk, 0);                                                 // product
    put32 (chunk, (std::uint32_t) (1000000000.0 / rate + 0.5));       // sample period, ns
    put32 (chunk, (std::uint32_t) rootMidi);                          // MIDI unity note
    put32 (chunk, 0);                                                 // pitch fraction
    put32 (chunk, 0);                                                 // SMPTE format
    put32 (chunk, 0);                                                 // SMPTE offset
    put32 (chunk, loops);                                             // number of loops
    put32 (chunk, 0);                                                 // sampler data size
    if (loop)
    {
        put32 (chunk, 0); put32 (chunk, 0);                           // cue point id, type: forward
        put32 (chunk, loop->start); put32 (chunk, loop->end);
        put32 (chunk, 0); put32 (chunk, 0);                           // fraction, play count (0 = infinite)
    }
    bytes.insert (dataAt, chunk);
    const auto riffSize = (std::uint32_t) (bytes.size() - 8);
    for (int i = 0; i < 4; ++i) bytes[(std::size_t) (4 + i)] = (char) ((riffSize >> (8 * i)) & 0xff);
    std::ofstream (file, std::ios::binary | std::ios::trunc).write (bytes.data(), (std::streamsize) bytes.size());
}

} // namespace svtest::exp
