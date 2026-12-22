#include <catch2/catch_test_macros.hpp>
#include "OrgSupport.h"
#include "sv/virtual/Png.h"
#include "sv/virtual/Icons.h"
#include "sv/library/Library.h"
#include "sv/core/Json.h"
#include <random>

using namespace sv::virt;
namespace fs = std::filesystem;

namespace {
fs::path fixtureDir() { return svtest::sourceDir() / "tests" / "streams" / "organisation" / "fixtures" / "png"; }
std::string fixture (const std::string& name) { return orgtest::readText (fixtureDir() / name); }

std::uint32_t be32 (const std::string& s, std::size_t at)
{
    return ((std::uint32_t) (unsigned char) s[at] << 24) | ((std::uint32_t) (unsigned char) s[at + 1] << 16) | ((std::uint32_t) (unsigned char) s[at + 2] << 8) | (unsigned char) s[at + 3];
}
void put32 (std::string& s, std::size_t at, std::uint32_t v) { for (int k = 0; k < 4; ++k) s[at + (std::size_t) k] = (char) ((v >> (24 - 8 * k)) & 0xFF); }

// Rewrites every chunk's CRC so that a deliberate change reaches the decoder's later checks.
void fixCrcs (std::string& s)
{
    std::size_t pos = 8;
    while (pos + 12 <= s.size())
    {
        const auto len = be32 (s, pos);
        if (len > s.size() - pos - 12) break;
        put32 (s, pos + 8 + len, png::crc32 (reinterpret_cast<const std::uint8_t*> (s.data() + pos + 4), 4 + len));
        pos += 12 + len;
    }
}

std::size_t findChunk (const std::string& s, const char* type)
{
    std::size_t pos = 8;
    while (pos + 12 <= s.size())
    {
        if (s.compare (pos + 4, 4, type) == 0) return pos;
        pos += 12 + be32 (s, pos);
    }
    return std::string::npos;
}
// The type of the first deflate block in the image data (0 stored, 1 fixed Huffman, 2 dynamic Huffman),
// read independently of the decoder; -1 if there is none.
int firstBlockType (const std::string& s)
{
    const auto at = findChunk (s, "IDAT");
    if (at == std::string::npos || be32 (s, at) < 3) return -1;
    return ((unsigned char) s[at + 8 + 2] >> 1) & 3;
}

// LF -> CRLF for every LF not already after a CR (git's autocrlf on checkout), and CRLF -> LF (reading a
// file in text mode on Windows).
std::string toCrlf (const std::string& s)
{
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) { if (s[i] == '\n' && (i == 0 || s[i - 1] != '\r')) out += '\r'; out += s[i]; }
    return out;
}
std::string toLf (const std::string& s)
{
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) if (! (s[i] == '\r' && i + 1 < s.size() && s[i + 1] == '\n')) out += s[i];
    return out;
}
} // namespace

TEST_CASE ("PNG: checksums match their published check values", "[organisation][png]")
{
    const std::string a = "123456789", b = "Wikipedia";
    CHECK (png::crc32 (reinterpret_cast<const std::uint8_t*> (a.data()), a.size()) == 0xCBF43926u);
    CHECK (png::adler32 (reinterpret_cast<const std::uint8_t*> (b.data()), b.size()) == 0x11E60398u);
}

