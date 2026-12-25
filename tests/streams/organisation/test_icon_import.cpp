#include <catch2/catch_test_macros.hpp>
#include "OrgSupport.h"
#include "sv/virtual/Icons.h"
#include "sv/virtual/Png.h"
#include <chrono>
#include <cmath>
#include <functional>
#include <random>

using namespace sv::virt;
namespace fs = std::filesystem;

// D-59: a person's artwork as an icon: up to 8192 pixels a side and 20 MB, interlaced or not, stored at most 1024 a side.
namespace {
using Pixel = std::array<std::uint8_t, 4>;
using Picture = std::function<Pixel (int, int)>;

void put32 (std::string& s, std::uint32_t v) { for (int k = 3; k >= 0; --k) s.push_back ((char) ((v >> (8 * k)) & 0xFF)); }
void chunk (std::string& out, const std::string& type, const std::string& data)
{
    put32 (out, (std::uint32_t) data.size());
    const auto body = type + data;
    out += body;
    put32 (out, png::crc32 (reinterpret_cast<const std::uint8_t*> (body.data()), body.size()));
}
/** A PNG written here, with stored (not compressed) data and no filters: RGBA with 8 or 16 bits, or grey with 1 bit (the red
    channel's top bit). Interlaced as the standard's Adam7 tables say. */
std::string write (int w, int h, const Picture& at, bool interlaced = false, int colourType = 6, int depth = 8)
{
    std::string raw;
    auto rows = [&] (int x0, int y0, int dx, int dy)
    {
        if (x0 >= w) return;
        for (int y = y0; y < h; y += dy)
        {
            raw.push_back ('\0');
            if (colourType == 0)
            {
                int bits = 0, n = 0;
                for (int x = x0; x < w; x += dx) { bits = bits << 1 | (at (x, y)[0] >> 7); if (++n == 8) { raw.push_back ((char) bits); bits = n = 0; } }
                if (n) raw.push_back ((char) (bits << (8 - n)));
                continue;
            }
            for (int x = x0; x < w; x += dx) for (const auto v : at (x, y)) { raw.push_back ((char) v); if (depth == 16) raw.push_back ((char) v); }
        }
    };
    if (interlaced) { rows (0, 0, 8, 8); rows (4, 0, 8, 8); rows (0, 4, 4, 8); rows (2, 0, 4, 4); rows (0, 2, 2, 4); rows (1, 0, 2, 2); rows (0, 1, 1, 2); }
    else rows (0, 0, 1, 1);
    std::string z ("\x78\x01", 2);
    for (std::size_t from = 0; from < raw.size(); from += 65535)
    {
        const auto n = std::min<std::size_t> (65535, raw.size() - from);
        z.push_back (from + n == raw.size() ? '\1' : '\0');
        for (const auto v : { (unsigned) n, (unsigned) ~n & 0xFFFFu }) { z.push_back ((char) (v & 0xFF)); z.push_back ((char) (v >> 8 & 0xFF)); }
        z.append (raw, from, n);
    }
    put32 (z, png::adler32 (reinterpret_cast<const std::uint8_t*> (raw.data()), raw.size()));
    std::string out ("\x89PNG\r\n\x1A\n", 8), ihdr;
    put32 (ihdr, (std::uint32_t) w); put32 (ihdr, (std::uint32_t) h);
    ihdr += { (char) depth, (char) colourType, 0, 0, (char) (interlaced ? 1 : 0) };
    chunk (out, "IHDR", ihdr); chunk (out, "IDAT", z); chunk (out, "IEND", "");
    return out;
}
Pixel artwork (int x, int y) { return { (std::uint8_t) (x * 3 + y), (std::uint8_t) (x ^ y), (std::uint8_t) (y * 5), (std::uint8_t) ((x / 9 + y / 7) % 3 * 127) }; }
/** The stored icon's pixels, read by the decoder every earlier build has, with its limits. */
std::vector<std::uint8_t> pixels (const png::Canonical& c)
{
    auto back = png::decode (c.png);
    INFO (orgtest::why (back));
    REQUIRE (back.ok());
    CHECK (back->width == c.width);
    CHECK (back->height == c.height);
    return png::toRgba8 (*back);
}
} // namespace

