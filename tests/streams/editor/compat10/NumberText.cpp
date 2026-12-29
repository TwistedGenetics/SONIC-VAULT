// KEPT COPY, do not edit: modules/sv_recipe/src/NumberText.cpp of commit 6b1e3487 (recipe schema 1.0), made by tools/make_compat10.py.
#include "compat10/NumberText.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstring>
#include <vector>

// Platform independence. The canonical writer and reader use exact integer arithmetic only, never the C
// or C++ library's conversions, because those differ between platforms: libc++'s stream extraction sets
// failbit for subnormal values (strtod reports ERANGE for them), which made macOS fall back to 17 digits
// for every subnormal (PR #5 matrix run 46794862902); std::to_chars for double needs macOS 13.3 and
// D-05 is 13.0. Both directions are exact and correctly rounded (ties to even), so the output depends
// only on the IEEE-754 bit pattern, on every platform.

namespace sv::recipe10 {

namespace {

// ------------------------------------------------------------------ exact unsigned big integers
// Little-endian base-2^32 limbs, no leading zero limbs (zero is the empty vector).
using Big = std::vector<std::uint32_t>;

void trim (Big& a)
{
    while (! a.empty() && a.back() == 0) a.pop_back();
}

Big fromU64 (std::uint64_t v)
{
    Big a;
    for (; v != 0; v >>= 32) a.push_back ((std::uint32_t) v);
    return a;
}

// a = a * m + add (m > 0).
void mulAdd (Big& a, std::uint32_t m, std::uint32_t add)
{
    std::uint64_t carry = add;
    for (auto& limb : a)
    {
        const std::uint64_t t = (std::uint64_t) limb * m + carry;
        limb = (std::uint32_t) t;
        carry = t >> 32;
    }
    if (carry != 0) a.push_back ((std::uint32_t) carry);
}

// a *= base^n for base 5 or 10.
void mulPow (Big& a, std::uint32_t base, std::int64_t n)
{
    const std::uint32_t step = base == 5 ? 1220703125u : 1000000000u;   // 5^13, 10^9: the largest that fit
    const std::int64_t stepN = base == 5 ? 13 : 9;
    for (; n >= stepN; n -= stepN) mulAdd (a, step, 0);
    std::uint32_t rest = 1;
    for (; n > 0; --n) rest *= base;
    if (rest != 1) mulAdd (a, rest, 0);
}

std::int64_t bitLength (const Big& a)
{
    if (a.empty()) return 0;
    std::int64_t b = 0;
    for (std::uint32_t top = a.back(); top != 0; top >>= 1) ++b;
    return (std::int64_t) (a.size() - 1) * 32 + b;
}

void shiftLeft (Big& a, std::int64_t bits)
{
    if (a.empty() || bits <= 0) return;
    const int r = (int) (bits % 32);
    if (r != 0)
    {
        std::uint32_t carry = 0;
        for (auto& limb : a)
        {
            const std::uint32_t next = limb >> (32 - r);
            limb = (limb << r) | carry;
            carry = next;
        }
        if (carry != 0) a.push_back (carry);
    }
    a.insert (a.begin(), (std::size_t) (bits / 32), 0u);
}

// a >>= bits; returns true when a nonzero bit was shifted out.
bool shiftRight (Big& a, std::int64_t bits)
{
    if (bits <= 0) return false;
    const std::size_t words = (std::size_t) (bits / 32);
    const int r = (int) (bits % 32);
    bool lost = false;
    for (std::size_t i = 0; i < std::min (words, a.size()); ++i) lost = lost || a[i] != 0;
    if (words >= a.size()) { a.clear(); return lost; }
    a.erase (a.begin(), a.begin() + (std::ptrdiff_t) words);
    if (r != 0)
    {
        lost = lost || (a[0] & ((1u << r) - 1)) != 0;
        for (std::size_t i = 0; i < a.size(); ++i)
        {
            a[i] >>= r;
            if (i + 1 < a.size()) a[i] |= a[i + 1] << (32 - r);
        }
    }
    trim (a);
    return lost;
}

int compare (const Big& a, const Big& b)
{
    if (a.size() != b.size()) return a.size() < b.size() ? -1 : 1;
    for (std::size_t i = a.size(); i-- > 0;)
        if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
    return 0;
}

// a -= b, for a >= b.
void subtract (Big& a, const Big& b)
{
    std::int64_t borrow = 0;
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        const std::int64_t t = (std::int64_t) a[i] - borrow - (i < b.size() ? (std::int64_t) b[i] : 0);
        borrow = t < 0 ? 1 : 0;
        a[i] = (std::uint32_t) (t + borrow * 4294967296LL);
    }
    trim (a);
}

std::uint64_t toU64 (const Big& a)   // a < 2^64
{
    std::uint64_t v = 0;
    for (std::size_t i = a.size(); i-- > 0;) v = (v << 32) | a[i];
    return v;
}

std::string toDecimal (Big a)   // a > 0
{
    std::vector<std::uint32_t> chunks;   // base 10^9, least significant first
    while (! a.empty())
    {
        std::uint64_t rem = 0;
        for (std::size_t i = a.size(); i-- > 0;)
        {
            const std::uint64_t cur = (rem << 32) | a[i];
            a[i] = (std::uint32_t) (cur / 1000000000u);
            rem = cur % 1000000000u;
        }
        trim (a);
        chunks.push_back ((std::uint32_t) rem);
    }
    std::string s = std::to_string (chunks.back());
    for (std::size_t i = chunks.size() - 1; i-- > 0;)
    {
        const std::string part = std::to_string (chunks[i]);
        s.append (9 - part.size(), '0');
        s += part;
    }
    return s;
}

// ------------------------------------------------------------------ binary rounding
constexpr std::uint64_t exponentMask = 0x7FF0000000000000ull;

double fromBits (std::uint64_t bits)
{
    double d;
    std::memcpy (&d, &bits, sizeof d);
    return d;
}

/* The double nearest to m * 2^e2 (ties to even), where sticky means the exact value is a little larger
   than m * 2^e2 (by less than 2^e2). m > 0. Callers pass m with at least 63 bits whenever sticky is set,
   so the bits dropped below the quantum always include the rounding bit. nullopt on overflow. */
std::optional<double> roundToDouble (bool negative, std::uint64_t m, std::int64_t e2, bool sticky)
{
    std::int64_t length = 0;
    for (std::uint64_t t = m; t != 0; t >>= 1) ++length;
    const std::int64_t top = length - 1 + e2;   // m * 2^e2 is in [2^top, 2^(top + 1))
    if (top >= 1024) return std::nullopt;
    const std::int64_t quantum = std::max<std::int64_t> (top - 52, -1074);   // exponent of one ulp
    const std::int64_t drop = quantum - e2;
    std::uint64_t kept = 0;
    if (drop <= 0)
    {
        kept = m << (-drop);   // exact (fewer than 54 bits)
    }
    else
    {
        bool half = false, rest = sticky;
        if (drop > 64) rest = rest || m != 0;
        else
        {
            kept = drop == 64 ? 0 : m >> drop;
            half = ((m >> (drop - 1)) & 1u) != 0;
            if (drop >= 2) rest = rest || (m & ((std::uint64_t (1) << (drop - 1)) - 1)) != 0;
        }
        if (half && (rest || (kept & 1u) != 0)) ++kept;
    }
    // kept is below 2^53 (2^53 after a carry): one formula covers subnormal, normal and the carry.
    const std::uint64_t bits = kept == 0 ? 0 : ((std::uint64_t) (quantum + 1074) << 52) + kept;
    if (bits >= exponentMask) return std::nullopt;
    return fromBits (bits | (negative ? 0x8000000000000000ull : 0));
}

// ------------------------------------------------------------------ decimal text
// x > 0 finite: the exact decimal digits of x (no leading zeros) and x's decimal exponent, so that
// x = 0.d1 d2 d3 ... * 10^(exponent + 1) = d1.d2d3... * 10^exponent.
void exactDecimal (double x, std::string& digits, std::int64_t& exponent)
{
    std::uint64_t bits;
    std::memcpy (&bits, &x, sizeof bits);
    const int biased = (int) ((bits >> 52) & 0x7FF);
    std::uint64_t m = bits & ((std::uint64_t (1) << 52) - 1);
    std::int64_t e = -1074;
    if (biased != 0) { m |= std::uint64_t (1) << 52; e = biased - 1075; }
    Big a = fromU64 (m);
    std::int64_t scale = 0;   // x = a * 10^scale
    if (e >= 0) shiftLeft (a, e);
    else { mulPow (a, 5, -e); scale = e; }   // m * 2^e = m * 5^-e / 10^-e
    digits = toDecimal (a);
    exponent = (std::int64_t) digits.size() - 1 + scale;
}

// Next decimal with the same number of digits, upwards (carry may add a digit: 99 -> 100).
void incrementDigits (std::string& digits, std::int64_t& exponent)
{
    int k = (int) digits.size() - 1;
    while (k >= 0 && digits[(std::size_t) k] == '9') { digits[(std::size_t) k] = '0'; --k; }
    if (k >= 0) { ++digits[(std::size_t) k]; return; }
    digits.insert (digits.begin(), '1');
    digits.pop_back();
    ++exponent;
}

// The p-digit decimal nearest to the exact expansion, ties to even (what printf's %.*e gives in the
// default rounding mode on a correctly rounding C library).
void roundDigits (const std::string& exact, std::int64_t exactExponent, int p, std::string& digits, std::int64_t& exponent)
{
    exponent = exactExponent;
    if ((int) exact.size() <= p) { digits = exact; return; }
    digits = exact.substr (0, (std::size_t) p);
    const char next = exact[(std::size_t) p];
    const bool rest = exact.find_first_not_of ('0', (std::size_t) p + 1) != std::string::npos;
    const bool odd = ((digits.back() - '0') & 1) != 0;
    if (next > '5' || (next == '5' && (rest || odd))) incrementDigits (digits, exponent);
}

std::string sciText (const std::string& digits, std::int64_t exponent)
{
    std::string s (1, digits[0]);
    if (digits.size() > 1) { s += '.'; s.append (digits, 1); }
    s += 'e';
    s += std::to_string (exponent);
    return s;
}

bool readsBackAs (const std::string& digits, std::int64_t exponent, double x)
{
    const auto back = parseDouble (sciText (digits, exponent));
    return back && *back == x;
}

} // namespace