TEST_CASE ("PNG: the fixtures arrive byte for byte as committed, on every platform", "[organisation][png]")
{
    // SHA-256 of each file as committed (sha256sum, 2 December 2026). Git treats these files as binary (each
    // holds NUL bytes), so a checkout must not change them; this says so directly if one ever does.
    const std::pair<const char*, const char*> files[] = {
        { "grey1-dynamic.png", "d9b793de202ef50198d2d20143ae20f79b40619485a926cd16d7ec8c5f1e30d3" },
        { "grey8-huffman-avg.png", "45ef170cc79d0a735c9c022c9ea4e1bf37c649493f4e64a222ca6dee993c6fbc" },
        { "greyalpha16-dynamic.png", "0029d502e705177c4f7c63bf87b3db63ae917a9c2a3c853a508eed452961b1fd" },
        { "interlaced.png", "3db3250e943d2aa72e7ae928f014acfbe25997af11b8a5570a167abca11131bb" },
        { "palette-index-out-of-range.png", "d4d9e1bac71f76ad53770e3eb784b1fb102ed2c613fa34fe9bdca73cda62bc76" },
        { "palette4-dynamic.png", "c9c9dc74764446b6acc5a347b6190cdb16d187f59e3731aece65ea30aa509cd2" },
        { "rgb16-rle-up.png", "e3dd6f55edc69fca4f637dc61f3f9113a81f483e50ac90697d7da9ac795fcafa" },
        { "rgb8-stored-sub.png", "5bfe02d45e97225de477920ad0b33bbbe0a19cfaeb43cba5eb81b5a32a240ba6" },
        { "rgba8-dynamic-allfilters.png", "c5ad050819f79a9d781c287f9260bc079b965c73af060e6e6fbc2e2b8c0b44bf" },
        { "rgba8-fixed-paeth.png", "78feddc6955724443f6248568fc9ab0fe6e5dcba6dc4230867b0ffdc1183e27e" },
        { "rgba8-large-400.png", "91238df0e7f485f3863c166eeaa354d911263fc71a20904be8ecacf9dcaa8118" },
        { "rgba8-split-idat-text.png", "89c8825907f450a4d8ec45b4d6063c6a0d4848117a7a056b103a88a83fc2eaa4" },
        { "unknown-critical-chunk.png", "4890c1e14ecc18c27668c093b901ff772eba9937da31ec932d6ab60d3c4d2ecd" },
    };
    for (auto& [name, sha] : files)
    {
        INFO (name);
        CHECK (sv::sha256Hex (fixture (name)) == sha);
    }
}

TEST_CASE ("PNG: a file whose line endings were converted (text checkout or text-mode read) is refused at the signature", "[organisation][png]")
{
    // The PNG signature holds CR LF and a lone LF so that exactly this is caught: either conversion changes
    // the first 8 bytes, so the decoder refuses the file as not a PNG before reading any chunk. A converted
    // file is therefore never reported as "damaged".
    for (auto name : { "grey8-huffman-avg.png", "rgba8-dynamic-allfilters.png", "rgba8-fixed-paeth.png", "palette4-dynamic.png" })
    {
        INFO (name);
        const auto bytes = fixture (name);
        {
            auto original = png::decode (bytes);      // a CHECK, so the conversions below are reported even if this fails
            INFO ("original: " << orgtest::why (original));
            CHECK (original.ok());
        }
        for (const auto& converted : { toCrlf (bytes), toLf (bytes) })
        {
            REQUIRE (converted != bytes);
            auto r = png::decode (converted);
            INFO ("result: " << orgtest::why (r));
            REQUIRE_FALSE (r.ok());
            CHECK (r.error().code == errc::notPng);
        }
    }
}

