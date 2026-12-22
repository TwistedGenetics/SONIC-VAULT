// PNG and zlib/deflate decoding for icon checks. Written for Sonic Vault from the specifications
// (ISO/IEC 15948 PNG, RFC 1950 zlib, RFC 1951 deflate); no third-party code.
#include "sv/virtual/Png.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace sv::virt::png {

// ---- checksums -------------------------------------------------------------------------------------
std::uint32_t crc32 (const std::uint8_t* data, std::size_t size, std::uint32_t crc)
{
    static const std::array<std::uint32_t, 256> table = []
    {
        std::array<std::uint32_t, 256> t {};
        for (std::uint32_t n = 0; n < 256; ++n)
        {
            std::uint32_t c = n;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[n] = c;
        }
        return t;
    }();
    std::uint32_t c = crc ^ 0xFFFFFFFFu;
    for (std::size_t i = 0; i < size; ++i) c = table[(c ^ data[i]) & 0xFFu] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

std::uint32_t adler32 (const std::uint8_t* data, std::size_t size)
{
    std::uint32_t a = 1, b = 0;
    for (std::size_t i = 0; i < size; ++i) { a = (a + data[i]) % 65521u; b = (b + a) % 65521u; }
    return (b << 16) | a;
}

// ---- inflate ---------------------------------------------------------------------------------------
namespace {
Error damaged (std::string why) { return fail (errc::damaged, std::move (why)); }

class Bits
{
public:
    Bits (const std::uint8_t* p, std::size_t n) : data (p), size (n) {}
    bool get (int k, std::uint32_t& out)
    {
        while (count < k)
        {
            if (pos >= size) return false;
            buffer |= (std::uint32_t) data[pos++] << count;
            count += 8;
        }
        out = k == 0 ? 0 : buffer & ((1u << k) - 1u);
        buffer = k == 32 ? 0 : buffer >> k;
        count -= k;
        return true;
    }
    void alignToByte() { const int drop = count & 7; buffer >>= drop; count -= drop; }
    bool byte (std::uint8_t& out)
    {
        std::uint32_t v;
        if (! get (8, v)) return false;
        out = (std::uint8_t) v;
        return true;
    }
    /** Bytes not yet consumed (after alignToByte the buffered bits are whole bytes). */
    std::size_t remaining() const { return size - pos + (std::size_t) (count / 8); }

private:
    const std::uint8_t* data;
    std::size_t size, pos = 0;
    std::uint32_t buffer = 0;
    int count = 0;
};

// Canonical Huffman code: counts per length and symbols in code order.
struct Code
{
    std::array<std::uint16_t, 16> count {};
    std::vector<std::uint16_t> symbol;
};

bool buildCode (Code& c, const std::uint8_t* lengths, int n)
{
    c.count.fill (0);
    for (int s = 0; s < n; ++s) ++c.count[lengths[s]];
    c.count[0] = 0;
    int left = 1;
    for (int len = 1; len <= 15; ++len)
    {
        left <<= 1;
        left -= c.count[(std::size_t) len];
        if (left < 0) return false;                 // over-subscribed: not a valid code
    }
    std::array<std::uint16_t, 16> offset {};
    for (int len = 1; len < 15; ++len) offset[(std::size_t) len + 1] = (std::uint16_t) (offset[(std::size_t) len] + c.count[(std::size_t) len]);
    c.symbol.assign ((std::size_t) n, 0);
    for (int s = 0; s < n; ++s) if (lengths[s]) c.symbol[offset[lengths[s]]++] = (std::uint16_t) s;
    return true;
}

// The next symbol, or -1 at the end of the input, -2 for a code the table does not contain.
int decodeSymbol (Bits& in, const Code& c)
{
    int code = 0, first = 0, index = 0;
    for (int len = 1; len <= 15; ++len)
    {
        std::uint32_t bit;
        if (! in.get (1, bit)) return -1;
        code |= (int) bit;
        const int count = c.count[(std::size_t) len];
        if (code - first < count) return c.symbol[(std::size_t) (index + code - first)];
        index += count;
        first += count;
        first <<= 1;
        code <<= 1;
    }
    return -2;
}

constexpr std::uint16_t lengthBase[] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
constexpr std::uint8_t lengthExtra[] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
constexpr std::uint16_t distBase[] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073,
                                       4097, 6145, 8193, 12289, 16385, 24577 };
constexpr std::uint8_t distExtra[] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };

