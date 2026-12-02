#pragma once
// S-5 objective measures (docs/research/editor/S5-EVALUATION-PLAN.md §4) for any OfflineStretcher.
// Material is generated here; references are analytic (known frequency, onset times, input spectrum).
//  - length: produced frames against round-half-even(input * ratio) (the adapter contract);
//  - pitch: a 440 Hz sine; frequency from interpolated rising zero crossings over the middle 80 %;
//    error in cents against 440 * pitch ratio;
//  - transients: decaying noise bursts every 250 ms; onsets found with tg.onset.flux/1 and matched
//    within +/-20 ms to the scaled true times (time * ratio); recall and median / 95th timing error;
//    attack (10 % -> 90 % of the burst's envelope peak, 0.5 ms smoothing) and pre-echo (energy
//    1-10 ms before the scaled onset against 0-10 ms after, dB), as means over bursts;
//  - spectral error: tones at 100, 330, 1000, 2500 and 6000 Hz over -30 dB noise; mean absolute
//    difference of the tg.spectrum/1 long-term spectrum (48 bands, 50 Hz - 16 kHz) over bands above
//    -60 dB in the input (a log-spectral distance, dB).
#include "sv/dsp/Onsets.h"
#include "sv/dsp/Spectrum.h"
#include "sv/dsp/Stretcher.h"
#include <algorithm>
#include <cmath>
#include <random>
#include <string>
#include <vector>

namespace svtest::eval {

struct StretchReport
{
    std::string algorithm;
    double ratio = 1;
    bool processed = false;
    std::int64_t lengthError = 0;
    double pitchErrorCents = 0;
    double onsetRecall = 0, onsetMedianErrorMs = 0, onsetP95ErrorMs = 0;
    double attackInMs = 0, attackOutMs = 0, preEchoDb = 0;
    double spectralDistanceDb = 0;
};

namespace detail {

constexpr double pi = 3.14159265358979323846;

inline std::vector<std::vector<double>> run (sv::dsp::OfflineStretcher& s, const std::vector<double>& mono, double ratio, int rate, bool& ok, std::int64_t& lengthError)
{
    const auto outN = (std::int64_t) std::nearbyint ((double) mono.size() * ratio);
    std::vector<std::vector<double>> out (2, std::vector<double> ((std::size_t) outN, 0.0));
    const double* in[] = { mono.data(), mono.data() };
    double* o[] = { out[0].data(), out[1].data() };
    ok = s.process ({ (double) rate, 2, ratio, 1.0, false, true }, in, (std::int64_t) mono.size(), o, outN, nullptr);
    lengthError = (std::int64_t) out[0].size() - outN;
    return out;
}

inline double frequency (const std::vector<double>& x, double rate)
{
    const std::size_t a = x.size() / 10, b = x.size() - x.size() / 10;
    double first = -1, last = -1;
    int count = 0;
    for (std::size_t i = a + 1; i < b; ++i)
        if (x[i - 1] < 0 && x[i] >= 0)
        {
            const double t = (double) (i - 1) + x[i - 1] / (x[i - 1] - x[i]);
            if (first < 0) first = t;
            last = t;
            ++count;
        }
    return count > 1 ? (count - 1) * rate / (last - first) : 0;
}

inline std::vector<double> envelope (const std::vector<double>& x, int rate)
{
    const auto w = std::max<std::size_t> (1, (std::size_t) (0.0005 * rate));
    std::vector<double> e (x.size(), 0.0);
    double sum = 0;
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        sum += std::abs (x[i]);
        if (i >= w) sum -= std::abs (x[i - w]);
        e[i] = sum / (double) w;
    }
    return e;
}

// mean 10-90 % attack (ms) and pre-echo (dB) around the given onset frames
inline void attackAndPreEcho (const std::vector<double>& x, const std::vector<double>& onsets, int rate, double& attackMs, double& preEchoDb)
{
    const auto env = envelope (x, rate);
    double att = 0, pre = 0;
    int n = 0;
    for (double t : onsets)
    {
        const auto s = (std::int64_t) t, w20 = (std::int64_t) (0.02 * rate), w10 = (std::int64_t) (0.01 * rate), w1 = (std::int64_t) (0.001 * rate);
        if (s - w10 < 0 || s + w20 >= (std::int64_t) x.size()) continue;
        double peak = 0;
        std::int64_t peakAt = s;
        for (std::int64_t i = s - w10; i < s + w20; ++i) if (env[(std::size_t) i] > peak) { peak = env[(std::size_t) i]; peakAt = i; }
        std::int64_t t10 = peakAt, t90 = peakAt;
        while (t10 > s - w10 && env[(std::size_t) t10] > 0.1 * peak) --t10;
        while (t90 > t10 && env[(std::size_t) t90] > 0.9 * peak) --t90;
        att += (double) (t90 - t10) * 1000.0 / rate;
        double eb = 1e-20, ea = 1e-20;
        for (std::int64_t i = s - w10; i < s - w1; ++i) eb += x[(std::size_t) i] * x[(std::size_t) i];
        for (std::int64_t i = s; i < s + w10; ++i) ea += x[(std::size_t) i] * x[(std::size_t) i];
        pre += 10 * std::log10 (eb / ea);
        ++n;
    }
    attackMs = n ? att / n : 0;
    preEchoDb = n ? pre / n : 0;
}

} // namespace detail