TEST_CASE ("Icon import: what could be imported before gives the same stored file, byte for byte", "[organisation][png][import]")
{
    int same = 0;
    for (const char* folder : { "png", "png-trns" })
        for (const auto& e : fs::directory_iterator (svtest::sourceDir() / "tests" / "streams" / "organisation" / "fixtures" / folder))
        {
            if (e.path().extension() != ".png") continue;
            INFO (e.path().filename().string());
            const auto bytes = orgtest::readText (e.path());
            const auto before = png::canonicalise (bytes), now = png::iconFrom (bytes);
            if (before.ok()) { REQUIRE (now.ok()); CHECK (now->png == before->png); ++same; }
            else if (e.path().filename() != "interlaced.png") { REQUIRE_FALSE (now.ok()); CHECK (now.error().code == before.error().code); CHECK (now.error().message == before.error().message); }
        }
    CHECK (same >= 10);
}

TEST_CASE ("Icon import: an interlaced PNG gives the same icon as the same picture not interlaced", "[organisation][png][import]")
{
    for (const auto& [w, h] : { std::pair { 16, 16 }, { 17, 33 }, { 31, 18 }, { 200, 90 } })
    {
        CAPTURE (w, h);
        for (const int type : { 0, 6 })
        {
            const auto plain = png::iconFrom (write (w, h, artwork, false, type, type == 0 ? 1 : 8)), laced = png::iconFrom (write (w, h, artwork, true, type, type == 0 ? 1 : 8));
            INFO (orgtest::why (plain) << " / " << orgtest::why (laced));
            REQUIRE (plain.ok());
            REQUIRE (laced.ok());
            CHECK (laced->png == plain->png);
        }
        const auto px = pixels (*png::iconFrom (write (w, h, artwork, true)));
        bool equal = true;
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) for (std::size_t c = 0; c < 4; ++c) equal = equal && px[((std::size_t) (y * w + x)) * 4 + c] == artwork (x, y)[c];
        CHECK (equal);
    }
    CHECK (png::iconFrom (write (1500, 1100, artwork, true))->png == png::iconFrom (write (1500, 1100, artwork))->png);   // made smaller too
}

TEST_CASE ("Icon import: a large picture is made smaller with its proportions; each pixel is the average of what it covers", "[organisation][png][import]")
{
    const int w = 1500, h = 1100;
    const auto smooth = [] (int x, int y) -> Pixel { return { (std::uint8_t) (127 + 120 * std::sin (x / 31.0)), (std::uint8_t) (127 + 120 * std::cos (y / 23.0)), (std::uint8_t) (x * 255 / 1500),
                                                             (std::uint8_t) (127 + 120 * std::sin ((x + y) / 97.0)) }; };
    const auto icon = png::iconFrom (write (w, h, smooth));
    INFO (orgtest::why (icon));
    REQUIRE (icon.ok());
    CHECK (icon->width == 1024);
    CHECK (icon->height == 751);
    const auto px = pixels (*icon);
    // Worked out here with floating point, from the area each stored pixel covers.
    double worst = 0;
    for (int y = 0; y < icon->height; y += 13)
        for (int x = 0; x < icon->width; x += 17)
        {
            const double x0 = x * (double) w / icon->width, x1 = (x + 1) * (double) w / icon->width, y0 = y * (double) h / icon->height, y1 = (y + 1) * (double) h / icon->height;
            double sum[4] = {}, area = 0;
            for (int sy = (int) y0; sy < std::min (h, (int) std::ceil (y1)); ++sy)
                for (int sx = (int) x0; sx < std::min (w, (int) std::ceil (x1)); ++sx)
                {
                    const double part = std::max (0.0, std::min (x1, sx + 1.0) - std::max (x0, (double) sx)) * std::max (0.0, std::min (y1, sy + 1.0) - std::max (y0, (double) sy));
                    const auto p = smooth (sx, sy);
                    for (int c = 0; c < 3; ++c) sum[c] += part * p[(std::size_t) c] * p[3];
                    sum[3] += part * p[3];
                    area += part;
                }
            const auto* got = px.data() + ((std::size_t) y * 1024 + (std::size_t) x) * 4;
            for (int c = 0; c < 3; ++c) worst = std::max (worst, std::abs (got[c] - sum[c] / sum[3]));
            worst = std::max (worst, std::abs (got[3] - sum[3] / area));
        }
    CHECK (worst <= 0.51);                                                 // only rounding to whole values
    // One colour stays that colour; a transparent part's hidden colour never shows at an edge.
    const auto flat = pixels (*png::iconFrom (write (2000, 1200, [] (int, int) -> Pixel { return { 201, 17, 90, 255 }; })));
    CHECK (std::all_of (flat.begin(), flat.end(), [] (std::uint8_t v) { return v == 201 || v == 17 || v == 90 || v == 255; }));
    const auto cut = pixels (*png::iconFrom (write (1501, 1501, [] (int x, int) -> Pixel { return x < 700 ? Pixel { 255, 0, 0, 255 } : Pixel { 0, 255, 0, 0 }; })));
    bool green = false, half = false;
    for (std::size_t k = 0; k < cut.size(); k += 4) { green = green || (cut[k + 3] > 0 && cut[k + 1] > 0); half = half || (cut[k + 3] > 0 && cut[k + 3] < 255); }
    CHECK_FALSE (green);
    CHECK (half);
}