Result<void> inflateBlock (Bits& in, const Code& lit, const Code& dist, std::vector<std::uint8_t>& out, std::size_t limit)
{
    while (true)
    {
        const int sym = decodeSymbol (in, lit);
        if (sym == -1) return damaged ("the image data ends in the middle of a block");
        if (sym < 0) return damaged ("the image data contains an invalid code");
        if (sym < 256)
        {
            if (out.size() >= limit) return damaged ("the image data is longer than the image");
            out.push_back ((std::uint8_t) sym);
            continue;
        }
        if (sym == 256) return {};
        const int li = sym - 257;
        if (li >= 29) return damaged ("the image data contains an invalid length code");
        std::uint32_t extra;
        if (! in.get (lengthExtra[li], extra)) return damaged ("the image data ends early");
        const std::size_t length = lengthBase[li] + extra;
        const int ds = decodeSymbol (in, dist);
        if (ds == -1) return damaged ("the image data ends early");
        if (ds < 0 || ds >= 30) return damaged ("the image data contains an invalid distance code");
        if (! in.get (distExtra[ds], extra)) return damaged ("the image data ends early");
        const std::size_t distance = distBase[ds] + extra;
        if (distance > out.size()) return damaged ("the image data refers back before its start");
        if (out.size() + length > limit) return damaged ("the image data is longer than the image");
        const std::size_t from = out.size() - distance;
        for (std::size_t k = 0; k < length; ++k) out.push_back (out[from + k]);   // may overlap: byte by byte
    }
}

// The fixed Huffman codes of RFC 1951 §3.2.6.
const Code& fixedLiteralCode()
{
    static const Code c = []
    {
        std::array<std::uint8_t, 288> l {};
        for (int i = 0; i < 288; ++i) l[(std::size_t) i] = (std::uint8_t) (i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8);
        Code code; buildCode (code, l.data(), 288); return code;
    }();
    return c;
}

const Code& fixedDistanceCode()
{
    static const Code c = []
    {
        std::array<std::uint8_t, 30> l {};
        l.fill (5);
        Code code; buildCode (code, l.data(), 30); return code;
    }();
    return c;
}

// A stored block (BTYPE 0): byte-aligned LEN, its complement NLEN, then LEN bytes.
Result<void> inflateStored (Bits& in, std::vector<std::uint8_t>& out, std::size_t limit)
{
    in.alignToByte();
    std::uint8_t b[4];
    for (auto& x : b)
        if (! in.byte (x)) return damaged ("the image data ends early");
    const unsigned len = (unsigned) b[0] | ((unsigned) b[1] << 8);
    const unsigned nlen = (unsigned) b[2] | ((unsigned) b[3] << 8);
    if (len != (~nlen & 0xFFFFu)) return damaged ("a stored block's length is damaged");
    if (out.size() + len > limit) return damaged ("the image data is longer than the image");
    for (unsigned k = 0; k < len; ++k)
    {
        std::uint8_t x;
        if (! in.byte (x)) return damaged ("the image data ends early");
        out.push_back (x);
    }
    return {};
}

// A dynamic Huffman block (BTYPE 2): HLIT, HDIST, HCLEN, the code-length code, the literal/length and
// distance code lengths (with repeat codes 16, 17 and 18), then the data. One read per statement.
Result<void> inflateDynamic (Bits& in, std::vector<std::uint8_t>& out, std::size_t limit)
{
    std::uint32_t hlit = 0, hdist = 0, hclen = 0;
    if (! in.get (5, hlit)) return damaged ("the image data ends early");
    if (! in.get (5, hdist)) return damaged ("the image data ends early");
    if (! in.get (4, hclen)) return damaged ("the image data ends early");
    hlit += 257;
    hdist += 1;
    hclen += 4;
    if (hlit > 286 || hdist > 30) return damaged ("a compressed block's header is damaged");
    static constexpr std::uint8_t order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
    std::array<std::uint8_t, 19> clLengths {};
    for (std::uint32_t k = 0; k < hclen; ++k)
    {
        std::uint32_t v = 0;
        if (! in.get (3, v)) return damaged ("the image data ends early");
        clLengths[order[k]] = (std::uint8_t) v;
    }
    Code cl;
    if (! buildCode (cl, clLengths.data(), 19)) return damaged ("a compressed block's code table is damaged");
    std::array<std::uint8_t, 316> lengths {};
    std::uint32_t k = 0;
    while (k < hlit + hdist)
    {
        const int sym = decodeSymbol (in, cl);
        if (sym == -1) return damaged ("the image data ends early");
        if (sym < 0) return damaged ("a compressed block's code table is damaged");
        if (sym < 16)
        {
            lengths[k] = (std::uint8_t) sym;
            ++k;
            continue;
        }
        std::uint8_t value = 0;
        std::uint32_t repeat = 0, extra = 0;
        if (sym == 16)
        {
            if (k == 0) return damaged ("a compressed block's code table repeats nothing");
            value = lengths[k - 1];
            if (! in.get (2, extra)) return damaged ("the image data ends early");
            repeat = 3 + extra;
        }
        else if (sym == 17)
        {
            if (! in.get (3, extra)) return damaged ("the image data ends early");
            repeat = 3 + extra;
        }
        else
        {
            if (! in.get (7, extra)) return damaged ("the image data ends early");
            repeat = 11 + extra;
        }
        if (k + repeat > hlit + hdist) return damaged ("a compressed block's code table is too long");
        for (std::uint32_t r = 0; r < repeat; ++r)
        {
            lengths[k] = value;
            ++k;
        }
    }
    if (lengths[256] == 0) return damaged ("a compressed block has no end code");
    Code lit, dist;
    if (! buildCode (lit, lengths.data(), (int) hlit)) return damaged ("a compressed block's literal code is damaged");
    if (! buildCode (dist, lengths.data() + hlit, (int) hdist)) return damaged ("a compressed block's distance code is damaged");
    return inflateBlock (in, lit, dist, out, limit);
}
} // namespace