inline StretchReport evaluate (sv::dsp::OfflineStretcher& s, double ratio, int rate = 44100)
{
    using namespace detail;
    StretchReport rep;
    rep.algorithm = s.info().algorithmId;
    rep.ratio = ratio;
    bool ok1 = false, ok2 = false, ok3 = false;
    std::int64_t le = 0;

    // pitch
    std::vector<double> tone ((std::size_t) (2 * rate));
    for (std::size_t i = 0; i < tone.size(); ++i) tone[i] = 0.5 * std::sin (2 * pi * 440.0 * (double) i / rate);
    const auto t = run (s, tone, ratio, rate, ok1, le);
    rep.lengthError = le;
    rep.pitchErrorCents = 1200 * std::log2 (frequency (t[0], rate) / 440.0);

    // transients
    std::mt19937 g (17);
    std::uniform_real_distribution<double> u (-1, 1);
    std::vector<double> bursts ((std::size_t) (2 * rate), 0.0), truth;
    for (int k = 0; k < 7; ++k)
    {
        const auto at = (std::size_t) ((0.125 + 0.25 * k) * rate);
        truth.push_back ((double) at);
        double prevN = 0;
        for (std::size_t i = 0; i < (std::size_t) (0.06 * rate) && at + i < bursts.size(); ++i)
        {
            const double nse = u (g);
            bursts[at + i] += 0.8 * (nse - prevN) * 0.5 * std::exp (-(double) i / (0.005 * rate)) + 0.4 * std::sin (2 * pi * 180.0 * (double) i / rate) * std::exp (-(double) i / (0.03 * rate));
            prevN = nse;
        }
    }
    const auto b = run (s, bursts, ratio, rate, ok2, le);
    rep.lengthError = std::max (rep.lengthError, std::abs (le));
    std::vector<const float*> unused;
    std::vector<float> bf (b[0].begin(), b[0].end());
    const float* ch[] = { bf.data() };
    const auto onsets = sv::dsp::detectOnsets ({ ch, 1, (std::int64_t) bf.size() }, rate);
    std::vector<double> expected, errors;
    for (double tt : truth) expected.push_back (tt * ratio);
    int found = 0;
    for (double e : expected)
    {
        double bestD = 1e9;
        for (const auto& o : onsets) bestD = std::min (bestD, std::abs ((double) o.frame - e));
        if (bestD <= 0.02 * rate) { ++found; errors.push_back (bestD * 1000.0 / rate); }
    }
    rep.onsetRecall = (double) found / (double) expected.size();
    std::sort (errors.begin(), errors.end());
    if (! errors.empty())
    {
        rep.onsetMedianErrorMs = errors[errors.size() / 2];
        rep.onsetP95ErrorMs = errors[std::min (errors.size() - 1, (std::size_t) std::ceil (0.95 * (double) (errors.size() - 1)))];
    }
    detail::attackAndPreEcho (bursts, truth, rate, rep.attackInMs, rep.preEchoDb);
    double preIn = rep.preEchoDb;
    detail::attackAndPreEcho (b[0], expected, rate, rep.attackOutMs, rep.preEchoDb);
    (void) preIn;

    // spectral distance
    std::vector<double> mix ((std::size_t) (2 * rate), 0.0);
    for (std::size_t i = 0; i < mix.size(); ++i)
    {
        double v = 0;
        for (double hz : { 100.0, 330.0, 1000.0, 2500.0, 6000.0 }) v += 0.12 * std::sin (2 * pi * hz * (double) i / rate);
        mix[i] = v + 0.0316 * u (g) * 0.5;
    }
    const auto m = run (s, mix, ratio, rate, ok3, le);
    rep.lengthError = std::max (rep.lengthError, std::abs (le));
    sv::dsp::SpectrumSettings ss;
    ss.bands = 48;
    ss.minHz = 50;
    auto spec = [&] (const std::vector<double>& x)
    {
        std::vector<float> f (x.begin(), x.end());
        const float* c[] = { f.data() };
        return sv::dsp::spectrum ({ c, 1, (std::int64_t) f.size() }, rate, 0, (std::int64_t) f.size(), ss);
    };
    const auto si = spec (mix), so = spec (m[0]);
    double sum = 0;
    int n = 0;
    std::vector<double> edges;
    {
        std::vector<float> f (mix.begin(), mix.end());
        const float* c[] = { f.data() };
        sv::dsp::spectrum ({ c, 1, (std::int64_t) f.size() }, rate, 0, (std::int64_t) f.size(), ss, &edges);
    }
    for (std::size_t k = 0; k < si.size(); ++k)
        if (si[k] > -60 && edges[k + 1] <= 16000) { sum += std::abs (so[k] - si[k]); ++n; }
    rep.spectralDistanceDb = n ? sum / n : 0;
    rep.processed = ok1 && ok2 && ok3;
    return rep;
}

} // namespace svtest::eval