TEST_CASE ("Inflate: every block type is recognised, final or not, in one stream (dynamic, stored, fixed, stored, final stored)", "[organisation][png][inflate]")
{
    // From fixtures/make_zlib_multiblock.py (Python zlib 1.3, an independent encoder). Block headers in order,
    // as (BFINAL, BTYPE): (0,2) (0,0) (0,1) (0,0) (1,0). On Windows (run 46814131472) a dynamic block header
    // was taken for a stored one ("a stored block's length is damaged"); this stream starts with one that is
    // not final, followed by every other type. Kept as hex text so no checkout can change it.
    const std::string hex =
        "789cecd3316ec3301044d1abccd54879e0c85a53c01214e0dba7f016bf519732ed6fe635d33ceda7ae9c433fe7ebe188"
        "f64d7b5bcab3527366cc4a6b0df95d69ebdd675492a6f751a96b938f4a4a5f312aa5949fa3d277ba123549cd458da979"
        "51d3a831358b9a4e8da81135498da8496a26350f6a163549cda0a65333a9d9a83135a26652636a4c8da8496a74ab3135"
        "a2e6a226a919d4989aa026a9096a4ccd49cd4e8da9096a3ed4889a273571ab99d4bc6f35839a839a41cdd1fe6ff63737"
        "fb050000ffff6290b78bad91b68aac94300f2b15310e2a1234f0cfe3d5f1cee6d2f448675375496156724ca897b3052b"
        "aa1037032b2a14d0072bcae2d4002b4a6652042b8aa996022b0a2d11062bf2cbe5012b724f63052b7288af032bb28c28"
        "072b320a2c002bd2f6ca042b52714e022b92b589062b12330d012be2d7f3052be25077032b6254b0072baa92b4002b2a"
        "1632042bcae1d6022b4a6551062b8aab95012b0a2f13052b0ac8e7032bf2cc60072b724a64002bb28eaa042b32092e02"
        "2bd2f5c9062b52734d012b92b78b052b92300f032b1234f0072be2d2f4002b625672042baa91b68a8206643034207da0"
        "01e90a0d483b68409a4303d2001a909ad08004000000ffff0160009fff73746f726564207461696c2073746f72656420"
        "7461696c2073746f726564207461696c2073746f726564207461696c2073746f726564207461696c2073746f72656420"
        "7461696c2073746f726564207461696c2073746f726564207461696c20c5b644e1";
    std::string stream;
    for (std::size_t i = 0; i + 1 < hex.size(); i += 2) stream += (char) std::stoi (hex.substr (i, 2), nullptr, 16);
    REQUIRE (stream.size() == 561);

    auto r = png::inflateZlib (stream, 1696);
    INFO ("result: " << orgtest::why (r));
    REQUIRE (r.ok());
    CHECK (r->size() == 1696);
    CHECK (sv::sha256Hex (std::string_view (reinterpret_cast<const char*> (r->data()), r->size())) == "9deed09af7c581f1ac62456340d61b25973d021cc105703de6be64e01c4341fc");

    // The same first header with BTYPE 3 (reserved) is refused as such.
    std::string reserved = stream;
    reserved[2] = (char) ((unsigned char) reserved[2] | 0x06);
    auto bad = png::inflateZlib (reserved, 1696);
    REQUIRE_FALSE (bad.ok());
    CHECK (bad.error().message == "the image data uses an invalid block type");
}

TEST_CASE ("PNG: every fixture decodes to the pixels an independent encoder wrote", "[organisation][png]")
{
    const auto expected = sv::json::parse (fixture ("expected.json"));
    REQUIRE (expected);
    int decoded = 0, refused = 0;
    for (auto& [name, e] : expected->members())
    {
        INFO (name);
        const auto bytes = fixture (name);
        REQUIRE ((double) bytes.size() == e["bytes"].asNumber());
        INFO ("first deflate block type: " << firstBlockType (bytes));
        png::Limits limits;
        auto r = png::decode (bytes, limits);
        if (e["refuse"].isString())
        {
            REQUIRE_FALSE (r.ok());
            CHECK (r.error().code == e["refuse"].asString());
            ++refused;
            continue;
        }
        ORG_REQUIRE_OK (r);
        CHECK (r->width == (int) e["width"].asNumber());
        CHECK (r->height == (int) e["height"].asNumber());
        CHECK (r->bitDepth == (int) e["bitDepth"].asNumber());
        CHECK (r->colourType == (int) e["colourType"].asNumber());
        CHECK (r->pixels.size() == r->rowBytes * (std::size_t) r->height);
        CHECK (sv::sha256Hex (std::string_view (reinterpret_cast<const char*> (r->pixels.data()), r->pixels.size())) == e["pixelsSha256"].asString());
        ++decoded;
    }
    CHECK (decoded == 10);
    CHECK (refused == 3);
}

