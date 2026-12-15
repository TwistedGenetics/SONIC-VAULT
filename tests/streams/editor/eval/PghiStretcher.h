#pragma once
// EVALUATION ONLY (S-5 research, D-51): not a product choice, not shipped, never linked into the app.
// tg.eval.pghi/1, exactly as preregistered in docs/research/editor/S5-EVALUATION-PLAN.md §9 (054faf5c), written
// from the published papers, not from their authors' code (LTFAT, GPL, not read):
//  - Z. Průša, P. Balazs, P. L. Søndergaard, "A Noniterative Method for Reconstruction of Phase From STFT
//    Magnitude", IEEE/ACM TASLP 25 (5), 2017 (arXiv 1609.00291): the phase gradient from the log-magnitude
//    for a Gaussian window g(l) = exp(-pi l^2 / gamma) (gamma = lambda L in samples^2):
//      time direction (phase advance per sample)  (M / gamma) d_m s + 2 pi m / M
//      frequency direction (phase step per bin)   -(gamma / M) d_t s        (d_t per sample)
//    with s = log |c|, frames zero-phase (centred) so the relations hold as stated;
//  - Z. Průša, N. Holighaus, "Phase Vocoder Done Right", EUSIPCO 2017 (arXiv 2202.07382): time stretching
//    with a synthesis hop a_s and the frame-by-frame heap integration of its Algorithm 1 (trapezoidal steps:
//    time from the previous frame, frequency within the frame; the frequency step scaled by alpha = a_s / a_a);
//    synthesis window g_s = g_a / sum_n g_a(l - n a_s)^2 (its eq. 11).
// The preregistered settings: Hann window and FFT of 2,048 samples; synthesis hop 256; analysis frame k at
// round(k 256 / r) for time ratio r (a frame's position is its window's centre, the STFT's time index);
// gamma = 0.25645 x 2048^2 (the Hann window's Gaussian equivalent, as the preregistration gives it); a
// coefficient below 1e-5 of its frame's largest magnitude gets phase 0 (deterministic); canonical dual window;
// no transient handling. Pitch shifts: stretched by the pitch ratio p, then resampled by 1/p with r8brain (the
// renderer's resampler), to the requested length. Channels are processed independently.
#include "sv/dsp/Stretcher.h"
#include <CDSPResampler.h>
#include <algorithm>
#include <cmath>
#include <complex>
#include <queue>
#include <tuple>
#include <vector>

namespace svtest::eval {

class PghiStretcher : public sv::dsp::OfflineStretcher
{
public:
    static constexpr int M = 2048, as = 256;
    static constexpr double tol = 1e-5;

    sv::dsp::StretchInfo info() const override
    {
        return { "tg.eval.pghi/1", "own code from the published papers, evaluation only (not a product choice)", true, false };
    }

    bool process (const sv::dsp::StretchRequest& r, const double* const* in, std::int64_t inFrames, double* const* out,
                  std::int64_t outFrames, const std::atomic<bool>* cancel) override
    {
        if (inFrames <= 0 || outFrames <= 0 || r.channels <= 0 || r.pitchRatio <= 0) return false;
        const double p = r.pitchRatio, time = (double) outFrames / (double) inFrames;
        // stretched length before the pitch resampling
        const double ratio = time * p;
        const auto stretchedN = (std::int64_t) std::llround ((double) inFrames * ratio);
        lastRatio = time;
        for (int c = 0; c < r.channels; ++c)
        {
            if (cancel && cancel->load()) return false;
            std::vector<double> x (in[c], in[c] + inFrames);
            std::vector<double> y = stretch (x, ratio, stretchedN);
            if (p != 1.0)
            {
                // r8brain from p to 1 (the renderer's resampler, latency removed by oneshot)
                std::vector<double> z ((std::size_t) outFrames, 0.0);
                r8b::CDSPResampler24 rs (p, 1.0, (int) std::min<std::int64_t> (stretchedN, 1 << 16));
                rs.oneshot (y.data(), (int) stretchedN, z.data(), (int) outFrames);
                y.swap (z);
            }
            y.resize ((std::size_t) outFrames, 0.0);
            std::copy (y.begin(), y.end(), out[c]);
        }
        return true;
    }

    double mapPosition (double inputFrame) const override { return inputFrame * lastRatio; }

private:
    double lastRatio = 1;
    static constexpr double pi = 3.14159265358979323846;
    static constexpr double gamma = 0.25645 * (double) M * (double) M;

