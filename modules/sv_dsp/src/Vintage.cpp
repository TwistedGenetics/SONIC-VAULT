#include "sv/dsp/Vintage.h"
#include "sv/dsp/DetMath.h"
#include "sv/dsp/Eq.h"
#include <cmath>
#include <cstdint>

namespace sv::dsp {

std::optional<VintageStyle> vintageStyle (const std::string& machine)
{
    // published nominal word length and rate; the filters are our choice (§12)
    if (machine == "sp1200") return VintageStyle { "SP-1200 style", 12, 26040, false, false };
    if (machine == "mpc60") return VintageStyle { "MPC60 style", 12, 40000, true, true };
    if (machine == "s1000") return VintageStyle { "S1000 style", 16, 44100, true, true };
    return std::nullopt;
}

std::string vintageRefusal (const std::string& machine)
{
    if (machine == "s950") return "the S950 style: that sampler's rate is variable and the recipe has no rate parameter (a decision first)";
    if (machine == "amiga") return "the Amiga style: Paula's rate depends on the period and the recipe has no rate parameter (a decision first)";
    if (vintageStyle (machine)) return {};
    return "the vintage style \"" + machine + "\"";
}

namespace {

double tanhDet (double z)
{
    // tanh(z) = sign(z) (1 - 2 / (exp(2|z|) + 1)), DetMath's exp: the same bits on every platform
    const double a = z < 0 ? -z : z;
    const double t = 1.0 - 2.0 / (det::exp (2.0 * a) + 1.0);
    return z < 0 ? -t : t;
}

void butterworth (std::vector<double>& x, double fc, double fs)
{
    if (fc >= fs / 2) return;   // omitted (§12 step 2)
    applyEqBand (x, EqKind::lowpass, fc, 0.0, butterworthQ1, fs);
    applyEqBand (x, EqKind::lowpass, fc, 0.0, butterworthQ2, fs);
}

} // namespace

double vintageDrive (double x, double drive)
{
    const double g = 4.0 * drive;
    if (g == 0.0) return x;
    return tanhDet (g * x) / tanhDet (g);
}

void applyVintage (std::vector<double>& x, double fs, const VintageStyle& style, double drive, double mix)
{
    if (x.empty() || mix == 0.0) return;   // mix 0: the input, bit for bit
    const std::vector<double> dry = mix == 1.0 ? std::vector<double>() : x;
    // 1. drive
    if (drive != 0.0)
    {
        const double g = 4.0 * drive, norm = tanhDet (g);
        for (auto& v : x) v = tanhDet (g * v) / norm;
    }
    const double fc = 0.45 * (double) style.rate;
    // 2. anti-alias filter
    if (style.antiAlias) butterworth (x, fc, fs);
    // 3. sample and hold at fm (machine sample m covers the frames n with floor(n fm / fs) = m; its value is
    //    the input at its first frame), 4. the word length, applied once per machine sample
    const double L = std::ldexp (1.0, style.bits - 1);
    auto quantise = [L] (double v)
    {
        double k = std::nearbyint (v * L);
        if (k < -L) k = -L;
        if (k > L - 1) k = L - 1;
        return k / L;
    };
    const auto rate = (std::int64_t) std::llround (fs);
    const bool hold = (double) style.rate < fs && (double) rate == fs;
    if (hold)
    {
        std::int64_t current = -1;
        double held = 0;
        for (std::size_t n = 0; n < x.size(); ++n)
        {
            const std::int64_t m = (std::int64_t) n * style.rate / rate;
            if (m != current) { current = m; held = quantise (x[n]); }
            x[n] = held;
        }
    }
    else for (auto& v : x) v = quantise (v);
    // 5. output filter, then (amended before the first measurement, §12) magnitudes below 2^-64 become 0: the
    //    filter's decaying tail would otherwise end in denormals
    if (style.outputFilter)
    {
        butterworth (x, fc, fs);
        // then (changed after the first measurement, §12 step 5) the filter's ringing is limited to full scale: the
        // quantised signal stays within it, but the filter overshot it by up to 7.6 % on a full-scale sine
        const double tiny = std::ldexp (1.0, -64);
        for (auto& v : x)
        {
            if (v < tiny && v > -tiny) v = 0.0;
            else if (v > 1.0) v = 1.0;
            else if (v < -1.0) v = -1.0;
        }
    }
    // 6. mix
    if (mix == 1.0) return;
    for (std::size_t n = 0; n < x.size(); ++n) x[n] = dry[n] + mix * (x[n] - dry[n]);
}

} // namespace sv::dsp
