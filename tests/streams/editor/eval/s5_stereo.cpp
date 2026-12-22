// sv_s5_stereo: T9 (stereo coherence) measured with tg.eval.stereo/1 (S5-EVALUATION-PLAN.md §10.2, defined in
// 6006bb34 before this code) for the evaluation baseline tg.eval.wsola/1 and the research candidate
// tg.eval.pghi/1, in the 16 conditions of §8. The instrument has NOT been seen by the independent reviewer.
// Evaluation only: built in the test tree, never linked into the app, not a ctest test. Nothing here changes
// the S-5 test or S-5's gate.
#if SV_S5_HAVE_SIGNALSMITH || SV_S5_HAVE_BUNGEE
#include "eval/CandidateAdapters.h"   // the adapters of S5-EVALUATION-PLAN.md section 8, unchanged (only with -DSV_S5_CANDIDATES=ON)
#endif
#include "eval/PghiStretcher.h"
#include "eval/StereoInstrument.h"
#include "eval/WsolaBaseline.h"
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace {

struct Out { bool ok = false; std::vector<std::vector<double>> ch; };

Out run (sv::dsp::OfflineStretcher& s, const std::vector<std::vector<double>>& in, double timeRatio, double pitchRatio, int rate)
{
    Out o;
    const auto outN = (std::int64_t) std::nearbyint ((double) in[0].size() * timeRatio);
    o.ch.assign (2, std::vector<double> ((std::size_t) outN, 0.0));
    const double* ip[] = { in[0].data(), in[1].data() };
    double* op[] = { o.ch[0].data(), o.ch[1].data() };
    o.ok = s.process ({ (double) rate, 2, timeRatio, pitchRatio, false, true }, ip, (std::int64_t) in[0].size(), op, outN, nullptr);
    return o;
}

} // namespace

int main()
{
    using namespace svtest::eval;
    std::vector<std::unique_ptr<sv::dsp::OfflineStretcher>> algos;
    algos.push_back (std::make_unique<WsolaBaseline>());
    algos.push_back (std::make_unique<PghiStretcher>());
#if SV_S5_HAVE_SIGNALSMITH
    algos.push_back (std::make_unique<SignalsmithStretcher>());
#endif
#if SV_S5_HAVE_BUNGEE
    algos.push_back (std::make_unique<BungeeStretcher>());
#endif
    std::printf ("T9 stereo coherence with tg.eval.stereo/1 (instrument not reviewed). Criterion (S5-CRITERIA.md, unchanged): correlation within +/-0.05 of the input's; time difference within +/-0.1 ms of the input's\n");
    std::printf ("| algorithm | rate | condition | correlation in | correlation out | difference | time difference in (ms) | out (ms) | difference (ms) | T9 |\n|---|---|---|---|---|---|---|---|---|---|\n");
    for (auto& a : algos)
    {
        int cases = 0, failed = 0, notMeasured = 0;
        for (int rate : { 44100, 48000 })
        {
            const auto set = stereo::stereoSet (rate), clicks = stereo::clickPair (rate, 0.5);
            struct Cond { std::string name; double time, pitch; };
            std::vector<Cond> conds;
            for (double r : { 0.5, 0.8, 1.25, 2.0 }) { char b[32]; std::snprintf (b, sizeof b, "time x%g", r); conds.push_back ({ b, r, 1.0 }); }
            for (int st : { -12, -7, 7, 12 }) conds.push_back ({ "pitch " + std::string (st > 0 ? "+" : "") + std::to_string (st) + " st", 1.0, std::pow (2.0, st / 12.0) });
            const double cIn = stereo::correlation (set[0], set[1]);
            std::vector<double> centresIn;
            for (double t : stereo::clickTimes) centresIn.push_back (t * rate);
            const auto dIn = stereo::timeDifferenceMs (clicks[0], clicks[1], rate, centresIn);
            for (const auto& c : conds)
            {
                ++cases;
                const auto s = run (*a, set, c.time, c.pitch, rate), k = run (*a, clicks, c.time, c.pitch, rate);
                std::printf ("| %s | %d | %s |", a->info().algorithmId.c_str(), rate, c.name.c_str());
                if (! s.ok || ! k.ok)
                {
                    ++notMeasured;
                    std::printf (" refused by the algorithm ||||||| ERROR (not measured) |\n");
                    continue;
                }
                const double cOut = stereo::correlation (s.ch[0], s.ch[1]);
                std::vector<double> centresOut;
                for (double t : stereo::clickTimes) centresOut.push_back (t * rate * c.time);
                const auto dOut = stereo::timeDifferenceMs (k.ch[0], k.ch[1], rate, centresOut);
                if (! dIn || ! dOut || std::isnan (cOut))
                {
                    ++notMeasured;
                    std::printf (" %.4f | %.4f | %+.4f | %s | no value | | ERROR (no time difference) |\n", cIn, cOut, cOut - cIn, dIn ? "measured" : "no value");
                    continue;
                }
                const bool pass = std::abs (cOut - cIn) <= 0.05 && std::abs (*dOut - *dIn) <= 0.1;
                failed += pass ? 0 : 1;
                std::printf (" %.4f | %.4f | %+.4f | %.4f | %.4f | %+.4f | %s |\n", cIn, cOut, cOut - cIn, *dIn, *dOut, *dOut - *dIn, pass ? "within" : "**FAIL**");
            }
        }
        std::printf ("%s: T9 fails in %d of %d conditions; %d not measured (ERROR).\n\n", a->info().algorithmId.c_str(), failed, cases, notMeasured);
    }
    return 0;
}