Result<std::vector<std::uint8_t>> inflateZlib (std::string_view zlib, std::size_t expected)
{
    const auto* p = reinterpret_cast<const std::uint8_t*> (zlib.data());
    if (zlib.size() < 6) return damaged ("the image data is too short");
    const unsigned cmf = p[0], flg = p[1];
    if ((cmf & 0x0F) != 8 || (cmf >> 4) > 7) return damaged ("the image data is not deflate-compressed");
    if (((cmf << 8) | flg) % 31 != 0) return damaged ("the image data's header is damaged");
    if (flg & 0x20) return damaged ("the image data needs a preset dictionary, which PNG does not allow");

    std::vector<std::uint8_t> out;
    out.reserve (expected);
    Bits in (p + 2, zlib.size() - 2);
    bool last = false;
    while (! last)
    {
        // The block header, one field per read: BFINAL (1 bit), then BTYPE (2 bits). With the earlier form
        // (one 3-bit read, then header & 1 and header >> 1), the MSVC build of run 46814131472 sent dynamic
        // blocks to the stored-block branch. Why was not found: that code had no unsequenced reads and no
        // out-of-range shifts. This form leaves nothing to combine; the Windows run decides whether it helps.
        std::uint32_t finalBit = 0, blockType = 0;
        if (! in.get (1, finalBit)) return damaged ("the image data ends early");
        if (! in.get (2, blockType)) return damaged ("the image data ends early");
        last = finalBit == 1;
        Result<void> block;
        switch (blockType)
        {
            case 0: block = inflateStored (in, out, expected); break;
            case 1: block = inflateBlock (in, fixedLiteralCode(), fixedDistanceCode(), out, expected); break;
            case 2: block = inflateDynamic (in, out, expected); break;
            default: return damaged ("the image data uses an invalid block type");
        }
        if (! block) return block.error();
    }
    if (out.size() != expected) return damaged ("the image data ends before the image is complete");
    in.alignToByte();
    std::uint8_t a[4];
    for (auto& x : a) if (! in.byte (x)) return damaged ("the image data's checksum is missing");
    const std::uint32_t want = ((std::uint32_t) a[0] << 24) | ((std::uint32_t) a[1] << 16) | ((std::uint32_t) a[2] << 8) | a[3];
    if (want != adler32 (out.data(), out.size())) return damaged ("the image data fails its checksum");
    if (in.remaining() != 0) return damaged ("there is extra data after the image data");
    return out;
}

// ---- PNG -------------------------------------------------------------------------------------------
namespace {
std::uint32_t be32 (const std::uint8_t* p) { return ((std::uint32_t) p[0] << 24) | ((std::uint32_t) p[1] << 16) | ((std::uint32_t) p[2] << 8) | p[3]; }

std::string whatIsIt (std::string_view b)
{
    auto starts = [&] (std::string_view s) { return b.substr (0, s.size()) == s; };
    if (starts ("\xFF\xD8\xFF")) return "a JPEG image";
    if (starts ("GIF87a") || starts ("GIF89a")) return "a GIF image";
    if (starts ("BM")) return "a BMP image";
    if (starts ("RIFF") && b.size() >= 12 && b.substr (8, 4) == "WEBP") return "a WebP image";
    if (starts (std::string_view ("II*\0", 4)) || starts (std::string_view ("MM\0*", 4))) return "a TIFF image";
    if (b.size() >= 12 && b.substr (4, 4) == "ftyp") return "an HEIC or other ISO media file";
    if (starts ("<") || starts ("\xEF\xBB\xBF<")) return "a text or SVG file";
    if (starts (std::string_view ("\x00\x00\x01\x00", 4))) return "an ICO icon";
    if (starts ("icns")) return "a macOS ICNS icon";
    return "not an image Sonic Vault recognises";
}

std::string mb (std::size_t bytes)
{
    char buf[32];
    std::snprintf (buf, sizeof buf, "%.1f MB", (double) bytes / (1024.0 * 1024.0));
    return buf;
}

int paeth (int a, int b, int c)
{
    const int p = a + b - c;
    const int pa = std::abs (p - a), pb = std::abs (p - b), pc = std::abs (p - c);
    if (pa <= pb && pa <= pc) return a;
    return pb <= pc ? b : c;
}
} // namespace

