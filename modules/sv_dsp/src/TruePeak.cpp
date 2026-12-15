#include "sv/dsp/TruePeak.h"
#include "sv/dsp/DetMath.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace sv::dsp {

namespace {

constexpr int factor = 4, taps = 97, centre = 48, perPhase = 25;

// I0 by its power series (only + * /), for the Kaiser window.
double besselI0 (double x)
{
    double sum = 1, term = 1;
    const double q = x * x / 4;
    for (int k = 1; k < 60; ++k) { term *= q / ((double) k * (double) k); sum += term; }
    return sum;
}

struct Interpolator
{
    // Output time i + p/4 (p = 1..3) = sum over taps of h[p][k] * x[i - offset[p][k]]. Prototype tap n
    // sits at time (n - centre) / 4 input samples; it contributes to phase p from input sample
    // m = i - (n - centre - p) / 4, which needs n = centre + p (mod 4).
    std::array<std::array<double, perPhase>, factor> h {};
    std::array<std::array<int, perPhase>, factor> offset {};
    std::array<int, factor> count {};
    Interpolator()
    {
        constexpr double beta = 8.0;
        const double i0beta = besselI0 (beta);
        std::array<double, taps> proto {};
        for (int n = 0; n < taps; ++n)
        {
            const double t = (double) (n - centre) / factor;                       // in input samples
            const double sinc = n == centre ? 1.0 : det::sinQuarter (det::pi * t) / (det::pi * t);
            const double r = (double) (n - centre) / centre;
            const double w = besselI0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / i0beta;
            proto[(std::size_t) n] = sinc * w;
        }
        for (int p = 1; p < factor; ++p)
        {
            double sum = 0;
            int c = 0;
            for (int n = (centre + p) % factor; n < taps; n += factor)
            {
                h[(std::size_t) p][(std::size_t) c] = proto[(std::size_t) n];
                offset[(std::size_t) p][(std::size_t) c] = (n - centre - p) / factor;
                sum += proto[(std::size_t) n];
                ++c;
            }
            count[(std::size_t) p] = c;
            for (int k = 0; k < c; ++k) h[(std::size_t) p][(std::size_t) k] /= sum;
        }
    }
};

const Interpolator& interpolator()
{
    static const Interpolator i;   // built once (thread-safe static), read-only afterwards
    return i;
}

template <typename T>
double measure (const T* x, std::int64_t n)
{
    const auto& ip = interpolator();
    double peak = 0;
    for (std::int64_t i = 0; i < n; ++i)
    {
        peak = std::max (peak, std::abs ((double) x[i]));          // phase 0: the sample itself
        for (int p = 1; p < factor; ++p)
        {
            double acc = 0;
            for (int k = 0; k < ip.count[(std::size_t) p]; ++k)
            {
                const std::int64_t m = i - ip.offset[(std::size_t) p][(std::size_t) k];
                if (m >= 0 && m < n) acc += ip.h[(std::size_t) p][(std::size_t) k] * (double) x[m];
            }
            peak = std::max (peak, std::abs (acc));
        }
    }
    return peak;
}

} // namespace

double truePeak (const double* x, std::int64_t n) { return measure (x, n); }
double truePeak (const float* x, std::int64_t n) { return measure (x, n); }

} // namespace sv::dsp
