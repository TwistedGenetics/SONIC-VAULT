#include "sv/breaks/Exact.h"
#include <limits>
#include <numeric>

namespace sv::breaks {

namespace {
struct Wide { std::uint64_t high = 0, low = 0; };

/** a x b in 128 bits, without a compiler's own 128-bit type (MSVC has none). */
Wide multiply (std::uint64_t a, std::uint64_t b)
{
    const std::uint64_t mask = 0xFFFFFFFFull;
    const std::uint64_t al = a & mask, ah = a >> 32, bl = b & mask, bh = b >> 32;
    const std::uint64_t ll = al * bl, lh = al * bh, hl = ah * bl, hh = ah * bh;
    const std::uint64_t mid = (ll >> 32) + (lh & mask) + (hl & mask);
    return { hh + (lh >> 32) + (hl >> 32) + (mid >> 32), (mid << 32) | (ll & mask) };
}

/** w / d for 0 < d < 2^63; false when the quotient does not fit 64 bits. */
bool divide (Wide w, std::uint64_t d, std::uint64_t& quotient, std::uint64_t& rest)
{
    if (w.high >= d) return false;
    std::uint64_t r = w.high, q = 0;
    for (int bit = 63; bit >= 0; --bit)
    {
        r = (r << 1) | ((w.low >> bit) & 1u);     // r < d < 2^63 before, so nothing is lost
        q <<= 1;
        if (r >= d) { r -= d; q |= 1u; }
    }
    quotient = q;
    rest = r;
    return true;
}

constexpr std::uint64_t most = (std::uint64_t) std::numeric_limits<std::int64_t>::max();
} // namespace

std::optional<Fraction> fraction (std::int64_t a, std::int64_t b)
{
    if (a < 0 || b <= 0) return std::nullopt;
    const auto g = std::gcd (a, b);
    return Fraction { a / g, b / g };
}

std::optional<Fraction> times (Fraction a, Fraction b)
{
    // both are reduced; taking out the crosswise factors first keeps the products small and the result reduced
    const auto x = std::gcd (a.num, b.den), y = std::gcd (b.num, a.den);
    const Wide n = multiply ((std::uint64_t) (a.num / x), (std::uint64_t) (b.num / y));
    const Wide d = multiply ((std::uint64_t) (a.den / y), (std::uint64_t) (b.den / x));
    if (n.high || d.high || n.low > most || d.low > most) return std::nullopt;
    return Fraction { (std::int64_t) n.low, (std::int64_t) d.low };
}

std::optional<Fraction> over (Fraction a, Fraction b)
{
    if (b.num <= 0) return std::nullopt;
    return times (a, Fraction { b.den, b.num });
}

bool less (Fraction a, Fraction b)
{
    const Wide l = multiply ((std::uint64_t) a.num, (std::uint64_t) b.den), r = multiply ((std::uint64_t) b.num, (std::uint64_t) a.den);
    return l.high != r.high ? l.high < r.high : l.low < r.low;
}

std::optional<std::int64_t> roundedTimes (std::int64_t k, Fraction f, Rounding rounding)
{
    if (k < 0 || f.num < 0 || f.den <= 0) return std::nullopt;
    std::uint64_t q = 0, r = 0;
    const auto d = (std::uint64_t) f.den;
    if (! divide (multiply ((std::uint64_t) k, (std::uint64_t) f.num), d, q, r)) return std::nullopt;
    const std::uint64_t toNext = d - r;           // r < d: compare r with d - r, no doubling
    if (r > toNext || (r == toNext && (rounding == Rounding::halfUp || (q & 1u)))) ++q;
    if (q > most) return std::nullopt;
    return (std::int64_t) q;
}

} // namespace sv::breaks