TEST_CASE ("PNG: refusals give the reason in words", "[organisation][png]")
{
    const auto good = fixture ("rgba8-dynamic-allfilters.png");
    ORG_REQUIRE_OK (png::decode (good));

    auto jpeg = png::decode (std::string ("\xFF\xD8\xFF\xE0", 4) + std::string (100, 'x'));
    CHECK (jpeg.error().code == errc::notPng);
    CHECK (jpeg.error().message.find ("JPEG") != std::string::npos);
    CHECK (png::decode ("GIF89a........").error().message.find ("GIF") != std::string::npos);
    CHECK (png::decode ("<svg xmlns=...").error().code == errc::notPng);
    CHECK (png::decode ("").error().code == errc::notPng);
    CHECK (png::decode ("hello, not an image").error().message.find ("not an image Sonic Vault recognises") != std::string::npos);
    CHECK (png::decode (std::string ("\x00\x00\x01\x00\x01\x00", 6)).error().message.find ("ICO") != std::string::npos);

    // Dimensions are refused from the header, before any image data is inflated.
    std::string huge = good;
    put32 (huge, 16, 3000); put32 (huge, 20, 3000);
    fixCrcs (huge);
    auto big = png::decode (huge);
    CHECK (big.error().code == errc::tooLarge);
    CHECK (big.error().message.find ("3000 × 3000 px") != std::string::npos);
    std::string tiny = good;
    put32 (tiny, 16, 8); put32 (tiny, 20, 8);
    fixCrcs (tiny);
    CHECK (png::decode (tiny).error().code == errc::tooSmall);
    std::string absurd = good;
    put32 (absurd, 16, 0x7FFFFFFF); put32 (absurd, 20, 0x7FFFFFFF);
    fixCrcs (absurd);
    CHECK (png::decode (absurd).error().code == errc::tooLarge);

    // The file size limit applies before anything is parsed.
    std::string heavy = good + std::string (2 * 1024 * 1024, '\0');
    CHECK (png::decode (heavy).error().code == errc::tooLarge);

    // Damage: a changed byte fails the chunk CRC; with the CRC repaired it fails inside the image data.
    const auto idat = findChunk (good, "IDAT");
    REQUIRE (idat != std::string::npos);
    std::string flipped = good;
    flipped[idat + 8 + 20] ^= 0x5A;
    auto crc = png::decode (flipped);
    CHECK (crc.error().code == errc::damaged);
    CHECK (crc.error().message.find ("checksum") != std::string::npos);
    fixCrcs (flipped);
    CHECK (png::decode (flipped).error().code == errc::damaged);

    std::string trailing = good + "extra";
    CHECK (png::decode (trailing).error().code == errc::damaged);
    CHECK (png::decode (good.substr (0, good.size() - 12)).error().code == errc::damaged);   // no IEND
}

