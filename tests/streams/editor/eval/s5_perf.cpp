// sv_s5_perf: offline speed of the evaluated stretchers, for the comparison in
// docs/research/editor/STRETCH-COMPARISON-2026-12-22.md. Evaluation only: test tree, never linked into the app,
// not a ctest test. Material: 10 s of stereo (three tones and noise per channel) at 44.1 kHz. Each condition is
// run 3 times; the smallest and the median wall time are printed, and the real-time factor is the output's
// duration divided by the smallest wall time. Wall-clock on a shared cloud machine: indicative only.
#if SV_S5_HAVE_SIGNALSMITH || SV_S5_HAVE_BUNGEE
#include "eval/CandidateAdapters.h"
#endif
#include "eval/PghiStretcher.h"
#include "eval/StereoInstrument.h"
#include "eval/WsolaBaseline.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

int main()
{
    using namespace svtest::eval;
    const int rate = 44100;
    const auto n = (std::size_t) (10 * rate);
    std::vector<std::vector<double>> in (2, std::vector<double> (n));
    stereo::SplitMix g1 { 11 }, g2 { 22 };
    for (std::size_t i = 0; i < n; ++i)
    {
        const double t = (double) i / rate;
        in[0][i] = 0.2 * (std::sin (2 * stereo::pi * 220 * t) + std::sin (2 * stereo::pi * 1700 * t)) + 0.1 * g1.next();
        in[1][i] = 0.2 * (std::sin (2 * stereo::pi * 330 * t) + std::sin (2 * stereo::pi * 2600 * t)) + 0.1 * g2.next();
    }
    std::vector<std::unique_ptr<sv::dsp::OfflineStretcher>> algos;
    algos.push_back (std::make_unique<WsolaBaseline>());
    algos.push_back (std::make_unique<PghiStretcher>());
#if SV_S5_HAVE_SIGNALSMITH
    algos.push_back (std::make_unique<SignalsmithStretcher>());
#endif
#if SV_S5_HAVE_BUNGEE
    algos.push_back (std::make_unique<BungeeStretcher>());
#endif
    struct Cond { const char* name; double time, pitch; };
    const Cond conds[] = { { "time x0.5", 0.5, 1.0 }, { "time x2", 2.0, 1.0 }, { "pitch +7 st", 1.0, std::pow (2.0, 7.0 / 12.0) } };
    std::printf ("| algorithm | condition | output (s) | smallest wall time (s) | median (s) | real-time factor |\n|---|---|---|---|---|---|\n");
    for (auto& a : algos)
        for (const auto& c : conds)
        {
            const auto outN = (std::int64_t) std::nearbyint ((double) n * c.time);
            std::vector<double> w;
            bool ok = true;
            for (int rep = 0; rep < 3 && ok; ++rep)
            {
                std::vector<std::vector<double>> out (2, std::vector<double> ((std::size_t) outN, 0.0));
                const double* ip[] = { in[0].data(), in[1].data() };
                double* op[] = { out[0].data(), out[1].data() };
                const auto t0 = std::chrono::steady_clock::now();
                ok = a->process ({ (double) rate, 2, c.time, c.pitch, false, true }, ip, (std::int64_t) n, op, outN, nullptr);
                w.push_back (std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count());
            }
            if (! ok) { std::printf ("| %s | %s | refused by the algorithm | | | not measured |\n", a->info().algorithmId.c_str(), c.name); continue; }
            std::sort (w.begin(), w.end());
            const double seconds = (double) outN / rate;
            std::printf ("| %s | %s | %.1f | %.3f | %.3f | %.1f |\n", a->info().algorithmId.c_str(), c.name, seconds, w[0], w[1], seconds / w[0]);
        }
    return 0;
}
