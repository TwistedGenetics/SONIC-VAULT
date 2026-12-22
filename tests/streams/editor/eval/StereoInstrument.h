#pragma once
// tg.eval.stereo/1: the instrument S5-CRITERIA.md T9 names, as defined in S5-EVALUATION-PLAN.md §10.2 (6006bb34,
// written before this code). Evaluation only; shares no code with the product. NOT yet seen by the independent
// reviewer: every T9 value measured with it is labelled "instrument not reviewed".
//  - stereoSet(): M = 0.2 (220 + 550 + 1700 Hz) + 0.1 n1, S = 0.1 (330 + 900 + 2600 Hz) + 0.1 n2, L = M + S, R = M - S;
//    n1, n2 uniform in [-1, 1) from splitmix64 (seeds 101, 202), identical on every platform;
//  - correlation(): Pearson's coefficient at zero lag over the middle 80 % of the frames, means removed;
//  - clickPair(): raised-cosine pulses of 1 ms (peak 0.8) at 0.25, 0.75, 1.25, 1.75 s in L, the same delayMs later in R;
//  - timeDifferenceMs(): per click, over +/-50 ms around the given centre, the lag in [-5, +5] ms maximising
//    sum L(n) R(n + lag), refined by a parabola through the peak and its neighbours; the mean over the clicks; no
//    value (nullopt) if a channel is silent in a window or the peak is at the edge of the lag range.
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

namespace svtest::eval::stereo {

inline constexpr double pi = 3.14159265358979323846;
inline constexpr double clickTimes[] = { 0.25, 0.75, 1.25, 1.75 };

struct SplitMix
{
    std::uint64_t state;
    double next()   // uniform in [-1, 1)
    {
        std::uint64_t z = (state += 0x9e3779b97f4a7c15ull);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
        z ^= z >> 31;
        return (double) (z >> 11) / 9007199254740992.0 * 2.0 - 1.0;
    }
};

inline std::vector<std::vector<double>> stereoSet (int rate)
{
    const auto n = (std::size_t) (2 * rate);
    std::vector<std::vector<double>> out (2, std::vector<double> (n));
    SplitMix n1 { 101 }, n2 { 202 };
    for (std::size_t i = 0; i < n; ++i)
    {
        const double t = (double) i / rate;
        const double m = 0.2 * (std::sin (2 * pi * 220 * t) + std::sin (2 * pi * 550 * t) + std::sin (2 * pi * 1700 * t)) + 0.1 * n1.next();
        const double s = 0.1 * (std::sin (2 * pi * 330 * t) + std::sin (2 * pi * 900 * t) + std::sin (2 * pi * 2600 * t)) + 0.1 * n2.next();
        out[0][i] = m + s;
        out[1][i] = m - s;
    }
    return out;
}

inline std::vector<std::vector<double>> clickPair (int rate, double delayMs)
{
    const auto n = (std::size_t) (2 * rate);
    std::vector<std::vector<double>> out (2, std::vector<double> (n, 0.0));
    const double w = 0.001;
    auto pulse = [w] (double dt) { return std::abs (dt) < w / 2 ? 0.8 * 0.5 * (1 + std::cos (2 * pi * dt / w)) : 0.0; };
    for (double t0 : clickTimes)
        for (std::size_t i = 0; i < n; ++i)
        {
            const double t = (double) i / rate;
            out[0][i] += pulse (t - t0);
            out[1][i] += pulse (t - t0 - delayMs / 1000.0);
        }
    return out;
}

inline double correlation (const std::vector<double>& l, const std::vector<double>& r)
{
    const std::size_t n = std::min (l.size(), r.size()), a = n / 10, b = n - n / 10;
    if (b <= a) return std::nan ("");
    double ml = 0, mr = 0;
    for (std::size_t i = a; i < b; ++i) { ml += l[i]; mr += r[i]; }
    ml /= (double) (b - a);
    mr /= (double) (b - a);
    double ll = 0, rr = 0, lr = 0;
    for (std::size_t i = a; i < b; ++i)
    {
        const double x = l[i] - ml, y = r[i] - mr;
        ll += x * x; rr += y * y; lr += x * y;
    }
    return ll > 0 && rr > 0 ? lr / std::sqrt (ll * rr) : std::nan ("");
}

/** centres: the clicks' expected positions in frames (of L). */
inline std::optional<double> timeDifferenceMs (const std::vector<double>& l, const std::vector<double>& r, int rate, const std::vector<double>& centres)
{
    const auto n = (std::int64_t) std::min (l.size(), r.size());
    const auto half = (std::int64_t) std::llround (0.05 * rate), maxLag = (std::int64_t) std::llround (0.005 * rate);
    double sum = 0;
    for (double c : centres)
    {
        const auto mid = (std::int64_t) std::llround (c);
        const std::int64_t a = std::max<std::int64_t> (0, mid - half), b = std::min<std::int64_t> (n, mid + half);
        double el = 0, er = 0;
        for (std::int64_t i = a; i < b; ++i) { el += l[(std::size_t) i] * l[(std::size_t) i]; er += r[(std::size_t) i] * r[(std::size_t) i]; }
        if (! (el > 0) || ! (er > 0)) return std::nullopt;
        std::vector<double> xc ((std::size_t) (2 * maxLag + 1), 0.0);
        std::int64_t best = 0;
        for (std::int64_t lag = -maxLag; lag <= maxLag; ++lag)
        {
            double acc = 0;
            for (std::int64_t i = a; i < b; ++i)
            {
                const std::int64_t j = i + lag;
                if (j >= a && j < b) acc += l[(std::size_t) i] * r[(std::size_t) j];
            }
            xc[(std::size_t) (lag + maxLag)] = acc;
            if (acc > xc[(std::size_t) (best + maxLag)]) best = lag;
        }
        if (best == -maxLag || best == maxLag) return std::nullopt;
        const double y0 = xc[(std::size_t) (best + maxLag - 1)], y1 = xc[(std::size_t) (best + maxLag)], y2 = xc[(std::size_t) (best + maxLag + 1)];
        const double den = y0 - 2 * y1 + y2;
        const double frac = den != 0 ? 0.5 * (y0 - y2) / den : 0.0;
        sum += ((double) best + frac) * 1000.0 / rate;
    }
    return centres.empty() ? std::nullopt : std::optional<double> (sum / (double) centres.size());
}

} // namespace svtest::eval::stereo
