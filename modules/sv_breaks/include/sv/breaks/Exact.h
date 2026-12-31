#pragma once
// Exact fractions for tempo and places (BREAK-WORKFLOW-SPEC.md). Whole-number arithmetic only: the same on
// every machine, and no drift. Products use 128 bits inside; a result that does not fit is refused, never wrapped.
#include <cstdint>
#include <optional>

namespace sv::breaks {

/** num / den, reduced, den > 0. Everything in this module is positive or zero. */
struct Fraction
{
    std::int64_t num = 0, den = 1;
    bool operator== (const Fraction&) const = default;
    /** For showing only. */
    double toDouble() const { return (double) num / (double) den; }
};

/** Reduced a / b; nullopt when a < 0 or b <= 0. */
std::optional<Fraction> fraction (std::int64_t a, std::int64_t b);
/** a x b and a / b, exact; nullopt when it does not fit 64 bits, or b is 0. */
std::optional<Fraction> times (Fraction a, Fraction b);
std::optional<Fraction> over (Fraction a, Fraction b);
/** Less than, exact. */
bool less (Fraction a, Fraction b);

/** What happens to an exact half. halfUp: grid lines and ticks (as the editor's beat grid and equal slices do).
    halfEven: places at another tempo (tg.slicefit's rule). */
enum class Rounding { halfUp, halfEven };
/** round (k x f), k >= 0, calculated exactly; nullopt when it does not fit. */
std::optional<std::int64_t> roundedTimes (std::int64_t k, Fraction f, Rounding);

} // namespace sv::breaks
