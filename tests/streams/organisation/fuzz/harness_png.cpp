// libFuzzer harness (Stream B, Review 02 / E-115): PNG validation and canonical re-encoding of icons.
// The same entry point builds with clang -fsanitize=fuzzer,address,undefined (CMake option SV_ORG_LIBFUZZER)
// and with the in-house coverage driver (driver.cpp, run.sh) where no libFuzzer runtime exists.
// Invariants beyond "no sanitizer report": anything decode() accepts has consistent sizes; canonicalise()
// of an accepted file gives the same RGBA pixels, only IHDR/IDAT/IEND, and is idempotent.
#include "sv/virtual/Png.h"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace sv::virt;

extern "C" std::size_t LLVMFuzzerMutate (std::uint8_t* data, std::size_t size, std::size_t maxSize) __attribute__ ((weak));
extern "C" void SvFuzzFixup (std::vector<std::uint8_t>& d);

namespace {
[[noreturn]] void broken (const char* what)
{
    std::fprintf (stderr, "INVARIANT FAILED: %s\n", what);
    std::fflush (stderr);
    std::abort();
}
std::uint32_t be32 (const std::string& s, std::size_t at)
{
    return ((std::uint32_t) (unsigned char) s[at] << 24) | ((std::uint32_t) (unsigned char) s[at + 1] << 16) | ((std::uint32_t) (unsigned char) s[at + 2] << 8) | (unsigned char) s[at + 3];
}
} // namespace

extern "C" int LLVMFuzzerTestOneInput (const std::uint8_t* data, std::size_t size)
{
    const std::string bytes (reinterpret_cast<const char*> (data), size);
    png::Limits limits;
    limits.maxFileBytes = 1u << 20;
    limits.minSide = 1;
    limits.maxSide = 512;
    auto img = png::decode (bytes, limits);
    if (! img) return 0;
    if (img->width < 1 || img->height < 1 || img->pixels.size() != img->rowBytes * (std::size_t) img->height) broken ("decode sizes");
    const auto rgba = png::toRgba8 (*img);
    if (rgba.size() != (std::size_t) img->width * (std::size_t) img->height * 4) broken ("rgba size");
    png::Limits big = limits;
    big.maxFileBytes = 64u << 20;
    auto canonical = png::canonicalise (bytes, big);
    if (! canonical) broken ("canonicalise refused a file decode accepted");
    const auto& c = canonical->png;
    std::size_t pos = 8;
    std::vector<std::string> types;
    while (pos + 12 <= c.size()) { types.push_back (c.substr (pos + 4, 4)); pos += 12 + be32 (c, pos); }
    if (types != std::vector<std::string> { "IHDR", "IDAT", "IEND" }) broken ("canonical chunks");
    auto back = png::decode (c, big);
    if (! back || back->colourType != 6 || back->bitDepth != 8 || png::toRgba8 (*back) != rgba) broken ("canonical pixels");
    auto again = png::canonicalise (c, big);
    if (! again || again->png != c) broken ("canonical not idempotent");
    return 0;
}

// Keeps mutations useful: repairs every chunk CRC so a change reaches the inflater and filters
// (the in-house driver applies it to half of the inputs it makes).
extern "C" void SvFuzzFixup (std::vector<std::uint8_t>& d)
{
    std::size_t pos = 8;
    while (pos + 12 <= d.size())
    {
        const std::uint32_t len = ((std::uint32_t) d[pos] << 24) | ((std::uint32_t) d[pos + 1] << 16) | ((std::uint32_t) d[pos + 2] << 8) | d[pos + 3];
        if (len > d.size() - pos - 12) break;
        const auto crc = png::crc32 (d.data() + pos + 4, 4 + len);
        for (int k = 0; k < 4; ++k) d[pos + 8 + len + (std::size_t) k] = (std::uint8_t) ((crc >> (24 - 8 * k)) & 0xFF);
        pos += 12 + len;
    }
}

// Under libFuzzer, which never calls SvFuzzFixup: libFuzzer's own mutation, then the CRC repair half of the
// time, as the in-house driver does. The driver has no LLVMFuzzerMutate; there this returns 0 and the
// driver mutates the input itself.
extern "C" std::size_t LLVMFuzzerCustomMutator (std::uint8_t* data, std::size_t size, std::size_t maxSize, unsigned int seed)
{
    if (! LLVMFuzzerMutate) return 0;
    const auto n = LLVMFuzzerMutate (data, size, maxSize);
    if (seed % 2 == 0) return n;
    std::vector<std::uint8_t> d (data, data + n);
    SvFuzzFixup (d);
    std::copy (d.begin(), d.end(), data);
    return d.size();
}