Result<Image> decode (std::string_view bytes, const Limits& limits)
{
    if (bytes.size() > limits.maxFileBytes)
        return fail (errc::tooLarge, "The file is " + mb (bytes.size()) + "; icons can be up to " + mb (limits.maxFileBytes) + ".");
    static constexpr std::string_view signature ("\x89PNG\r\n\x1A\n", 8);
    if (bytes.substr (0, 8) != signature)
        return fail (errc::notPng, "This is " + whatIsIt (bytes) + ", not a PNG file. Icons must be PNG files.");

    const auto* p = reinterpret_cast<const std::uint8_t*> (bytes.data());
    const std::size_t n = bytes.size();
    std::size_t pos = 8;
    Image img;
    bool haveHeader = false, havePalette = false, haveTransparency = false, inData = false, dataDone = false, haveEnd = false;
    int chunks = 0;
    std::string compressed;
    while (pos < n)
    {
        if (n - pos < 12) return damaged ("The PNG is damaged: it ends in the middle of a chunk.");
        if (++chunks > 100000) return damaged ("The PNG is damaged: it has too many chunks.");
        const std::uint32_t len = be32 (p + pos);
        if (len > 0x7FFFFFFFu || len > n - pos - 12) return damaged ("The PNG is damaged: a chunk is longer than the file.");
        const std::uint8_t* type = p + pos + 4;
        for (int k = 0; k < 4; ++k)
            if (! ((type[k] >= 'A' && type[k] <= 'Z') || (type[k] >= 'a' && type[k] <= 'z'))) return damaged ("The PNG is damaged: a chunk has an invalid name.");
        const std::string name (reinterpret_cast<const char*> (type), 4);
        const std::uint8_t* data = p + pos + 8;
        if (crc32 (type, 4 + len) != be32 (data + len)) return damaged ("The PNG is damaged: the " + name + " chunk fails its checksum.");
        pos += 12 + len;
        if (haveEnd) return damaged ("The PNG is damaged: there is data after its end.");
        if (! haveHeader && name != "IHDR") return damaged ("The PNG is damaged: it does not start with its header.");
        if (inData && name != "IDAT") { inData = false; dataDone = true; }

        if (name == "IHDR")
        {
            if (haveHeader) return damaged ("The PNG is damaged: it has two headers.");
            if (len != 13) return damaged ("The PNG is damaged: its header has the wrong length.");
            haveHeader = true;
            const std::uint32_t w = be32 (data), h = be32 (data + 4);
            img.bitDepth = data[8];
            img.colourType = data[9];
            if (w == 0 || h == 0 || w > 0x7FFFFFFFu || h > 0x7FFFFFFFu) return damaged ("The PNG is damaged: its size is invalid.");
            const int d = img.bitDepth;
            bool combo = false;
            switch (img.colourType)
            {
                case 0: combo = d == 1 || d == 2 || d == 4 || d == 8 || d == 16; img.channels = 1; break;
                case 2: combo = d == 8 || d == 16; img.channels = 3; break;
                case 3: combo = d == 1 || d == 2 || d == 4 || d == 8; img.channels = 1; break;
                case 4: combo = d == 8 || d == 16; img.channels = 2; break;
                case 6: combo = d == 8 || d == 16; img.channels = 4; break;
                default: break;
            }
            if (! combo) return damaged ("The PNG is damaged: colour type " + std::to_string (img.colourType) + " with bit depth " + std::to_string (d) + " is not valid.");
            if (data[10] != 0 || data[11] != 0) return damaged ("The PNG is damaged: it names an unknown compression or filter method.");
            if (data[12] > 1) return damaged ("The PNG is damaged: it names an unknown interlace method.");
            if (data[12] == 1) return fail (errc::unsupported, "This PNG is interlaced, which icons do not support yet. Save it again without interlacing.");
            const std::string size = std::to_string (w) + " × " + std::to_string (h) + " px";
            if ((int) std::min<std::uint32_t> (w, 1u << 30) > limits.maxSide || (int) std::min<std::uint32_t> (h, 1u << 30) > limits.maxSide)
                return fail (errc::tooLarge, "The image is " + size + "; icons can be up to " + std::to_string (limits.maxSide) + " × " + std::to_string (limits.maxSide) + " px.");
            if ((int) w < limits.minSide || (int) h < limits.minSide)
                return fail (errc::tooSmall, "The image is " + size + "; icons need at least " + std::to_string (limits.minSide) + " × " + std::to_string (limits.minSide) + " px.");
            img.width = (int) w;
            img.height = (int) h;
            img.rowBytes = ((std::size_t) img.width * (std::size_t) img.channels * (std::size_t) img.bitDepth + 7) / 8;
        }
        else if (name == "PLTE")
        {
            if (havePalette) return damaged ("The PNG is damaged: it has two palettes.");
            if (dataDone || inData) return damaged ("The PNG is damaged: its palette comes after the image data.");
            if (img.colourType == 0 || img.colourType == 4) return damaged ("The PNG is damaged: a greyscale image has a palette.");
            if (len == 0 || len % 3 != 0 || len / 3 > 256) return damaged ("The PNG is damaged: its palette has an invalid length.");
            if (img.colourType == 3 && (int) (len / 3) > (1 << img.bitDepth)) return damaged ("The PNG is damaged: its palette is larger than its bit depth allows.");
            havePalette = true;
            img.palette.assign (data, data + len);
        }
        else if (name == "IDAT")
        {
            if (dataDone) return damaged ("The PNG is damaged: its image data is split by other chunks.");
            if (img.colourType == 3 && ! havePalette) return damaged ("The PNG is damaged: a palette image has no palette.");
            inData = true;
            compressed.append (reinterpret_cast<const char*> (data), len);
        }
        else if (name == "tRNS")
        {
            if (haveTransparency) return damaged ("The PNG is damaged: it has two transparency chunks.");
            if (dataDone || inData) return damaged ("The PNG is damaged: its transparency comes after the image data.");
            haveTransparency = true;
            if (img.colourType == 3)
            {
                if (! havePalette) return damaged ("The PNG is damaged: its transparency comes before its palette.");
                if (len == 0 || len > img.palette.size() / 3) return damaged ("The PNG is damaged: its transparency has more entries than its palette.");
                img.transparency.assign (data, data + len);
            }
            else if (img.colourType == 0 || img.colourType == 2)
            {
                if (len != (img.colourType == 0 ? 2u : 6u)) return damaged ("The PNG is damaged: its transparency chunk has the wrong length.");
                img.transparency.assign (data, data + len);
            }
            // Types 4 and 6 have an alpha channel; a tRNS chunk there is not allowed and is ignored.
        }
        else if (name == "IEND")
        {
            if (len != 0) return damaged ("The PNG is damaged: its end marker has data.");
            haveEnd = true;
        }
        else if (! (type[0] & 0x20))
            return fail (errc::unsupported, "This PNG needs a feature (the " + name + " chunk) that icons do not support.");
        // Other ancillary chunks (text, colour profiles, transparency...) are checked by CRC and ignored.
    }
    if (! haveEnd) return damaged ("The PNG is damaged: it has no end marker, so it may be incomplete.");
    if (compressed.empty()) return damaged ("The PNG is damaged: it has no image data.");

    const std::size_t stride = img.rowBytes + 1;
    auto raw = inflateZlib (compressed, stride * (std::size_t) img.height);
    if (! raw) return damaged ("The PNG is damaged: " + raw.error().message + ".");

    // Undo the per-row filters (PNG filter method 0).
    const std::size_t bpp = std::max<std::size_t> (1, (std::size_t) img.channels * (std::size_t) img.bitDepth / 8);
    img.pixels.assign (img.rowBytes * (std::size_t) img.height, 0);
    const std::vector<std::uint8_t> zeros (img.rowBytes, 0);
    for (int y = 0; y < img.height; ++y)
    {
        const std::uint8_t* src = raw->data() + (std::size_t) y * stride;
        const int filter = src[0];
        ++src;
        std::uint8_t* row = img.pixels.data() + (std::size_t) y * img.rowBytes;
        const std::uint8_t* up = y ? row - img.rowBytes : zeros.data();
        for (std::size_t x = 0; x < img.rowBytes; ++x)
        {
            const int a = x >= bpp ? row[x - bpp] : 0, b = up[x], c = x >= bpp ? up[x - bpp] : 0;
            int v = src[x];
            switch (filter)
            {
                case 0: break;
                case 1: v += a; break;
                case 2: v += b; break;
                case 3: v += (a + b) / 2; break;
                case 4: v += paeth (a, b, c); break;
                default: return damaged ("The PNG is damaged: row " + std::to_string (y + 1) + " uses an unknown filter.");
            }
            row[x] = (std::uint8_t) v;
        }
    }
    if (img.colourType == 3)
    {
        const int entries = (int) img.palette.size() / 3;
        const int perByte = 8 / img.bitDepth;
        for (int y = 0; y < img.height; ++y)
            for (int x = 0; x < img.width; ++x)
            {
                const std::uint8_t byte = img.pixels[(std::size_t) y * img.rowBytes + (std::size_t) (x / perByte)];
                const int shift = 8 - img.bitDepth * (1 + x % perByte);
                const int index = (byte >> shift) & ((1 << img.bitDepth) - 1);
                if (index >= entries) return damaged ("The PNG is damaged: a pixel uses colour " + std::to_string (index) + ", which its palette does not have.");
            }
    }
    return img;
}