TEST_CASE ("PNG: a refused icon is explained as screen 09 writes it, with the measured sizes and the kind of damage", "[organisation][png][screen09]")
{
    const auto good = fixture ("rgba8-dynamic-allfilters.png");
    const std::string times = " \xC3\x97 ";
    auto refused = [] (const std::string& name, const std::string& bytes, bool jpeg = false)
    {
        auto c = png::canonicalise (bytes);
        REQUIRE (! c);
        return png::refusal (name, c.error(), jpeg);
    };

    std::string huge = good;
    put32 (huge, 16, 3000); put32 (huge, 20, 3000);
    fixCrcs (huge);
    auto r = refused ("logo.png", huge);
    CHECK (r.title == "Image too large");
    CHECK (r.reason == "logo.png is 3000" + times + "3000 px. Icons can be up to 1024" + times + "1024 px.");

    std::string tiny = good;
    put32 (tiny, 16, 8); put32 (tiny, 20, 8);
    fixCrcs (tiny);
    r = refused ("dot.png", tiny);
    CHECK (r.title == "Image too small");
    CHECK (r.reason == "dot.png is 8" + times + "8 px. Icons need at least 16" + times + "16 px.");

    // Too big a file: refused before it is read (the dialogue), and by the checker itself.
    r = png::refusalForFileSize ("artwork.png", (std::size_t) (4.6 * 1024 * 1024));
    CHECK (r.title == "File too big");
    CHECK (r.reason == "artwork.png is 4.6 MB. Icons can be up to 2 MB.");
    r = refused ("artwork.png", good + std::string (2 * 1024 * 1024, '\0'));
    CHECK (r.title == "File too big");
    CHECK (r.reason == "artwork.png is 2.0 MB. Icons can be up to 2 MB.");

    // Damage: the chunk's checksum, then (CRC repaired) the image data itself.
    const auto idat = findChunk (good, "IDAT");
    REQUIRE (idat != std::string::npos);
    std::string flipped = good;
    flipped[idat + 8 + 20] ^= 0x5A;
    r = refused ("badge.png", flipped);
    CHECK (r.title == "The PNG is damaged");
    CHECK (r.reason == "badge.png: the IDAT chunk fails its checksum, so it may be incomplete.");
    fixCrcs (flipped);
    r = refused ("badge.png", flipped);
    CHECK (r.title == "The PNG is damaged");
    CHECK (r.reason.rfind ("badge.png: ", 0) == 0);
    CHECK (r.reason.find ("The PNG is damaged") == std::string::npos);
    CHECK (r.reason.size() > std::string ("badge.png: , so it may be incomplete.").size());
    CHECK (r.reason.substr (r.reason.size() - 26) == ", so it may be incomplete.");
    CHECK (r.reason.find ("..") == std::string::npos);

    std::string interlaced = good;
    interlaced[28] = 1;
    fixCrcs (interlaced);
    r = refused ("star.png", interlaced);
    CHECK (r.title == "Interlaced PNG");
    CHECK (r.reason == "star.png is interlaced, which icons don\xE2\x80\x99t support yet. Save it again without interlacing.");

    r = refused ("photo.jpg", std::string ("\xFF\xD8\xFF\xE0", 4) + std::string (100, 'x'), true);
    CHECK (r.title == "Not a PNG file");
    CHECK (r.reason == "photo.jpg is a JPEG image. Icons must be PNG files: export it as PNG and try again.");
    r = refused ("notes.txt", "hello, not an image");
    CHECK (r.reason == "notes.txt is not a PNG image. Icons must be PNG files: export it as PNG and try again.");
}

TEST_CASE ("PNG: truncated and mutated files never crash the decoder; anything it accepts is internally consistent", "[organisation][png][fuzz]")
{
    const auto good = fixture ("palette4-dynamic.png");
    for (std::size_t n = 0; n < good.size(); ++n)
    {
        auto r = png::decode (good.substr (0, n));
        REQUIRE_FALSE (r.ok());
    }
    const auto ref = png::decode (good);
    ORG_REQUIRE_OK (ref);
    std::mt19937 g (2026);
    int accepted = 0, refusedCount = 0;
    for (int i = 0; i < 3000; ++i)
    {
        std::string m = good;
        const int flips = 1 + (int) (g() % 4);
        for (int k = 0; k < flips; ++k) m[8 + g() % (m.size() - 8)] ^= (char) (1 + g() % 255);
        if (i % 2) fixCrcs (m);                       // half the time, reach the inflater and filters
        auto r = png::decode (m);
        if (r.ok())
        {
            ++accepted;                                // only possible when the CRCs and Adler-32 still hold
            REQUIRE (r->pixels.size() == r->rowBytes * (std::size_t) r->height);
        }
        else ++refusedCount;
    }
    CHECK (refusedCount > 2000);                       // palette colours can change and stay valid
    INFO ("accepted after mutation: " << accepted);
}

