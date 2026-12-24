#include "sv/export/Unicode.h"

#include <algorithm>
#include <cstdint>
#include <iterator>

namespace sv::exp::unicode {

namespace {
#include "UnicodeTables.inc"

constexpr char32_t replacementChar = 0xFFFD;

// Hangul syllables are composed and decomposed algorithmically (Unicode §3.12).
constexpr char32_t sBase = 0xAC00, lBase = 0x1100, vBase = 0x1161, tBase = 0x11A7;
constexpr int lCount = 19, vCount = 21, tCount = 28, nCount = vCount * tCount, sCount = lCount * nCount;

template <std::size_t N>
const MapEntry* findMap (const MapEntry (&index)[N], char32_t cp)
{
    auto it = std::lower_bound (std::begin (index), std::end (index), cp, [] (const MapEntry& e, char32_t c) { return e.cp < c; });
    return (it != std::end (index) && it->cp == cp) ? it : nullptr;
}

void decomposeInto (char32_t cp, std::u32string& out)
{
    if (cp >= sBase && cp < sBase + (char32_t) sCount)
    {
        const int s = (int) (cp - sBase);
        out += (char32_t) (lBase + s / nCount);
        out += (char32_t) (vBase + (s % nCount) / tCount);
        if (s % tCount != 0) out += (char32_t) (tBase + s % tCount);
        return;
    }
    if (const auto* e = findMap (decompIndex, cp))
    {
        for (std::uint32_t i = 0; i < e->length; ++i)
            decomposeInto (decompData[e->offset + i], out);   // mappings are single-level; recurse
        return;
    }
    out += cp;
}

char32_t composePair (char32_t a, char32_t b)
{
    if (a >= lBase && a < lBase + (char32_t) lCount && b >= vBase && b < vBase + (char32_t) vCount)
        return sBase + (char32_t) (((int) (a - lBase) * vCount + (int) (b - vBase)) * tCount);
    if (a >= sBase && a < sBase + (char32_t) sCount && (a - sBase) % tCount == 0 && b > tBase && b < tBase + (char32_t) tCount)
        return a + (b - tBase);
    auto it = std::lower_bound (std::begin (composites), std::end (composites), std::pair { a, b },
                                [] (const Composite& c, const std::pair<char32_t, char32_t>& k)
                                { return c.first < k.first || (c.first == k.first && c.second < k.second); });
    if (it != std::end (composites) && it->first == a && it->second == b) return it->composite;
    return 0;
}

void appendUtf8 (std::string& out, char32_t c)
{
    if (c < 0x80) out += (char) c;
    else if (c < 0x800) { out += (char) (0xC0 | (c >> 6)); out += (char) (0x80 | (c & 0x3F)); }
    else if (c < 0x10000) { out += (char) (0xE0 | (c >> 12)); out += (char) (0x80 | ((c >> 6) & 0x3F)); out += (char) (0x80 | (c & 0x3F)); }
    else { out += (char) (0xF0 | (c >> 18)); out += (char) (0x80 | ((c >> 12) & 0x3F)); out += (char) (0x80 | ((c >> 6) & 0x3F)); out += (char) (0x80 | (c & 0x3F)); }
}
} // namespace

const char* dataVersion() { return unicodeVersion; }

std::u32string decode (std::string_view s, bool* valid)
{
    std::u32string out;
    out.reserve (s.size());
    bool ok = true;
    std::size_t i = 0;
    while (i < s.size())
    {
        const auto b0 = (unsigned char) s[i];
        if (b0 < 0x80) { out += (char32_t) b0; ++i; continue; }
        int len = 0; char32_t cp = 0; char32_t min = 0;
        if ((b0 & 0xE0) == 0xC0) { len = 2; cp = b0 & 0x1F; min = 0x80; }
        else if ((b0 & 0xF0) == 0xE0) { len = 3; cp = b0 & 0x0F; min = 0x800; }
        else if ((b0 & 0xF8) == 0xF0) { len = 4; cp = b0 & 0x07; min = 0x10000; }
        else { out += replacementChar; ok = false; ++i; continue; }
        if (i + (std::size_t) len > s.size()) { out += replacementChar; ok = false; ++i; continue; }
        bool good = true;
        for (int k = 1; k < len; ++k)
        {
            const auto b = (unsigned char) s[i + (std::size_t) k];
            if ((b & 0xC0) != 0x80) { good = false; break; }
            cp = (cp << 6) | (b & 0x3F);
        }
        if (! good || cp < min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))
        {
            out += replacementChar; ok = false; ++i; continue;
        }
        out += cp;
        i += (std::size_t) len;
    }
    if (valid) *valid = ok;
    return out;
}

std::string encode (std::u32string_view text)
{
    std::string out;
    out.reserve (text.size());
    for (char32_t c : text)
        appendUtf8 (out, (c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF)) ? replacementChar : c);
    return out;
}

