#pragma once
// S-5 objective measures (docs/research/editor/S5-EVALUATION-PLAN.md §4) for any OfflineStretcher.
// Material is generated here; references are analytic (known frequency, onset times, input spectrum).
//  - length: produced frames against round-half-even(input * ratio) (the adapter contract);
//  - pitch: a 440 Hz sine; frequency from interpolated rising zero crossings over the middle 80 %;
//    error in cents against 440 * pitch ratio;
//  - transients: decaying noise bursts every 250 ms; onsets found with the harness's own instrument
//    tg.eval.onset/1 (eval/OnsetInstrument.h) and matched within +/-20 ms to the scaled true times
//    (time * ratio); recall and median / 95th timing error;
//    attack (10 % -> 90 % of the burst's envelope peak, 0.5 ms smoothing) and pre-echo (energy
//    1-10 ms before the scaled onset against 0-10 ms after, dB), as means over bursts;
//  - spectral error: tones at 100, 330, 1000, 2500 and 6000 Hz over -30 dB noise; log-spectral distance
//    measured with the harness's own instrument tg.eval.lsd/1 (eval/LsdInstrument.h), which shares no
//    code with the product (lead decision E-103). Until the fourth increment this used the product's
//    tg.spectrum, so a change to the product changed the metric.
// No measure uses product DSP (E-103): until the sixth increment the onsets came from the product's
// detector tg.onset.flux/1. Only the stretcher interface under test comes from sv_dsp.
#include "SineFit.h"
#include "eval/LsdInstrument.h"
#include "eval/OnsetInstrument.h"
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
    int rate = 44100;
    bool processed = false;
    std::int64_t lengthError = 0;
    double pitchErrorCents = 0;
    // T2 as S5-CRITERIA.md defines it: the IEEE 1057 four-parameter sine fit (SineFit.h, the resampling
    // tests' fit, checked against SciPy by check_resampling.py) over the middle 80 % of the tone's output,
    // cents against 440 x pitch ratio. Added 14 December 2026 when the first candidate run showed the
    // harness's zero-crossing estimate (pitchErrorCents, which the S-5 test keeps using) is not the
    // criterion's instrument. NaN when nothing was processed.
    double pitchFitCents = 0;
    double onsetRecall = 0, onsetMedianErrorMs = 0, onsetP95ErrorMs = 0;   // tg.eval.onset/1
    int onsetsDetected = 0;
    double attackInMs = 0, attackOutMs = 0, preEchoDb = 0;
    double spectralDistanceDb = 0;       // tg.eval.lsd/1
    int spectralBandsCompared = 0;
    std::vector<double> spectralInput, spectralOutput;   // kept for the independent checks
    std::vector<double> transientOutput;
    std::vector<double> toneOutput;                      // for the determinism check (T10)
    std::vector<std::int64_t> onsets;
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
    rep.rate = rate;
    bool ok1 = false, ok2 = false, ok3 = false;
    std::int64_t le = 0;

    // pitch
    std::vector<double> tone ((std::size_t) (2 * rate));
    for (std::size_t i = 0; i < tone.size(); ++i) tone[i] = 0.5 * std::sin (2 * pi * 440.0 * (double) i / rate);
    const auto t = run (s, tone, ratio, rate, ok1, le);
    rep.lengthError = le;
    rep.pitchErrorCents = 1200 * std::log2 (frequency (t[0], rate) / 440.0);
    rep.pitchFitCents = ok1 && t[0].size() > 100 ? 1200 * std::log2 (svtest::sinefit::fitMiddle (t[0], 440.0, rate).frequency / 440.0) : std::nan ("");
    rep.toneOutput = t[0];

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
    const auto onsets = onset::detect (b[0], rate);
    rep.onsetsDetected = (int) onsets.size();
    rep.onsets = onsets;
    rep.transientOutput = b[0];
    std::vector<double> expected, errors;
    for (double tt : truth) expected.push_back (tt * ratio);
    int found = 0;
    for (double e : expected)
    {
        double bestD = 1e9;
        for (const auto o : onsets) bestD = std::min (bestD, std::abs ((double) o - e));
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
    rep.spectralDistanceDb = lsd::distance (mix, m[0], rate, &rep.spectralBandsCompared);
    rep.spectralInput = mix;
    rep.spectralOutput = m[0];
    rep.processed = ok1 && ok2 && ok3;
    return rep;
}