namespace {
std::vector<std::string> chunkTypes (const std::string& s)
{
    std::vector<std::string> out;
    std::size_t pos = 8;
    while (pos + 12 <= s.size()) { out.push_back (s.substr (pos + 4, 4)); pos += 12 + be32 (s, pos); }
    return out;
}

// The file with a chunk inserted before the first chunk of type `before`, its CRC correct.
std::string withChunk (const std::string& s, const char* before, const std::string& type, const std::string& data)
{
    const auto at = findChunk (s, before);
    std::string c (4, '\0');
    put32 (c, 0, (std::uint32_t) data.size());
    c += type + data;
    c += std::string (4, '\0');
    put32 (c, c.size() - 4, png::crc32 (reinterpret_cast<const std::uint8_t*> (c.data() + 4), 4 + data.size()));
    return s.substr (0, at) + c + s.substr (at);
}
} // namespace

TEST_CASE ("Canonical icons: every accepted fixture re-encodes to 8-bit RGBA with the pixels an independent reader gives, idempotently", "[organisation][png][canonical]")
{
    // fixtures/png-rgba8.json: make_png_rgba_oracle.py, a pure-Python reader written from the PNG
    // specification (checked against Pillow where Pillow follows the specification).
    const auto base = svtest::sourceDir() / "tests" / "streams" / "organisation" / "fixtures";
    const auto oracle = sv::json::parse (orgtest::readText (base / "png-rgba8.json"));
    REQUIRE (oracle);
    int checked = 0;
    for (auto& [name, e] : oracle->members())
    {
        INFO (name);
        const auto bytes = orgtest::readText (base / name);
        REQUIRE (sv::sha256Hex (bytes) == e["fileSha256"].asString());
        auto original = png::decode (bytes);
        ORG_REQUIRE_OK (original);
        const auto rgba = png::toRgba8 (*original);
        CHECK (sv::sha256Hex (std::string_view (reinterpret_cast<const char*> (rgba.data()), rgba.size())) == e["rgba8Sha256"].asString());

        auto canonical = png::canonicalise (bytes);
        ORG_REQUIRE_OK (canonical);
        CHECK (canonical->width == (int) e["width"].asNumber());
        CHECK (canonical->height == (int) e["height"].asNumber());
        CHECK (chunkTypes (canonical->png) == std::vector<std::string> { "IHDR", "IDAT", "IEND" });
        auto back = png::decode (canonical->png);
        ORG_REQUIRE_OK (back);
        CHECK (back->colourType == 6);
        CHECK (back->bitDepth == 8);
        const auto rgbaBack = png::toRgba8 (*back);
        CHECK (sv::sha256Hex (std::string_view (reinterpret_cast<const char*> (rgbaBack.data()), rgbaBack.size())) == e["rgba8Sha256"].asString());
        // Idempotent and deterministic.
        auto again = png::canonicalise (canonical->png);
        ORG_REQUIRE_OK (again);
        CHECK (again->png == canonical->png);
        CHECK (png::canonicalise (bytes)->png == canonical->png);
        ++checked;
    }
    CHECK (checked == 17);
}