int combiningClass (char32_t cp)
{
    auto it = std::upper_bound (std::begin (cccRanges), std::end (cccRanges), cp, [] (char32_t c, const CccRange& r) { return c < r.first; });
    if (it == std::begin (cccRanges)) return 0;
    --it;
    return (cp >= it->first && cp <= it->last) ? it->ccc : 0;
}

std::u32string nfd (std::u32string_view in)
{
    std::u32string out;
    out.reserve (in.size() + 4);
    for (char32_t c : in) decomposeInto (c, out);
    // Canonical ordering: stable sort of each run of non-starters by combining class.
    std::size_t i = 0;
    while (i < out.size())
    {
        if (combiningClass (out[i]) == 0) { ++i; continue; }
        std::size_t j = i;
        while (j < out.size() && combiningClass (out[j]) != 0) ++j;
        std::stable_sort (out.begin() + (std::ptrdiff_t) i, out.begin() + (std::ptrdiff_t) j,
                          [] (char32_t a, char32_t b) { return combiningClass (a) < combiningClass (b); });
        i = j;
    }
    return out;
}

std::u32string nfc (std::u32string_view in)
{
    const std::u32string d = nfd (in);
    std::u32string out;
    out.reserve (d.size());
    std::ptrdiff_t starter = -1;
    for (char32_t ch : d)
    {
        const int cc = combiningClass (ch);
        if (starter >= 0)
        {
            const bool adjacent = (std::ptrdiff_t) out.size() - 1 == starter;
            const int lastCc = adjacent ? -1 : combiningClass (out.back());
            // Not blocked: adjacent to the starter, or every character in between has a lower non-zero
            // class (canonical ordering makes the last one the highest).
            if (adjacent || (lastCc != 0 && lastCc < cc))
            {
                if (char32_t comp = composePair (out[(std::size_t) starter], ch))
                {
                    out[(std::size_t) starter] = comp;
                    continue;
                }
            }
        }
        if (cc == 0) starter = (std::ptrdiff_t) out.size();
        out += ch;
    }
    return out;
}

std::string nfd (std::string_view utf8) { return encode (nfd (decode (utf8))); }
std::string nfc (std::string_view utf8) { return encode (nfc (decode (utf8))); }

std::u32string caseFold (std::u32string_view in)
{
    std::u32string out;
    out.reserve (in.size());
    for (char32_t c : in)
    {
        if (const auto* e = findMap (foldIndex, c))
            out.append (foldData + e->offset, e->length);
        else
            out += c;
    }
    return out;
}

std::string toAscii (std::string_view utf8, char replacement)
{
    struct Spell { char32_t cp; const char* ascii; };
    static constexpr Spell spelled[] = {
        { 0x00A0, " " }, { 0x00C6, "AE" }, { 0x00D0, "D" }, { 0x00D7, "x" }, { 0x00D8, "O" }, { 0x00DE, "Th" },
        { 0x00DF, "ss" }, { 0x00E6, "ae" }, { 0x00F0, "d" }, { 0x00F8, "o" }, { 0x00FE, "th" }, { 0x0110, "D" },
        { 0x0111, "d" }, { 0x0126, "H" }, { 0x0127, "h" }, { 0x0131, "i" }, { 0x0138, "k" }, { 0x013F, "L" },
        { 0x0140, "l" }, { 0x0141, "L" }, { 0x0142, "l" }, { 0x014A, "NG" }, { 0x014B, "ng" }, { 0x0152, "OE" },
        { 0x0153, "oe" }, { 0x0166, "T" }, { 0x0167, "t" }, { 0x1E9E, "SS" }, { 0x2010, "-" }, { 0x2011, "-" },
        { 0x2012, "-" }, { 0x2013, "-" }, { 0x2014, "-" }, { 0x2018, "'" }, { 0x2019, "'" }, { 0x201C, "\"" },
        { 0x201D, "\"" }, { 0x2026, "..." }, { 0x266D, "b" }, { 0x266F, "#" },
    };
    std::string out;
    for (char32_t c : nfd (decode (utf8)))
    {
        if (c < 0x80) { out += (char) c; continue; }
        if (combiningClass (c) != 0 || (c >= 0x0300 && c <= 0x036F)) continue;   // combining marks
        auto it = std::lower_bound (std::begin (spelled), std::end (spelled), c, [] (const Spell& s, char32_t k) { return s.cp < k; });
        if (it != std::end (spelled) && it->cp == c) out += it->ascii;
        else out += replacement;
    }
    return out;
}

std::size_t utf16Units (std::u32string_view s)
{
    std::size_t n = 0;
    for (char32_t c : s) n += c > 0xFFFF ? 2 : 1;
    return n;
}

std::size_t utf8Bytes (std::u32string_view s)
{
    std::size_t n = 0;
    for (char32_t c : s) n += c < 0x80 ? 1 : c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
    return n;
}

} // namespace sv::exp::unicode
