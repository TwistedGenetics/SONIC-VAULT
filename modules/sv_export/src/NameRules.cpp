#include "sv/export/NameRules.h"
#include "sv/export/Unicode.h"

#include <algorithm>
#include <array>
#include <cctype>

namespace sv::exp {

namespace {
const std::u32string fatForbidden = U"\"*/:<>?\\|";

bool isControl (char32_t c) { return c < 0x20 || c == 0x7F || (c >= 0x80 && c <= 0x9F); }

std::string asciiUpper (std::string_view s)
{
    std::string r (s);
    for (auto& c : r) c = (char) std::toupper ((unsigned char) c);
    return r;
}

bool isWindowsReserved (std::string_view stem)
{
    static const std::array<const char*, 4> plain { "CON", "PRN", "AUX", "NUL" };
    const auto u = asciiUpper (stem);
    for (auto* p : plain) if (u == p) return true;
    if (u.size() == 4 && (u.compare (0, 3, "COM") == 0 || u.compare (0, 3, "LPT") == 0) && u[3] >= '1' && u[3] <= '9') return true;
    return false;
}
} // namespace

bool isWindowsDeviceName (std::string_view component)
{
    auto stem = component.substr (0, component.find ('.'));
    while (! stem.empty() && stem.back() == ' ') stem.remove_suffix (1);
    return isWindowsReserved (stem);
}

const char* targetFsName (TargetFs fs)
{
    switch (fs)
    {
        case TargetFs::apfs:    return "apfs";
        case TargetFs::hfsPlus: return "hfs+";
        case TargetFs::exfat:   return "exfat";
        case TargetFs::fat32:   return "fat32";
        case TargetFs::ntfs:    return "ntfs";
        case TargetFs::ext4:    return "ext4";
    }
    return "?";
}

bool parseTargetFs (std::string_view s, TargetFs& out)
{
    for (auto fs : { TargetFs::apfs, TargetFs::hfsPlus, TargetFs::exfat, TargetFs::fat32, TargetFs::ntfs, TargetFs::ext4 })
        if (s == targetFsName (fs)) { out = fs; return true; }
    return false;
}

NameRules NameRules::forFs (TargetFs fs)
{
    NameRules r;
    r.fs = fs;
    switch (fs)
    {
        case TargetFs::apfs:
            r.maxNameUtf8Bytes = 255; r.caseInsensitive = true; r.forbidden = U"/:";
            break;
        case TargetFs::hfsPlus:
            r.maxNameUtf8Bytes = 0; r.maxNameUtf16Units = 255; r.caseInsensitive = true; r.forbidden = U"/:";
            break;
        case TargetFs::exfat:
        case TargetFs::fat32:
        case TargetFs::ntfs:
            r.maxNameUtf8Bytes = 0; r.maxNameUtf16Units = 255; r.caseInsensitive = true; r.forbidden = fatForbidden;
            r.stripTrailingDotsAndSpaces = true; r.windowsReservedNames = true;
            break;
        case TargetFs::ext4:
            r.maxNameUtf8Bytes = 255; r.caseInsensitive = false; r.forbidden = U"/";
            break;
    }
    return r;
}

CleanName sanitiseComponent (std::string_view utf8, const NameRules& rules)
{
    CleanName out;
    bool valid = true;
    std::u32string s = unicode::nfc (unicode::decode (utf8, &valid));
    if (! valid) out.notes.push_back ("invalid UTF-8 replaced");

    if (rules.charset == Charset::ascii)
    {
        const std::string before = unicode::encode (s);
        const std::string ascii = unicode::toAscii (before, rules.replacement);
        if (ascii != before) out.notes.push_back ("transliterated to ASCII");
        s = unicode::decode (ascii);
    }

    std::u32string t;
    t.reserve (s.size());
    bool removedControl = false, replaced = false;
    for (char32_t c : s)
    {
        if (isControl (c)) { removedControl = true; continue; }
        if (c == U'/' || rules.forbidden.find (c) != std::u32string::npos) { t += (char32_t) rules.replacement; replaced = true; continue; }
        if (rules.spacesToUnderscores && c == U' ') { t += U'_'; continue; }
        t += c;
    }
    if (removedControl) out.notes.push_back ("control characters removed");
    if (replaced) out.notes.push_back ("characters not allowed on the target replaced");

    auto trimSpaces = [&]
    {
        while (! t.empty() && t.front() == U' ') t.erase (t.begin());
        while (! t.empty() && t.back() == U' ') t.pop_back();
    };
    trimSpaces();
    if (rules.noLeadingDot && ! t.empty() && t.front() == U'.')
    {
        while (! t.empty() && (t.front() == U'.' || t.front() == U' ')) t.erase (t.begin());
        out.notes.push_back ("leading dots removed");
    }
    if (rules.stripTrailingDotsAndSpaces)
    {
        bool stripped = false;
        while (! t.empty() && (t.back() == U'.' || t.back() == U' ')) { t.pop_back(); stripped = true; }
        if (stripped) out.notes.push_back ("trailing dots removed");
    }
    trimSpaces();
    if (t.empty() || t == U"." || t == U"..")
    {
        t = U"untitled";
        out.notes.push_back ("empty name replaced by 'untitled'");
    }
    std::string text = unicode::encode (t);
    if (rules.windowsReservedNames)
    {
        const auto dot = text.find ('.');
        const std::string stem = text.substr (0, dot);
        if (isWindowsReserved (stem))
        {
            text.insert (stem.size(), 1, rules.replacement);
            out.notes.push_back ("reserved device name changed");
        }
    }
    out.text = std::move (text);
    return out;
}

namespace {
bool withinLimits (std::u32string_view all, std::u32string_view charCounted, const NameRules& r)
{
    if (r.maxNameUtf8Bytes && unicode::utf8Bytes (all) > r.maxNameUtf8Bytes) return false;
    if (r.maxNameUtf16Units && unicode::utf16Units (all) > r.maxNameUtf16Units) return false;
    if (r.maxNameChars && charCounted.size() > r.maxNameChars) return false;
    return true;
}
} // namespace

bool componentFits (std::string_view name, const NameRules& r)
{
    const auto u = unicode::nfc (unicode::decode (name));
    std::u32string_view counted = u;
    if (! r.charLimitIncludesExtension)
        if (auto dot = u.rfind (U'.'); dot != std::u32string::npos && dot > 0) counted = std::u32string_view (u).substr (0, dot);
    return withinLimits (u, counted, r);
}

std::string fitComponent (std::string_view stem, std::string_view suffix, std::string_view extension, const NameRules& r, bool* fits)
{
    std::u32string st = unicode::nfc (unicode::decode (stem));
    const std::u32string su = unicode::nfc (unicode::decode (suffix));
    const std::u32string ex = unicode::nfc (unicode::decode (extension));
    auto check = [&]
    {
        const std::u32string all = st + su + ex;
        const std::u32string counted = r.charLimitIncludesExtension ? all : st + su;
        return withinLimits (all, counted, r);
    };
    bool ok = check();
    bool shortened = false;
    while (! ok && st.size() > 1)
    {
        // Drop the last grapheme-like cluster: trailing combining marks with their base.
        while (st.size() > 1 && unicode::combiningClass (st.back()) != 0) st.pop_back();
        st.pop_back();
        shortened = true;
        ok = check();
    }
    if (shortened)
    {
        // A cut can leave separators or spaces dangling before the suffix or extension.
        while (st.size() > 1 && (st.back() == U' ' || st.back() == U'_' || st.back() == U'-' || st.back() == U'.')) st.pop_back();
        ok = check();
    }
    if (fits) *fits = ok;
    return unicode::encode (st + su + ex);
}

std::string collisionKey (std::string_view name, const NameRules& r)
{
    auto d = unicode::nfd (unicode::decode (name));
    if (r.caseInsensitive) d = unicode::nfd (unicode::caseFold (d));
    return unicode::encode (d);
}

std::size_t pathUtf16Units (std::string_view relativePath)
{
    return unicode::utf16Units (unicode::decode (relativePath));
}

} // namespace sv::exp