TEST_CASE ("Icon import: every shape is stored within the limits of earlier builds; one too narrow is refused", "[organisation][png][import]")
{
    const auto plain = [] (int x, int y) -> Pixel { return { (std::uint8_t) x, (std::uint8_t) y, 80, 255 }; };
    struct Case { int w, h, tw, th; };
    for (const auto c : { Case { 1024, 1024, 1024, 1024 }, { 1025, 1025, 1024, 1024 }, { 100, 1025, 100, 1024 }, { 1025, 100, 1024, 100 }, { 1024, 16, 1024, 16 }, { 3000, 1000, 1024, 341 }, { 1000, 3000, 341, 1024 }, { 8192, 130, 1024, 16 } })
    {
        CAPTURE (c.w, c.h);
        const auto icon = png::iconFrom (write (c.w, c.h, plain));
        INFO (orgtest::why (icon));
        REQUIRE (icon.ok());
        CHECK (icon->width == c.tw);
        CHECK (icon->height == c.th);
        CHECK (pixels (*icon).size() == (std::size_t) c.tw * (std::size_t) c.th * 4);
        CHECK (png::canonicalise (icon->png)->png == icon->png);
    }
    const auto narrow = png::iconFrom (write (8192, 100, plain));
    REQUIRE_FALSE (narrow.ok());
    CHECK (narrow.error().code == errc::tooSmall);
    CHECK (png::refusal ("strip.png", narrow.error()).title == "Image too small");
    // Much detail: smaller still, until its file is one that every build accepts.
    std::mt19937 g (5);
    std::vector<Pixel> noise (1024 * 1024);
    for (auto& p : noise) p = { (std::uint8_t) g(), (std::uint8_t) g(), (std::uint8_t) g(), 255 };
    const auto detailed = png::iconFrom (write (1024, 1024, [&] (int x, int y) { return noise[(std::size_t) (y * 1024 + x)]; }));
    INFO (orgtest::why (detailed));
    REQUIRE (detailed.ok());
    CHECK (detailed->png.size() <= png::Limits().maxFileBytes);
    CHECK (detailed->width < 1024);
    CHECK (detailed->width == detailed->height);
    (void) pixels (*detailed);
}