// ---- canonical RGBA 8-bit re-encoding ----------------------------------------------------------------
std::vector<std::uint8_t> toRgba8 (const Image& img)
{
    const std::size_t w = (std::size_t) img.width, h = (std::size_t) img.height;
    std::vector<std::uint8_t> out (w * h * 4, 0);
    const int d = img.bitDepth;
    const unsigned maxSample = d == 16 ? 65535u : (1u << d) - 1u;
    auto to8 = [&] (unsigned v) -> std::uint8_t
    {
        if (d == 8) return (std::uint8_t) v;
        if (d == 16) return (std::uint8_t) ((v * 255u + 32767u) / 65535u);
        return (std::uint8_t) (v * 255u / maxSample);
    };
    // The k-th sample of a row (samples of 1, 2, 4, 8 or 16 bits, most significant first).
    auto sample = [&] (const std::uint8_t* row, std::size_t k) -> unsigned
    {
        if (d == 8) return row[k];
        if (d == 16) return ((unsigned) row[2 * k] << 8) | row[2 * k + 1];
        const std::size_t bit = k * (std::size_t) d;
        return (row[bit / 8] >> (8 - d - (int) (bit % 8))) & maxSample;
    };
    const auto& t = img.transparency;
    for (std::size_t y = 0; y < h; ++y)
    {
        const std::uint8_t* row = img.pixels.data() + y * img.rowBytes;
        std::uint8_t* o = out.data() + y * w * 4;
        for (std::size_t x = 0; x < w; ++x, o += 4)
        {
            switch (img.colourType)
            {
                case 0:
                {
                    const unsigned g = sample (row, x);
                    o[0] = o[1] = o[2] = to8 (g);
                    o[3] = (t.size() == 2 && g == (((unsigned) t[0] << 8) | t[1])) ? 0 : 255;
                    break;
                }
                case 2:
                {
                    const unsigned r = sample (row, 3 * x), g = sample (row, 3 * x + 1), b = sample (row, 3 * x + 2);
                    o[0] = to8 (r); o[1] = to8 (g); o[2] = to8 (b);
                    o[3] = (t.size() == 6 && r == (((unsigned) t[0] << 8) | t[1]) && g == (((unsigned) t[2] << 8) | t[3]) && b == (((unsigned) t[4] << 8) | t[5])) ? 0 : 255;
                    break;
                }
                case 3:
                {
                    const unsigned i = sample (row, x);         // the decoder checked every index against the palette
                    o[0] = img.palette[3 * i]; o[1] = img.palette[3 * i + 1]; o[2] = img.palette[3 * i + 2];
                    o[3] = i < t.size() ? t[i] : 255;
                    break;
                }
                case 4:
                    o[0] = o[1] = o[2] = to8 (sample (row, 2 * x));
                    o[3] = to8 (sample (row, 2 * x + 1));
                    break;
                default:
                    for (int c = 0; c < 4; ++c) o[c] = to8 (sample (row, 4 * x + (std::size_t) c));
                    break;
            }
        }
    }
    return out;
}

