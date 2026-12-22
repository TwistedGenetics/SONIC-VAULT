#include "sv/virtual/SortKey.h"
#include <cstdint>

namespace sv::virt::sortkey {

namespace {
constexpr std::string_view digits = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
constexpr int base = 62;

int digitValue (char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'Z') return c - 'A' + 10;
    if (c >= 'a' && c <= 'z') return c - 'a' + 36;
    return -1;
}

// Midpoint of two fractions a < b (b empty = 1). Both are valid digit strings; a may be empty (= 0).
// Works digit by digit: skip the common prefix, then take a digit between the first differing digits,
// or keep a's digit and continue below it.
std::string midpoint (std::string_view a, std::string_view b)
{
    std::string out;
    std::size_t i = 0;
    if (! b.empty())
    {
        while (true)
        {
            const int da = i < a.size() ? digitValue (a[i]) : 0;
            const int db = i < b.size() ? digitValue (b[i]) : 0;
            if (da != db || i >= b.size()) break;
            out += b[i];
            ++i;
        }
    }
    const std::string_view ra = i < a.size() ? a.substr (i) : std::string_view();
    const std::string_view rb = (! b.empty() && i < b.size()) ? b.substr (i) : std::string_view();
    const bool openTop = b.empty() || i >= b.size();
    const int da = ra.empty() ? 0 : digitValue (ra[0]);
    const int db = openTop ? base : digitValue (rb[0]);
    if (db - da > 1)
    {
        out += digits[(std::size_t) ((da + db) / 2)];
        return out;
    }
    // Adjacent first digits (db == da + 1).
    if (! openTop && rb.size() > 1)
    {
        out += rb[0];                 // rb[0] alone is above a's remainder and below rb
        return out;
    }
    out += digits[(std::size_t) da];
    return out + midpoint (ra.empty() ? std::string_view() : ra.substr (1), std::string_view());
}

// Compares two digit strings as fractions (trailing zeros do not count).
int compareFractions (std::string_view a, std::string_view b)
{
    const std::size_t n = std::max (a.size(), b.size());
    for (std::size_t i = 0; i < n; ++i)
    {
        const int da = i < a.size() ? digitValue (a[i]) : 0;
        const int db = i < b.size() ? digitValue (b[i]) : 0;
        if (da != db) return da < db ? -1 : 1;
    }
    return 0;
}
} // namespace

bool valid (std::string_view key)
{
    if (key.empty()) return false;
    for (char c : key) if (digitValue (c) < 0) return false;
    return true;
}

std::optional<std::string> between (std::string_view lo, std::string_view hi)
{
    if (! lo.empty() && ! valid (lo)) return std::nullopt;
    if (! hi.empty() && ! valid (hi)) return std::nullopt;
    if (! hi.empty())
    {
        if (compareFractions (lo, hi) >= 0) return std::nullopt;
        if (lo >= hi) return std::nullopt;           // byte order must agree (it does for valid keys)
    }
    std::string key = midpoint (lo, hi);
    // Defensive: the result must sort strictly between the bounds in byte order and as a fraction.
    if (key.empty() || ! valid (key)) return std::nullopt;
    if (! lo.empty() && ! (std::string_view (key) > lo && compareFractions (lo, key) < 0)) return std::nullopt;
    if (! hi.empty() && ! (std::string_view (key) < hi && compareFractions (key, hi) < 0)) return std::nullopt;
    return key;
}

std::optional<std::vector<std::string>> betweenMany (std::string_view lo, std::string_view hi, std::size_t n)
{
    std::vector<std::string> out;
    if (n == 0) return out;
    auto mid = between (lo, hi);
    if (! mid) return std::nullopt;
    const std::size_t left = (n - 1) / 2;
    auto a = betweenMany (lo, *mid, left);
    auto b = betweenMany (*mid, hi, n - 1 - left);
    if (! a || ! b) return std::nullopt;
    out.reserve (n);
    out.insert (out.end(), a->begin(), a->end());
    out.push_back (*mid);
    out.insert (out.end(), b->begin(), b->end());
    return out;
}

std::vector<std::string> spread (std::size_t n)
{
    std::vector<std::string> keys;
    if (n == 0) return keys;
    // Smallest width w with 62^w > n, so the n keys i * 62^w / (n + 1) are distinct and non-zero.
    int w = 1;
    std::uint64_t span = base;
    while (span <= n + 1 && w < 10) { span *= base; ++w; }
    keys.reserve (n);
    for (std::size_t i = 1; i <= n; ++i)
    {
        // span < 62 (n + 2), so span * i fits in 64 bits for any sibling count this app can hold.
        std::uint64_t v = span * (std::uint64_t) i / (std::uint64_t) (n + 1);
        std::string k ((std::size_t) w, '0');
        for (int p = w - 1; p >= 0; --p) { k[(std::size_t) p] = digits[(std::size_t) (v % base)]; v /= base; }
        while (k.size() > 1 && k.back() == '0') k.pop_back();
        keys.push_back (k);
    }
    return keys;
}

} // namespace sv::virt::sortkey