    struct Fft
    {
        std::vector<std::complex<double>> tw;
        std::vector<int> rev;
        Fft()
        {
            tw.resize (M / 2);
            for (int k = 0; k < M / 2; ++k) tw[(std::size_t) k] = std::polar (1.0, -2 * pi * k / M);
            int bits = 0;
            while ((1 << bits) < M) ++bits;
            rev.resize (M);
            for (int i = 0; i < M; ++i)
            {
                int v = 0;
                for (int b = 0; b < bits; ++b) if (i & (1 << b)) v |= 1 << (bits - 1 - b);
                rev[(std::size_t) i] = v;
            }
        }
        void run (std::vector<std::complex<double>>& a, bool inverse) const
        {
            for (int i = 0; i < M; ++i) if (i < rev[(std::size_t) i]) std::swap (a[(std::size_t) i], a[(std::size_t) rev[(std::size_t) i]]);
            for (int len = 2; len <= M; len <<= 1)
                for (int i = 0; i < M; i += len)
                    for (int k = 0; k < len / 2; ++k)
                    {
                        auto w = tw[(std::size_t) (k * (M / len))];
                        if (inverse) w = std::conj (w);
                        const auto u = a[(std::size_t) (i + k)], v = a[(std::size_t) (i + k + len / 2)] * w;
                        a[(std::size_t) (i + k)] = u + v;
                        a[(std::size_t) (i + k + len / 2)] = u - v;
                    }
            if (inverse) for (auto& v : a) v /= (double) M;
        }
    };

    // centred periodic Hann: g(l) = 0.5 + 0.5 cos(2 pi l / M), l in [-M/2, M/2)
    static double hann (int l) { return 0.5 + 0.5 * std::cos (2 * pi * (double) l / M); }