namespace {
// Bits are written least significant first (RFC 1951 §3.1.1); Huffman codes most significant first.
class BitWriter
{
public:
    void put (std::uint32_t bits, int n)
    {
        acc |= (std::uint64_t) bits << count;
        count += n;
        while (count >= 8)
        {
            out.push_back ((char) (acc & 0xFFu));
            acc >>= 8;
            count -= 8;
        }
    }
    void putCode (std::uint32_t code, int length)
    {
        std::uint32_t reversed = 0;
        for (int i = 0; i < length; ++i) reversed |= ((code >> i) & 1u) << (length - 1 - i);
        put (reversed, length);
    }
    std::string finish()
    {
        if (count > 0) out.push_back ((char) (acc & 0xFFu));
        acc = 0;
        count = 0;
        return std::move (out);
    }

private:
    std::string out;
    std::uint64_t acc = 0;
    int count = 0;
};

// The fixed literal/length code of RFC 1951 §3.2.6.
void putFixedSymbol (BitWriter& w, int sym)
{
    if (sym < 144) w.putCode (0x30u + (std::uint32_t) sym, 8);
    else if (sym < 256) w.putCode (0x190u + (std::uint32_t) (sym - 144), 9);
    else if (sym < 280) w.putCode ((std::uint32_t) (sym - 256), 7);
    else w.putCode (0xC0u + (std::uint32_t) (sym - 280), 8);
}

void putMatch (BitWriter& w, int length, int distance)
{
    int li = 28;
    while (lengthBase[li] > length) --li;
    putFixedSymbol (w, 257 + li);
    if (lengthExtra[li] != 0) w.put ((std::uint32_t) (length - lengthBase[li]), lengthExtra[li]);
    int di = 29;
    while (distBase[di] > distance) --di;
    w.putCode ((std::uint32_t) di, 5);
    if (distExtra[di] != 0) w.put ((std::uint32_t) (distance - distBase[di]), distExtra[di]);
}

// One final fixed-Huffman block: greedy LZ77 over a 32 KiB window, hash chains of at most 64 candidates.
std::string deflateFixed (const std::vector<std::uint8_t>& data)
{
    constexpr std::size_t window = 32768;
    constexpr int hashBits = 15, maxChain = 64, minMatch = 3, maxMatch = 258;
    const std::size_t n = data.size();
    std::vector<std::int64_t> head ((std::size_t) 1 << hashBits, -1), prev (window, -1);
    auto hashAt = [&] (std::size_t p) -> std::size_t
    {
        return ((std::size_t) data[p] << 10 ^ (std::size_t) data[p + 1] << 5 ^ data[p + 2]) & (((std::size_t) 1 << hashBits) - 1);
    };
    auto insert = [&] (std::size_t p)
    {
        if (p + 2 >= n) return;
        const std::size_t h = hashAt (p);
        prev[p & (window - 1)] = head[h];
        head[h] = (std::int64_t) p;
    };
    BitWriter w;
    w.put (1, 1);                                 // BFINAL
    w.put (1, 2);                                 // BTYPE 01: fixed Huffman codes
    std::size_t i = 0;
    while (i < n)
    {
        int bestLength = 0;
        std::size_t bestDistance = 0;
        if (i + minMatch <= n)
        {
            const std::size_t limit = std::min<std::size_t> (maxMatch, n - i);
            std::int64_t candidate = head[hashAt (i)];
            for (int chain = 0; candidate >= 0 && chain < maxChain; ++chain)
            {
                const std::size_t c = (std::size_t) candidate;
                if (i - c > window) break;
                std::size_t length = 0;
                while (length < limit && data[c + length] == data[i + length]) ++length;
                if ((int) length > bestLength)
                {
                    bestLength = (int) length;
                    bestDistance = i - c;
                    if (length == limit) break;
                }
                candidate = prev[c & (window - 1)];
            }
        }
        if (bestLength >= minMatch)
        {
            putMatch (w, bestLength, (int) bestDistance);
            for (int k = 0; k < bestLength; ++k) insert (i + (std::size_t) k);
            i += (std::size_t) bestLength;
        }
        else
        {
            putFixedSymbol (w, data[i]);
            insert (i);
            ++i;
        }
    }
    putFixedSymbol (w, 256);
    return w.finish();
}

void appendChunk (std::string& out, const char* type, const std::string& data)
{
    auto put32 = [&] (std::uint32_t v) { for (int k = 3; k >= 0; --k) out.push_back ((char) ((v >> (8 * k)) & 0xFFu)); };
    put32 ((std::uint32_t) data.size());
    std::string body (type, 4);
    body += data;
    out += body;
    put32 (crc32 (reinterpret_cast<const std::uint8_t*> (body.data()), body.size()));
}
} // namespace

