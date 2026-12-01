#pragma once
// PNG checks for user icons (Stream B, item 4). A self-contained, bounded decoder written for this
// project from the PNG (ISO/IEC 15948) and zlib/deflate (RFC 1950, RFC 1951) specifications; no
// third-party code. It decodes the whole image so that a file is accepted only if every chunk CRC, the
// zlib stream, its Adler-32 and every scanline filter are valid, and it never allocates more than the
// image's own size: dimensions are checked from IHDR before any data is inflated, and inflating stops
// at exactly the expected number of bytes.
//
// Accepted: PNG greyscale, RGB, palette, grey+alpha and RGBA at every bit depth the standard allows,
// non-interlaced. Refused with a reason: anything that is not a PNG (checked from the content, not the
// name), files over the size limit, images outside the dimension limits, interlaced images (not
// supported yet), unknown critical chunks, and any damage.
#include "sv/virtual/Result.h"
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace sv::virt::png {

struct Limits
{
    std::size_t maxFileBytes = 2 * 1024 * 1024;
    int minSide = 16;
    int maxSide = 1024;
};

struct Image
{
    int width = 0, height = 0;
    int bitDepth = 0;
    int colourType = 0;          // 0 grey, 2 RGB, 3 palette, 4 grey + alpha, 6 RGBA
    int channels = 0;
    std::size_t rowBytes = 0;
    /** The unfiltered scanlines (height x rowBytes, filter bytes removed), in the file's own format. */
    std::vector<std::uint8_t> pixels;
    std::vector<std::uint8_t> palette;   // RGB triples for colour type 3
};

/** Decodes and checks a PNG held in memory. */
Result<Image> decode (std::string_view bytes, const Limits& limits = {});

/** Raw deflate (RFC 1951) of a zlib stream (RFC 1950) into exactly expectedBytes; exposed for tests. */
Result<std::vector<std::uint8_t>> inflateZlib (std::string_view zlib, std::size_t expectedBytes);

/** CRC-32 as used by PNG chunks (ISO 3309), and Adler-32 as used by zlib. */
std::uint32_t crc32 (const std::uint8_t* data, std::size_t size, std::uint32_t crc = 0);
std::uint32_t adler32 (const std::uint8_t* data, std::size_t size);

} // namespace sv::virt::png