    std::vector<double> stretch (const std::vector<double>& x, double ratio, std::int64_t outN) const
    {
        const Fft fft;
        const int bins = M / 2 + 1;
        const auto inN = (std::int64_t) x.size();
        // every frame whose window touches the output [0, outN), so that the overlap-add sum is complete at the
        // edges too: frame index j = k - k0 for k from k0 = -(M/2/a_s - 1) to floor((outN + M/2 - 1) / a_s)
        const std::int64_t k0 = -(M / 2 / as - 1);
        const std::int64_t frames = (outN + M / 2 - 1) / as - k0 + 1;
        // analysis: frame k centred at round(k a_s / ratio); zero-phase (centred) FFT of the Hann-windowed frame
        std::vector<std::vector<double>> mag ((std::size_t) frames, std::vector<double> ((std::size_t) bins));
        std::vector<std::int64_t> centre ((std::size_t) frames);
        std::vector<std::complex<double>> buf (M);
        for (std::int64_t k = 0; k < frames; ++k)
        {
            centre[(std::size_t) k] = (std::int64_t) std::llround ((double) ((k + k0) * as) / ratio);
            for (int l = -M / 2; l < M / 2; ++l)
            {
                const std::int64_t i = centre[(std::size_t) k] + l;
                const double v = i >= 0 && i < inN ? x[(std::size_t) i] * hann (l) : 0.0;
                buf[(std::size_t) ((l + M) % M)] = v;   // index 0 is the window's centre
            }
            fft.run (buf, false);
            for (int m = 0; m < bins; ++m) mag[(std::size_t) k][(std::size_t) m] = std::abs (buf[(std::size_t) m]);
        }
        // log-magnitude and its gradients
        auto slog = [&] (std::int64_t k, int m) { return std::log (std::max (mag[(std::size_t) k][(std::size_t) m], 1e-300)); };
        std::vector<std::vector<double>> stepT ((std::size_t) frames, std::vector<double> ((std::size_t) bins)),
                                         stepF ((std::size_t) frames, std::vector<double> ((std::size_t) bins));
        for (std::int64_t k = 0; k < frames; ++k)
        {
            const std::int64_t kp = std::max<std::int64_t> (0, k - 1), kn = std::min<std::int64_t> (frames - 1, k + 1);
            const double span = (double) (centre[(std::size_t) kn] - centre[(std::size_t) kp]);   // input samples
            for (int m = 0; m < bins; ++m)
            {
                const int mp = std::max (0, m - 1), mn = std::min (bins - 1, m + 1);
                const double dm = (slog (k, mn) - slog (k, mp)) / (double) (mn - mp);              // per bin
                const double dt = span > 0 ? (slog (kn, m) - slog (kp, m)) / span : 0.0;          // per input sample
                // synthesis phase advance over a_s; frequency step scaled by alpha = ratio (the output's time is ratio x the input's)
                stepT[(std::size_t) k][(std::size_t) m] = (double) as * ((double) M / gamma * dm + 2 * pi * m / M);
                stepF[(std::size_t) k][(std::size_t) m] = -(gamma / M) * dt * ratio;
            }
        }
        // frame-by-frame heap integration (Algorithm 1 of the second paper)
        std::vector<double> phase ((std::size_t) bins, 0.0), prev ((std::size_t) bins, 0.0);
        std::vector<double> y ((std::size_t) (outN + M), 0.0);
        for (std::int64_t k = 0; k < frames; ++k)
        {
            const auto& mk = mag[(std::size_t) k];
            const double top = *std::max_element (mk.begin(), mk.end());
            std::vector<char> todo ((std::size_t) bins, 0);
            int remaining = 0;
            for (int m = 0; m < bins; ++m)
            {
                phase[(std::size_t) m] = 0.0;
                if (top > 0 && mk[(std::size_t) m] > tol * top) { todo[(std::size_t) m] = 1; ++remaining; }
            }
            // heap of (magnitude, bin, frame: 0 previous, 1 current); max first, ties by lower bin
            using Item = std::tuple<double, int, int>;
            auto cmp = [] (const Item& a, const Item& b)
            {
                if (std::get<0> (a) != std::get<0> (b)) return std::get<0> (a) < std::get<0> (b);
                if (std::get<2> (a) != std::get<2> (b)) return std::get<2> (a) > std::get<2> (b);
                return std::get<1> (a) > std::get<1> (b);
            };
            std::priority_queue<Item, std::vector<Item>, decltype (cmp)> heap (cmp);
            if (k > 0)
                for (int m = 0; m < bins; ++m)
                    if (todo[(std::size_t) m]) heap.push ({ mag[(std::size_t) k - 1][(std::size_t) m], m, 0 });
            while (remaining > 0)
            {
                if (heap.empty())
                {
                    // nothing to start from: the largest coefficient left keeps phase 0 (k = 0) or its time step
                    int best = -1;
                    for (int m = 0; m < bins; ++m) if (todo[(std::size_t) m] && (best < 0 || mk[(std::size_t) m] > mk[(std::size_t) best])) best = m;
                    phase[(std::size_t) best] = k > 0 ? prev[(std::size_t) best] + 0.5 * (stepT[(std::size_t) k - 1][(std::size_t) best] + stepT[(std::size_t) k][(std::size_t) best]) : 0.0;
                    todo[(std::size_t) best] = 0;
                    --remaining;
                    heap.push ({ mk[(std::size_t) best], best, 1 });
                    continue;
                }
                const auto [h, m, which] = heap.top();
                heap.pop();
                (void) h;
                if (which == 0)
                {
                    if (todo[(std::size_t) m])
                    {
                        phase[(std::size_t) m] = prev[(std::size_t) m] + 0.5 * (stepT[(std::size_t) k - 1][(std::size_t) m] + stepT[(std::size_t) k][(std::size_t) m]);
                        todo[(std::size_t) m] = 0;
                        --remaining;
                        heap.push ({ mk[(std::size_t) m], m, 1 });
                    }
                    continue;
                }
                for (int d : { 1, -1 })
                {
                    const int n = m + d;
                    if (n < 0 || n >= bins || ! todo[(std::size_t) n]) continue;
                    phase[(std::size_t) n] = phase[(std::size_t) m] + (double) d * 0.5 * (stepF[(std::size_t) k][(std::size_t) m] + stepF[(std::size_t) k][(std::size_t) n]);
                    todo[(std::size_t) n] = 0;
                    --remaining;
                    heap.push ({ mk[(std::size_t) n], n, 1 });
                }
            }
            // synthesis: |c| e^{i phase}, inverse FFT (real), centred, times the canonical dual window, overlap-added at k a_s
            for (int m = 0; m < bins; ++m) buf[(std::size_t) m] = std::polar (mk[(std::size_t) m], phase[(std::size_t) m]);
            for (int m = 1; m < M / 2; ++m) buf[(std::size_t) (M - m)] = std::conj (buf[(std::size_t) m]);
            fft.run (buf, true);
            for (int l = -M / 2; l < M / 2; ++l)
            {
                const std::int64_t o = (k + k0) * as + l;
                if (o < 0 || o >= outN) continue;
                y[(std::size_t) o] += buf[(std::size_t) ((l + M) % M)].real() * hann (l) / dualNorm();
            }
            prev = phase;
        }
        y.resize ((std::size_t) outN);
        return y;
    }

    // sum over n of g(l - n a_s)^2 for the centred periodic Hann at hop M/8: 3/8 x M / a_s = 3 for every l
    static double dualNorm() { return 3.0 * (double) M / (8.0 * (double) as); }
};

} // namespace svtest::eval
