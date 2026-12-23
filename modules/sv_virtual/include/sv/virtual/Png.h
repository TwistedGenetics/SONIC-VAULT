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
    /** The tRNS chunk's data when present: one alpha byte per palette entry (type 3, may be shorter than
        the palette), or the transparent grey (type 0, 2 bytes) or RGB colour (type 2, 6 bytes) as 16-bit
        big-endian samples. Ignored for types 4 and 6, which carry alpha themselves. */
    std::vector<std::uint8_t> transparency;
};

/** Decodes and checks a PNG held in memory. */
Result<Image> decode (std::string_view bytes, const Limits& limits = {});

/** The image as 8-bit RGBA, width x height x 4 bytes, rows top to bottom. Grey and colour samples of
    fewer than 8 bits are scaled (v x 255 / (2^bits - 1)); 16-bit samples are rounded to 8 bits
    ((v x 255 + 32767) / 65535). Alpha comes from the image's alpha channel, from tRNS (palette alpha,
    or 0 for the transparent grey or colour, compared on the original samples), or is 255. */
std::vector<std::uint8_t> toRgba8 (const Image& image);

/** Sonic Vault's canonical PNG of 8-bit RGBA pixels (rgba.size() == width x height x 4): the signature,
    IHDR (8-bit RGBA, not interlaced), one IDAT and IEND, nothing else; each row filtered with the
    filter whose output has the smallest sum of absolute values; one fixed-Huffman deflate block with
    LZ77 matches; zlib header 78 01. The same pixels always give the same bytes. */
std::string encodeRgba8 (int width, int height, const std::vector<std::uint8_t>& rgba);

struct Canonical
{
    std::string png;            // the canonical file, what Sonic Vault stores
    int width = 0, height = 0;
};

/** Checks a PNG (decode, with limits) and re-encodes it canonically (Review 02, E-115): stored icons are
    always Sonic Vault's own re-encoding, never the user's bytes. The result is decoded again and must
    give the same RGBA pixels. Refused as too_large when the canonical file is larger than
    limits.maxFileBytes. Canonicalising a canonical file gives the same bytes. */
Result<Canonical> canonicalise (std::string_view bytes, const Limits& limits = {});

/** What a person may choose as an icon (D-59): larger than an icon is stored, and interlaced as well. */
inline constexpr Limits importLimits { 20 * 1024 * 1024, 16, 8192 };
/** Any PNG within `accepted` as an icon within `stored`: the canonical file of the same pixels when it fits (the same bytes as
    canonicalise gives), else of the image made smaller, with its proportions and transparency, to at most stored.maxSide on
    its longer side, and smaller still when the file would be larger than stored.maxFileBytes. Reads the image row by row: the
    memory it takes depends on `stored` and on the file's size, never on the size of the image, and is known before anything is
    inflated (about 80 MB with these limits). Refuses what decode refuses, except interlaced files, and an image so narrow that
    its short side would be less than stored.minSide. */
Result<Canonical> iconFrom (std::string_view bytes, const Limits& accepted = importLimits, const Limits& stored = {});

/** Raw deflate (RFC 1951) of a zlib stream (RFC 1950) into exactly expectedBytes; exposed for tests. */
Result<std::vector<std::uint8_t>> inflateZlib (std::string_view zlib, std::size_t expectedBytes);

/** How a refused icon file is explained to the person (screen 09's refusal cards): the card's title and
    its sentence, which starts with the file's name. `error` is what canonicalise or decode returned;
    `jpeg` says the content starts as a JPEG does. The measured sizes and the kind of damage come from
    the error's own message. */
struct Refusal
{
    std::string title, reason;
};
Refusal refusal (const std::string& fileName, const Error& error, bool jpeg = false);
/** The same for a file over `limits.maxFileBytes`, which is refused before it is read. */
Refusal refusalForFileSize (const std::string& fileName, std::size_t bytes, const Limits& limits = {});

/** CRC-32 as used by PNG chunks (ISO 3309), and Adler-32 as used by zlib. */
std::uint32_t crc32 (const std::uint8_t* data, std::size_t size, std::uint32_t crc = 0);
std::uint32_t adler32 (const std::uint8_t* data, std::size_t size);

} // namespace sv::virt::png
