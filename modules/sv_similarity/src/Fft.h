#pragma once
// Internal to sv_similarity: the radix-2 FFT shared by the fingerprint (Fingerprint.cpp) and the
// pitch-invariant summary (PitchInvariant.cpp). Own code, no dependency. Not a public header.
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <utility>
#include <vector>

namespace sv::similarity::detail {

inline std::vector<std::uint32_t> bitReversal (std::size_t n)
{
    std::vector<std::uint32_t> rev (n, 0);
    for (std::size_t i = 1, j = 0; i < n; ++i)
    {
        std::size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        rev[i] = (std::uint32_t) j;
    }
    return rev;
}

/** Twiddles exp(-2 pi i k / n) for k < n / 2, as separate real and imaginary arrays. */
inline void twiddles (std::size_t n, std::vector<double>& wr, std::vector<double>& wi)
{
    wr.resize (n / 2);
    wi.resize (n / 2);
    for (std::size_t k = 0; k < n / 2; ++k)
    {
        const double a = -2.0 * std::numbers::pi * (double) k / (double) n;
        wr[k] = std::cos (a);
        wi[k] = std::sin (a);
    }
}

/** In-place iterative radix-2 FFT (size a power of two) on separate real and imaginary arrays, with
    explicit complex arithmetic (std::complex's NaN-checked multiply blocks vectorisation). */
inline void fft (double* re, double* im, std::size_t n, const double* wr, const double* wi, const std::vector<std::uint32_t>& rev)
{
    for (std::size_t i = 1; i < n; ++i)
        if (i < rev[i])
        {
            std::swap (re[i], re[rev[i]]);
            std::swap (im[i], im[rev[i]]);
        }
    for (std::size_t len = 2; len <= n; len <<= 1)
    {
        const std::size_t half = len / 2, step = n / len;
        for (std::size_t i = 0; i < n; i += len)
            for (std::size_t k = 0; k < half; ++k)
            {
                const double cr = wr[k * step], ci = wi[k * step];
                const double xr = re[i + k + half], xi = im[i + k + half];
                const double vr = xr * cr - xi * ci, vi = xr * ci + xi * cr;
                const double ur = re[i + k], ui = im[i + k];
                re[i + k] = ur + vr;
                im[i + k] = ui + vi;
                re[i + k + half] = ur - vr;
                im[i + k + half] = ui - vi;
            }
    }
}

} // namespace sv::similarity::detail
