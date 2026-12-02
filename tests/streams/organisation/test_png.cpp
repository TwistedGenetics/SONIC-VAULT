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

} // namespace

TEST_CASE ("PNG: checksums match their published check values", "[organisation][png]")
{
    const std::string a = "123456789", b = "Wikipedia";
    CHECK (png::crc32 (reinterpret_cast<const std::uint8_t*> (a.data()), a.size()) == 0xCBF43926u);
    CHECK (png::adler32 (reinterpret_cast<const std::uint8_t*> (b.data()), b.size()) == 0x11E60398u);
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
    CHECK (orgtest::readText (r->storedAt) == orgtest::readText (chosen));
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