TEST_CASE ("Canonical icons: transparency chunks are checked; an icon too large once re-encoded is refused", "[organisation][png][canonical]")
{
    const auto base = svtest::sourceDir() / "tests" / "streams" / "organisation" / "fixtures";
    const auto palette = orgtest::readText (base / "png-trns" / "palette4-trns.png");
    const auto grey = orgtest::readText (base / "png-trns" / "grey8-trns.png");
    ORG_REQUIRE_OK (png::decode (palette));
    CHECK (png::decode (palette)->transparency.size() == 5);
    auto refusedWith = [] (const std::string& bytes, const std::string& words)
    {
        auto r = png::decode (bytes);
        INFO ("result: " << orgtest::why (r));
        REQUIRE_FALSE (r.ok());
        CHECK (r.error().code == errc::damaged);
        CHECK (r.error().message.find (words) != std::string::npos);
    };
    refusedWith (withChunk (palette, "IDAT", "tRNS", "\x01"), "two transparency chunks");
    refusedWith (withChunk (orgtest::readText (base / "png" / "palette4-dynamic.png"), "IEND", "tRNS", "\x01"), "after the image data");
    refusedWith (withChunk (withChunk (orgtest::readText (base / "png" / "palette4-dynamic.png"), "IDAT", "tRNS", std::string (40, '\x7F')), "IEND", "tEXt", "a"), "more entries than its palette");
    refusedWith (withChunk (orgtest::readText (base / "png" / "grey8-huffman-avg.png"), "IDAT", "tRNS", "\x01"), "wrong length");
    // A tRNS chunk in an image with an alpha channel is not allowed by the specification and is ignored.
    ORG_REQUIRE_OK (png::decode (withChunk (orgtest::readText (base / "png" / "rgba8-fixed-paeth.png"), "IDAT", "tRNS", "\x01\x02")));
    // Canonical size: a 1-bit image grows as 8-bit RGBA; when the re-encoded file passes the limit, refused.
    const auto tiny = orgtest::readText (base / "png-trns" / "grey1.png");
    auto canonical = png::canonicalise (tiny);
    ORG_REQUIRE_OK (canonical);
    REQUIRE (canonical->png.size() > tiny.size());
    png::Limits limits;
    limits.maxFileBytes = tiny.size();
    auto tooLarge = png::canonicalise (tiny, limits);
    REQUIRE_FALSE (tooLarge.ok());
    CHECK (tooLarge.error().code == errc::tooLarge);
    ORG_REQUIRE_OK (png::canonicalise (grey));
}

TEST_CASE ("Icons: an imported PNG is stored once as app data, never inside a library, and the original is untouched", "[organisation][png][icons]")
{
    svtest::TempDir dir;
    const auto libRoot = dir.path / "Samples";
    svtest::writeWav (libRoot / "Kick.wav", svtest::sine (55, 0.5, 0.2, 44100), 44100, 1);
    const auto chosen = dir.path / "Downloads" / "cassette.png";
    fs::create_directories (chosen.parent_path());
    fs::copy_file (fixtureDir() / "rgba8-dynamic-allfilters.png", chosen);
    const auto originalHash = sv::sha256Hex (orgtest::readText (chosen));
    const auto libHashes = orgtest::hashTree (libRoot);

    auto db = sv::db::openLibraryDatabase (dir.path / "db" / "library.sqlite");
    sv::library::registerLibrary (*db, libRoot);
    Organiser o (*db);
    const auto appIcons = dir.path / "AppData" / "icons";

    auto inside = importIcon (o, chosen, libRoot / "icons");
    { INFO ("result: " << orgtest::why (inside)); CHECK (inside.error().code == errc::notAllowed); }
    CHECK_FALSE (fs::exists (libRoot / "icons"));

    auto r = importIcon (o, chosen, appIcons);
    ORG_REQUIRE_OK (r);
    CHECK_FALSE (r->alreadyImported);
    CHECK (r->width == 32);
    CHECK (r->storedAt == appIcons / (r->sha256 + ".png"));
    // The stored file is Sonic Vault's canonical re-encoding (Review 02), not the user's bytes: the same
    // pixels as 8-bit RGBA, and canonicalising the stored file gives it back unchanged.
    const auto stored = orgtest::readText (r->storedAt);
    CHECK (sv::sha256Hex (stored) == r->sha256);
    CHECK (sv::sha256Hex (stored) != originalHash);
    auto storedImage = png::decode (stored);
    ORG_REQUIRE_OK (storedImage);
    CHECK (storedImage->colourType == 6);
    CHECK (storedImage->bitDepth == 8);
    CHECK (png::toRgba8 (*storedImage) == png::toRgba8 (*png::decode (orgtest::readText (chosen))));
    auto again2 = png::canonicalise (stored);
    ORG_REQUIRE_OK (again2);
    CHECK (sv::sha256Hex (again2->png) == r->sha256);
    CHECK (db->scalarText ("SELECT sha256 FROM icons WHERE id = " + std::to_string (r->iconId)) == r->sha256);
    auto again = importIcon (o, chosen, appIcons);
    ORG_REQUIRE_OK (again);
    CHECK (again->alreadyImported);
    CHECK (again->iconId == r->iconId);
    CHECK (db->scalarInt ("SELECT count(*) FROM icons WHERE kind = 'custom'") == 1);

    NewNode n; n.name = "Warm-up set"; n.iconId = r->iconId;
    auto node = o.create (n);
    ORG_REQUIRE_OK (node);
    CHECK (o.node (*node)->icon->kind == IconRef::Kind::custom);

    const auto bad = dir.path / "Downloads" / "vinyl.png";
    { std::ofstream (bad, std::ios::binary) << "\xFF\xD8\xFF\xE0 not really a png"; }
    auto refused = importIcon (o, bad, appIcons);
    CHECK (refused.error().code == errc::notPng);
    CHECK (refused.error().message.find ("vinyl.png") != std::string::npos);

    CHECK (sv::sha256Hex (orgtest::readText (chosen)) == originalHash);
    CHECK (orgtest::hashTree (libRoot) == libHashes);
}