std::optional<double> parseDouble (std::string_view s)
{
    // JSON grammar only: -? (0 | [1-9][0-9]*) (. [0-9]+)? ([eE] [+-]? [0-9]+)?
    std::size_t i = 0;
    const auto digitAt = [&] (std::size_t k) { return k < s.size() && s[k] >= '0' && s[k] <= '9'; };
    const bool negative = i < s.size() && s[i] == '-';
    if (negative) ++i;
    if (! digitAt (i)) return std::nullopt;
    std::string digits;   // integer and fraction digits
    std::int64_t fractionDigits = 0;
    if (s[i] == '0') { ++i; if (digitAt (i)) return std::nullopt; }
    else while (digitAt (i)) digits += s[i++];
    if (i < s.size() && s[i] == '.')
    {
        ++i;
        if (! digitAt (i)) return std::nullopt;
        for (; digitAt (i); ++i, ++fractionDigits) digits += s[i];
    }
    std::int64_t exponent = 0;
    if (i < s.size() && (s[i] == 'e' || s[i] == 'E'))
    {
        ++i;
        bool negativeExponent = false;
        if (i < s.size() && (s[i] == '+' || s[i] == '-')) { negativeExponent = s[i] == '-'; ++i; }
        if (! digitAt (i)) return std::nullopt;
        for (; digitAt (i); ++i)
            if (exponent < 1000000000) exponent = exponent * 10 + (s[i] - '0');   // saturates far outside the range
        if (negativeExponent) exponent = -exponent;
    }
    if (i != s.size()) return std::nullopt;

    // value = D * 10^q, D without leading or trailing zeros
    const std::size_t first = digits.find_first_not_of ('0');
    if (first == std::string::npos) return negative ? -0.0 : 0.0;
    digits.erase (0, first);
    std::int64_t q = exponent - fractionDigits;
    while (digits.back() == '0') { digits.pop_back(); ++q; }
    const std::int64_t n = (std::int64_t) digits.size();
    if (n + q - 1 >= 309) return std::nullopt;                // >= 1e309: overflow
    if (n + q <= -324) return negative ? -0.0 : 0.0;           // < 1e-324, below half the smallest subnormal

    Big d;
    for (std::size_t k = 0; k < digits.size(); k += 9)
    {
        const std::size_t len = std::min<std::size_t> (9, digits.size() - k);
        std::uint32_t chunk = 0, scale = 1;
        for (std::size_t j = 0; j < len; ++j) { chunk = chunk * 10 + (std::uint32_t) (digits[k + j] - '0'); scale *= 10; }
        mulAdd (d, scale, chunk);
    }

    if (q >= 0)
    {
        mulPow (d, 10, q);
        const std::int64_t length = bitLength (d);
        const std::int64_t shift = std::max<std::int64_t> (0, length - 64);
        const bool sticky = shiftRight (d, shift);   // keeps the top 64 bits
        return roundToDouble (negative, toU64 (d), shift, sticky);
    }

    // D / 10^-q: a 63- or 64-bit quotient Q = floor (D * 2^t / P) by restoring division, the remainder
    // as the sticky bit. With D in [2^(a-1), 2^a) and P in [2^(b-1), 2^b), t = 63 - a + b puts Q in
    // [2^62, 2^64).
    Big p { 1 };
    mulPow (p, 10, -q);
    const std::int64_t t = 63 - bitLength (d) + bitLength (p);
    if (t >= 0) shiftLeft (d, t); else shiftLeft (p, -t);
    shiftLeft (p, 63);
    std::uint64_t quotient = 0;
    for (int bit = 63; bit >= 0; --bit)
    {
        if (compare (d, p) >= 0) { subtract (d, p); quotient |= std::uint64_t (1) << bit; }
        shiftRight (p, 1);
    }
    return roundToDouble (negative, quotient, -t, ! d.empty());
}