/** Pitch shift keeping the length (S5-CRITERIA.md "Rates": -12, -7, +7, +12 semitones), defined on
    14 December 2026 before any candidate was measured with it. The same material and instruments as
    evaluate(), with the time ratio 1 and the pitch ratio p:
     - length: as evaluate() (input length);
     - pitch: the 440 Hz sine; error in cents against 440 x p;
     - transients: the same bursts; onsets expected at their own (unscaled) times; attack and pre-echo as
       evaluate();
     - spectral error: tg.eval.lsd/1 between the output and the analytically resynthesised target of the
       plan (S5-EVALUATION-PLAN.md section 4): the same five tones at frequency x p with the same 0.12
       amplitudes, plus the same noise samples as the input (white noise stays white under a pitch shift).
    An algorithm that refuses pitch shifts (process() returns false) reports processed = false. */
inline StretchReport evaluateShift (sv::dsp::OfflineStretcher& s, double pitchRatio, int rate = 44100)
{
    using namespace detail;
    StretchReport rep;
    rep.algorithm = s.info().algorithmId;
    rep.ratio = 1.0;
    rep.rate = rate;
    auto runShift = [&] (const std::vector<double>& mono, bool& ok, std::int64_t& lengthError)
    {
        const auto outN = (std::int64_t) mono.size();
        std::vector<std::vector<double>> out (2, std::vector<double> ((std::size_t) outN, 0.0));
        const double* in[] = { mono.data(), mono.data() };
        double* o[] = { out[0].data(), out[1].data() };
        ok = s.process ({ (double) rate, 2, 1.0, pitchRatio, false, true }, in, (std::int64_t) mono.size(), o, outN, nullptr);
        lengthError = (std::int64_t) out[0].size() - outN;
        return out;
    };
    bool ok1 = false, ok2 = false, ok3 = false;
    std::int64_t le = 0;
    std::vector<double> tone ((std::size_t) (2 * rate));
    for (std::size_t i = 0; i < tone.size(); ++i) tone[i] = 0.5 * std::sin (2 * pi * 440.0 * (double) i / rate);
    const auto t = runShift (tone, ok1, le);
    rep.lengthError = le;
    rep.pitchErrorCents = 1200 * std::log2 (frequency (t[0], rate) / (440.0 * pitchRatio));
    rep.pitchFitCents = ok1 && t[0].size() > 100
                            ? 1200 * std::log2 (svtest::sinefit::fitMiddle (t[0], 440.0 * pitchRatio, rate).frequency / (440.0 * pitchRatio)) : std::nan ("");
    rep.toneOutput = t[0];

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
    const auto b = runShift (bursts, ok2, le);
    rep.lengthError = std::max (rep.lengthError, std::abs (le));
    const auto onsets = onset::detect (b[0], rate);
    rep.onsetsDetected = (int) onsets.size();
    rep.onsets = onsets;
    rep.transientOutput = b[0];
    std::vector<double> errors;
    int found = 0;
    for (double e : truth)
    {
        double bestD = 1e9;
        for (const auto o : onsets) bestD = std::min (bestD, std::abs ((double) o - e));
        if (bestD <= 0.02 * rate) { ++found; errors.push_back (bestD * 1000.0 / rate); }
    }
    rep.onsetRecall = (double) found / (double) truth.size();
    std::sort (errors.begin(), errors.end());
    if (! errors.empty())
    {
        rep.onsetMedianErrorMs = errors[errors.size() / 2];
        rep.onsetP95ErrorMs = errors[std::min (errors.size() - 1, (std::size_t) std::ceil (0.95 * (double) (errors.size() - 1)))];
    }
    detail::attackAndPreEcho (bursts, truth, rate, rep.attackInMs, rep.preEchoDb);
    detail::attackAndPreEcho (b[0], truth, rate, rep.attackOutMs, rep.preEchoDb);

    std::vector<double> mix ((std::size_t) (2 * rate), 0.0), target ((std::size_t) (2 * rate), 0.0);
    for (std::size_t i = 0; i < mix.size(); ++i)
    {
        double v = 0, w = 0;
        for (double hz : { 100.0, 330.0, 1000.0, 2500.0, 6000.0 })
        {
            v += 0.12 * std::sin (2 * pi * hz * (double) i / rate);
            w += 0.12 * std::sin (2 * pi * hz * pitchRatio * (double) i / rate);
        }
        const double n = 0.0316 * u (g) * 0.5;
        mix[i] = v + n;
        target[i] = w + n;
    }
    const auto m = runShift (mix, ok3, le);
    rep.lengthError = std::max (rep.lengthError, std::abs (le));
    rep.spectralDistanceDb = lsd::distance (target, m[0], rate, &rep.spectralBandsCompared);
    rep.spectralInput = target;
    rep.spectralOutput = m[0];
    rep.processed = ok1 && ok2 && ok3;
    return rep;
}

} // namespace svtest::eval