TEST_CASE ("Icons: a destination inside a library is refused before the file is read, whatever the file holds", "[organisation][png][icons]")
{
    // On Windows (run 46804164705) a PNG the decoder refused made this refusal read "damaged": the file was
    // decoded before the destination was checked. The destination rule does not depend on the file.
    svtest::TempDir dir;
    const auto libRoot = dir.path / "Samples";
    svtest::writeWav (libRoot / "Kick.wav", svtest::sine (55, 0.5, 0.2, 44100), 44100, 1);
    const auto libHashes = orgtest::hashTree (libRoot);
    auto db = sv::db::openLibraryDatabase (dir.path / "db" / "library.sqlite");
    sv::library::registerLibrary (*db, libRoot);
    Organiser o (*db);

    const auto in = dir.path / "Downloads";
    fs::create_directories (in);
    const auto good = in / "good.png";
    fs::copy_file (fixtureDir() / "rgba8-fixed-paeth.png", good);
    std::string damagedBytes = fixture ("rgba8-fixed-paeth.png");
    damagedBytes[findChunk (damagedBytes, "IDAT") + 8 + 20] ^= 0x5A;      // fails the IDAT checksum
    const auto damagedFile = in / "damaged.png";
    { std::ofstream (damagedFile, std::ios::binary) << damagedBytes; }
    const auto jpeg = in / "photo.png";
    { std::ofstream (jpeg, std::ios::binary) << "\xFF\xD8\xFF\xE0 not really a png"; }
    REQUIRE (png::decode (damagedBytes).error().code == errc::damaged);

    for (const auto& file : { good, damagedFile, jpeg, in / "missing.png" })
    {
        INFO (file.filename().string());
        auto r = importIcon (o, file, libRoot / "icons");
        INFO ("result: " << orgtest::why (r));
        REQUIRE_FALSE (r.ok());
        CHECK (r.error().code == errc::notAllowed);
        auto bytes = importIconBytes (o, orgtest::readText (file), file.filename().string(), libRoot / "Sub" / "icons");
        INFO ("bytes result: " << orgtest::why (bytes));
        REQUIRE_FALSE (bytes.ok());
        CHECK (bytes.error().code == errc::notAllowed);
    }
    CHECK_FALSE (fs::exists (libRoot / "icons"));
    CHECK_FALSE (fs::exists (libRoot / "Sub"));
    CHECK (db->scalarInt ("SELECT count(*) FROM icons WHERE kind = 'custom'") == 0);
    CHECK (orgtest::hashTree (libRoot) == libHashes);
}
