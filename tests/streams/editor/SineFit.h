#pragma once
// The four-parameter sine fit (IEEE Std 1057) and the phase delay of a fitted tone, shared by the
// resampling tests (test_resampling.cpp, DSP-SPECIFICATIONS §6) and the export conversion tests
// (test_convert.cpp, §9). Moved here unchanged from test_resampling.cpp (seventh increment).
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace svtest::sinefit {

inline constexpr double pi = 3.14159265358979323846;

// phase: of the fitted tone R sin(w t + phase) at the window centre (sample index `centre`, t = 0)
struct Fit { double amplitude = 0, frequency = 0, dc = 0, residualRms = 0, phase = 0, centre = 0; };

// Solves the 4x4 system m x = v (Gaussian elimination, partial pivoting).
inline std::array<double, 4> solve4 (std::array<std::array<double, 4>, 4> m, std::array<double, 4> v)
{
    for (int c = 0; c < 4; ++c)
    {
        int p = c;
        for (int r = c + 1; r < 4; ++r) if (std::abs (m[(std::size_t) r][(std::size_t) c]) > std::abs (m[(std::size_t) p][(std::size_t) c])) p = r;
        std::swap (m[(std::size_t) c], m[(std::size_t) p]);
        std::swap (v[(std::size_t) c], v[(std::size_t) p]);
        for (int r = c + 1; r < 4; ++r)
        {
            const double k = m[(std::size_t) r][(std::size_t) c] / m[(std::size_t) c][(std::size_t) c];
            for (int j = c; j < 4; ++j) m[(std::size_t) r][(std::size_t) j] -= k * m[(std::size_t) c][(std::size_t) j];
            v[(std::size_t) r] -= k * v[(std::size_t) c];
        }
    }
    std::array<double, 4> x {};
    for (int r = 3; r >= 0; --r)
    {
        double s = v[(std::size_t) r];
        for (int j = r + 1; j < 4; ++j) s -= m[(std::size_t) r][(std::size_t) j] * x[(std::size_t) j];
        x[(std::size_t) r] = s / m[(std::size_t) r][(std::size_t) r];
    }
    return x;
}

// IEEE Std 1057 four-parameter sine fit over y[a, b), starting at frequency f0 (Hz). Time is centred on
// the window and the frequency column scaled to it, so the normal equations stay well conditioned.
inline Fit fit4 (const std::vector<double>& y, std::size_t a, std::size_t b, double f0, int rate)
{
    const double mid = 0.5 * (double) (a + b - 1), half = 0.5 * (double) (b - a);
    double w = 2 * pi * f0 / rate, A = 0, B = 0, C = 0;
    for (int iter = 0; iter < 12; ++iter)
    {
        std::array<std::array<double, 4>, 4> m {};
        std::array<double, 4> v {};
        for (std::size_t n = a; n < b; ++n)
        {
            const double t = (double) n - mid, c = std::cos (w * t), s = std::sin (w * t);
            const std::array<double, 4> col { c, s, 1.0, iter == 0 ? 0.0 : (t / half) * (-A * s + B * c) };
            for (int i = 0; i < 4; ++i)
            {
                v[(std::size_t) i] += col[(std::size_t) i] * y[n];
                for (int j = 0; j < 4; ++j) m[(std::size_t) i][(std::size_t) j] += col[(std::size_t) i] * col[(std::size_t) j];
            }
        }
        if (iter == 0) m[3][3] = 1;   // three-parameter start
        const auto x = solve4 (m, v);
        A = x[0]; B = x[1]; C = x[2];
        if (iter > 0) w += x[3] / half;
    }
    Fit f;
    f.amplitude = std::hypot (A, B);
    f.frequency = w * rate / (2 * pi);
    f.dc = C;
    double e = 0;
    for (std::size_t n = a; n < b; ++n)
    {
        const double t = (double) n - mid, r = y[n] - (A * std::cos (w * t) + B * std::sin (w * t) + C);
        e += r * r;
    }
    f.residualRms = std::sqrt (e / (double) (b - a));
    f.phase = std::atan2 (A, B);   // A cos(wt) + B sin(wt) = R sin(wt + phase)
    f.centre = mid;
    return f;
}

inline Fit fitMiddle (const std::vector<double>& y, double f0, int rate) { return fit4 (y, y.size() / 10, y.size() - y.size() / 10, f0, rate); }

/** Phase delay (output samples, positive = late) of a repitched tone 0.5 sin(2 pi f n / fs), against
    its ideal phase 2 pi f rho m / fs at the fit's centre m (DSP-SPECIFICATIONS §6 (j)-(l)). */
inline double phaseDelay (const Fit& fit, double f, double rho, int rate)
{
    const double cycles = f * rho * fit.centre / rate;
    double d = 2 * pi * (cycles - std::floor (cycles)) - fit.phase;
    d = std::remainder (d, 2 * pi);   // wrapped to [-pi, pi]
    return d / (2 * pi * f * rho / rate);
}

} // namespace svtest::sinefit