std::string encodeRgba8 (int width, int height, const std::vector<std::uint8_t>& rgba)
{
    const std::size_t w = (std::size_t) width, h = (std::size_t) height, stride = w * 4;
    // Filter each row with the filter (0 to 4) whose output has the smallest sum of absolute values
    // (bytes read as signed), the first such filter on a tie.
    std::vector<std::uint8_t> filtered;
    filtered.reserve (h * (stride + 1));
    std::vector<std::uint8_t> candidate (stride), best (stride);
    const std::vector<std::uint8_t> zeros (stride, 0);
    for (std::size_t y = 0; y < h; ++y)
    {
        const std::uint8_t* row = rgba.data() + y * stride;
        const std::uint8_t* up = y ? row - stride : zeros.data();
        std::uint64_t bestSum = ~(std::uint64_t) 0;
        int bestFilter = 0;
        for (int f = 0; f <= 4; ++f)
        {
            std::uint64_t sum = 0;
            for (std::size_t x = 0; x < stride; ++x)
            {
                const int a = x >= 4 ? row[x - 4] : 0, b = up[x], c = x >= 4 ? up[x - 4] : 0;
                int predictor = 0;
                switch (f)
                {
                    case 1: predictor = a; break;
                    case 2: predictor = b; break;
                    case 3: predictor = (a + b) / 2; break;
                    case 4: predictor = paeth (a, b, c); break;
                    default: break;
                }
                const auto v = (std::uint8_t) (row[x] - predictor);
                candidate[x] = v;
                sum += (std::uint64_t) std::abs ((int) (std::int8_t) v);
            }
            if (sum < bestSum)
            {
                bestSum = sum;
                bestFilter = f;
                best.swap (candidate);
            }
        }
        filtered.push_back ((std::uint8_t) bestFilter);
        filtered.insert (filtered.end(), best.begin(), best.end());
    }
    std::string zlib ("\x78\x01", 2);
    zlib += deflateFixed (filtered);
    const std::uint32_t adler = adler32 (filtered.data(), filtered.size());
    for (int k = 3; k >= 0; --k) zlib.push_back ((char) ((adler >> (8 * k)) & 0xFFu));

    std::string out ("\x89PNG\r\n\x1A\n", 8);
    std::string ihdr;
    for (std::uint32_t v : { (std::uint32_t) width, (std::uint32_t) height })
        for (int k = 3; k >= 0; --k) ihdr.push_back ((char) ((v >> (8 * k)) & 0xFFu));
    ihdr += std::string ("\x08\x06\x00\x00\x00", 5);   // 8-bit RGBA, deflate, filter method 0, not interlaced
    appendChunk (out, "IHDR", ihdr);
    appendChunk (out, "IDAT", zlib);
    appendChunk (out, "IEND", std::string());
    return out;
}