TEST_CASE ("Icon import: the limits, and files that promise more than they hold", "[organisation][png][import][print-on-pass]")
{
    const auto stripes = [] (int x, int y) -> Pixel { return { (std::uint8_t) ((x / 64 + y / 64) % 2 * 255), 0, 0, 255 }; };
    const auto big = write (8192, 8192, stripes, false, 0, 1), laced = write (8192, 8192, stripes, true, 0, 1);
    const auto a = std::chrono::steady_clock::now();
    const auto icon = png::iconFrom (big);
    const auto b = std::chrono::steady_clock::now();
    INFO (orgtest::why (icon));
    REQUIRE (icon.ok());
    CHECK (icon->width == 1024);
    CHECK (png::iconFrom (laced)->png == icon->png);
    const double ms = std::chrono::duration<double, std::milli> (b - a).count();
    WARN ("8192 x 8192 pixels to an icon: " << ms << " ms (development workspace, not a benchmark)");
    auto refused = png::iconFrom (write (8193, 16, stripes, false, 0, 1));
    CHECK (refused.error().code == errc::tooLarge);
    CHECK (png::refusal ("wall.png", refused.error()).reason == "wall.png is 8193 \u00D7 16 px. Icons can be up to 8192 \u00D7 8192 px.");
    CHECK (png::iconFrom (big + std::string (20 * 1024 * 1024, '\0')).error().code == errc::tooLarge);
    // A header of half a gigabyte with a few rows behind it: refused at the end of what is there.
    for (const bool interlaced : { false, true })
    {
        auto liar = write (64, 64, artwork, interlaced, 6, 16);
        std::string ihdr;
        put32 (ihdr, 8192); put32 (ihdr, 8192);
        ihdr += { 16, 6, 0, 0, (char) (interlaced ? 1 : 0) };
        std::string whole ("\x89PNG\r\n\x1A\n", 8);
        chunk (whole, "IHDR", ihdr);
        whole += liar.substr (33);
        const auto r = png::iconFrom (whole);
        REQUIRE_FALSE (r.ok());
        CHECK (r.error().code == errc::damaged);
    }
    // More data than the image needs.
    auto more = write (32, 40, artwork);
    std::string ihdr;
    put32 (ihdr, 32); put32 (ihdr, 32);
    ihdr += { 8, 6, 0, 0, 0 };
    std::string whole ("\x89PNG\r\n\x1A\n", 8);
    chunk (whole, "IHDR", ihdr);
    CHECK (png::iconFrom (whole + more.substr (33)).error().code == errc::damaged);
}

TEST_CASE ("Icon import: damaged files never crash it; what it accepts is a valid icon", "[organisation][png][import][fuzz]")
{
    std::mt19937 g (20261223);
    const std::string seeds[] = { write (40, 27, artwork, true), write (33, 65, artwork, true, 0, 1), write (1100, 20, artwork, true), orgtest::readText (svtest::sourceDir() / "tests/streams/organisation/fixtures/png/rgba8-dynamic-allfilters.png"),
                                  orgtest::readText (svtest::sourceDir() / "tests/streams/organisation/fixtures/png/interlaced.png") };
    int accepted = 0;
    for (int k = 0; k < 4000; ++k)
    {
        auto bytes = seeds[(std::size_t) k % std::size (seeds)];
        if (k % 3 == 0) bytes.resize (g() % bytes.size());
        else for (unsigned n = 1 + g() % 4; n > 0; --n) bytes[g() % bytes.size()] = (char) g();
        if (k % 3 == 2)                                                    // checksums made right, so that the damage gets further in
            for (std::size_t at = 8; at + 12 <= bytes.size();)
            {
                std::uint32_t len = 0;
                for (std::size_t i = 0; i < 4; ++i) len = len << 8 | (std::uint8_t) bytes[at + i];
                if (len > bytes.size() - at - 12) break;
                std::string sum;
                put32 (sum, png::crc32 (reinterpret_cast<const std::uint8_t*> (bytes.data()) + at + 4, len + 4));
                bytes.replace (at + 8 + len, 4, sum);
                at += 12 + len;
            }
        const auto r = png::iconFrom (bytes);
        if (! r) continue;
        ++accepted;
        const auto back = png::decode (r->png);
        if (! back || back->width != r->width || std::max (r->width, r->height) > 1024 || std::min (r->width, r->height) < 16) FAIL ("an icon that is not valid, seed " << k);
    }
    CHECK (accepted > 0);
}
