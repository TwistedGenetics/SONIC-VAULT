#include "sv/recipe/NumberText.h"
#include <charconv>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>

namespace sv::recipe {

namespace {

// d.ddd (p significant digits, correctly rounded) and the decimal exponent, for x > 0.
// Uses the C++ stream in the classic locale; std::to_chars for double needs macOS 13.3, and D-05 is
// macOS 13.0, so one portable path is used everywhere.
void scientific (double x, int p, std::string& digits, int& exponent)
{
    std::ostringstream o;
    o.imbue (std::locale::classic());
    o << std::scientific << std::setprecision (p - 1) << x;
    const std::string s = o.str();
    digits.clear();
    std::size_t i = 0;
    for (; i < s.size() && s[i] != 'e' && s[i] != 'E'; ++i)
        if (s[i] >= '0' && s[i] <= '9') digits += s[i];
    exponent = 0;
    if (i < s.size())
    {
        ++i;
        bool negative = false;
        if (i < s.size() && (s[i] == '+' || s[i] == '-')) { negative = s[i] == '-'; ++i; }
        for (; i < s.size(); ++i) exponent = exponent * 10 + (s[i] - '0');
        if (negative) exponent = -exponent;
    }
}

std::string sciText (const std::string& digits, int exponent)
{
    std::string s (1, digits[0]);
    if (digits.size() > 1) { s += '.'; s.append (digits, 1); }
    s += 'e';
    s += std::to_string (exponent);
    return s;
}

bool readsBackAs (const std::string& digits, int exponent, double x)
{
    const auto back = parseDouble (sciText (digits, exponent));
    return back && *back == x;
}

// Next decimal with the same number of digits, upwards (carry may add a digit: 99 -> 100).
void incrementDigits (std::string& digits, int& exponent)
{
    int k = (int) digits.size() - 1;
    while (k >= 0 && digits[(std::size_t) k] == '9') { digits[(std::size_t) k] = '0'; --k; }
    if (k >= 0) { ++digits[(std::size_t) k]; return; }
    digits.insert (digits.begin(), '1');
    digits.pop_back();
    ++exponent;
}

} // namespace

std::optional<double> parseDouble (std::string_view lexeme)
{
    if (lexeme.empty()) return std::nullopt;
    std::istringstream in { std::string (lexeme) };
    in.imbue (std::locale::classic());
    double d = 0;
    in >> d;
    if (in.fail() || ! in.eof() || ! std::isfinite (d)) return std::nullopt;
    return d;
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

    // Shortest digit count that reads back exactly. The correctly rounded p-digit decimal is the
    // nearest one; at a power of two the interval that reads back is narrower below than above, so
    // the next p-digit decimal upwards can read back when the nearest does not (CPython's repr, after
    // David Gay's dtoa mode 0, picks it).
    std::string digits;
    int exponent = 0;
    for (int p = 1; p <= 17; ++p)
    {
        scientific (a, p, digits, exponent);
        if (readsBackAs (digits, exponent, a)) break;
        std::string up = digits;
        int upExponent = exponent;
        incrementDigits (up, upExponent);
        if (readsBackAs (up, upExponent, a)) { digits = up; exponent = upExponent; break; }
    }
    while (digits.size() > 1 && digits.back() == '0') digits.pop_back();

    std::string out = negative ? "-" : "";
    const int decpt = exponent + 1;   // digits[0] is in front of the point when decpt == 1
    const int n = (int) digits.size();
    if (decpt <= -4 || decpt > 16)
    {
        out += digits[0];
        if (n > 1) { out += '.'; out.append (digits, 1); }
        out += 'e';
        out += exponent < 0 ? '-' : '+';
        const int e = std::abs (exponent);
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

} // namespace sv::recipe