Result<Canonical> canonicalise (std::string_view bytes, const Limits& limits)
{
    auto img = decode (bytes, limits);
    if (! img) return img.error();
    const auto rgba = toRgba8 (*img);
    Canonical c;
    c.width = img->width;
    c.height = img->height;
    c.png = encodeRgba8 (img->width, img->height, rgba);
    if (c.png.size() > limits.maxFileBytes)
        return fail (errc::tooLarge, "Saved as Sonic Vault stores icons (8-bit RGBA), this image takes " + mb (c.png.size()) + "; icons can be up to " + mb (limits.maxFileBytes) + ".");
    Limits readBack = limits;
    auto back = decode (c.png, readBack);
    if (! back || toRgba8 (*back) != rgba)
        return fail (errc::damaged, "The icon could not be stored: its re-encoded copy did not read back the same.");
    return c;
}

// ---- screen 09: how a refusal reads ----------------------------------------------------------------
namespace {
/** The limit as screen 09 writes it: "up to 2 MB", not "up to 2.0 MB". */
std::string wholeLimit (std::string s)
{
    const auto at = s.find ("up to ");
    if (at == std::string::npos) return s;
    if (const auto zero = s.find (".0 MB", at); zero != std::string::npos && s.find_first_not_of ("0123456789", at + 6) == zero) s.erase (zero, 2);
    return s;
}
}

Refusal refusalForFileSize (const std::string& fileName, std::size_t bytes, const Limits& limits)
{
    return { "File too big", wholeLimit (fileName + " is " + mb (bytes) + ". Icons can be up to " + mb (limits.maxFileBytes) + ".") };
}

Refusal refusal (const std::string& fileName, const Error& error, bool jpeg)
{
    const auto& m = error.message;
    auto startsWith = [&] (const char* p) { return m.rfind (p, 0) == 0; };
    // "The image is 3000 x 3000 px; icons can be up to ..." becomes "<file> is 3000 x 3000 px. Icons can be up to ...".
    auto measured = [&] (const char* prefix) -> std::string
    {
        std::string rest = m.substr (std::string (prefix).size());
        if (const auto semi = rest.find ("; icons"); semi != std::string::npos) rest.replace (semi, 7, ". Icons");
        return fileName + " is " + rest;
    };
    if (error.code == errc::notPng)
        return { "Not a PNG file", fileName + (jpeg ? " is a JPEG image." : " is not a PNG image.") + " Icons must be PNG files: export it as PNG and try again." };
    if (error.code == errc::tooSmall && startsWith ("The image is "))
        return { "Image too small", measured ("The image is ") };
    if (error.code == errc::tooLarge && startsWith ("The image is "))
        return { "Image too large", measured ("The image is ") };
    if (error.code == errc::tooLarge && startsWith ("The file is "))
        return { "File too big", wholeLimit (measured ("The file is ")) };
    if (error.code == errc::damaged)
    {
        // "<file>: the image data fails its checksum, so it may be incomplete."
        std::string why = m;
        const std::string lead = "The PNG is damaged: ";
        if (why.rfind (lead, 0) == 0) why.erase (0, lead.size());
        while (! why.empty() && (why.back() == '.' || why.back() == ' ')) why.pop_back();
        if (why.size() > 1 && why[0] >= 'A' && why[0] <= 'Z' && ! (why[1] >= 'A' && why[1] <= 'Z')) why[0] = (char) (why[0] - 'A' + 'a');
        return { "The PNG is damaged", fileName + ": " + why + ", so it may be incomplete." };
    }
    if (m.find ("nterlac") != std::string::npos)
        return { "Interlaced PNG", fileName + " is interlaced, which icons don\xE2\x80\x99t support yet. Save it again without interlacing." };
    return { error.code == errc::tooSmall ? "Image too small" : error.code == errc::tooLarge ? "Image too large" : "This PNG cannot be used", fileName + ": " + m };
}

} // namespace sv::virt::png