std::optional<std::int64_t> parseInteger (std::string_view lexeme)
{
    if (lexeme.find_first_of (".eE") == std::string_view::npos)
    {
        std::int64_t v = 0;
        const auto r = std::from_chars (lexeme.data(), lexeme.data() + lexeme.size(), v);
        if (r.ec != std::errc() || r.ptr != lexeme.data() + lexeme.size()) return std::nullopt;
        return v;
    }
    const auto d = parseDouble (lexeme);
    constexpr double limit = 9007199254740992.0;   // 2^53: every integer up to here is exact
    if (! d || std::floor (*d) != *d || std::abs (*d) > limit) return std::nullopt;
    return (std::int64_t) *d;
}

std::string canonicalInteger (std::int64_t x) { return std::to_string (x); }

std::string canonicalNumber (double x)
{
    if (! std::isfinite (x)) return {};
    if (x == 0) return "0.0";   // also -0.0
    const bool negative = x < 0;
    const double a = std::abs (x);

    std::string exact;
    std::int64_t exactExponent = 0;
    exactDecimal (a, exact, exactExponent);

    // Shortest digit count that reads back exactly. The correctly rounded p-digit decimal is the
    // nearest one; at a power of two the interval that reads back is narrower below than above, so
    // the next p-digit decimal upwards can read back when the nearest does not (CPython's repr, after
    // David Gay's dtoa mode 0, picks it). 17 digits always read back.
    std::string digits;
    std::int64_t exponent = 0;
    for (int p = 1; p <= 17; ++p)
    {
        roundDigits (exact, exactExponent, p, digits, exponent);
        if (readsBackAs (digits, exponent, a)) break;
        std::string up = digits;
        std::int64_t upExponent = exponent;
        incrementDigits (up, upExponent);
        if (readsBackAs (up, upExponent, a)) { digits = up; exponent = upExponent; break; }
    }
    while (digits.size() > 1 && digits.back() == '0') digits.pop_back();

    std::string out = negative ? "-" : "";
    const std::int64_t decpt = exponent + 1;   // digits[0] is in front of the point when decpt == 1
    const std::int64_t n = (std::int64_t) digits.size();
    if (decpt <= -4 || decpt > 16)
    {
        out += digits[0];
        if (n > 1) { out += '.'; out.append (digits, 1); }
        out += 'e';
        out += exponent < 0 ? '-' : '+';
        const std::int64_t e = exponent < 0 ? -exponent : exponent;
        if (e < 10) out += '0';
        out += std::to_string (e);
    }
    else if (decpt <= 0)
    {
        out += "0.";
        out.append ((std::size_t) -decpt, '0');
        out += digits;
    }
    else if (decpt < n)
    {
        out.append (digits, 0, (std::size_t) decpt);
        out += '.';
        out.append (digits, (std::size_t) decpt);
    }
    else
    {
        out += digits;
        out.append ((std::size_t) (decpt - n), '0');
        out += ".0";
    }
    return out;
}

} // namespace sv::recipe10
