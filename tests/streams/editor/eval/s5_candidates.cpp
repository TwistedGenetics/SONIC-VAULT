// sv_s5_eval: the S-5 candidates measured against the preregistered transparent criteria T1 to T11
// (docs/research/editor/S5-CRITERIA.md, committed 2 December before any candidate was measured), with
// the unchanged harness and instruments (eval/StretchHarness.h: tg.eval.onset/1, tg.eval.lsd/1). The
// in-house WSOLA evaluation baseline is measured alongside for reference.
//
// Evaluation only: built with -DSV_S5_CANDIDATES=ON, never linked into the app. Nothing here changes the
// S-5 test (test_stretch_eval.cpp), which keeps failing on the WSOLA baseline: a candidate is adopted only
// by an ADR and the owner's decision.
//
// Measured here: T1 duration, T2 pitch (the criterion's IEEE 1057 four-parameter fit; the harness's
// zero-crossing estimate shown beside it), T3 to T6 transients, T7 pre-echo, T8 log-spectral distance and
// T10 determinism (two runs, every output bit compared: tone, bursts, tones over noise), at the time ratios x0.5, x0.8, x1.25, x2
// (evaluate()) and the pitch shifts -12, -7, +7, +12 semitones with the length kept (evaluateShift(),
// defined before any candidate was measured), each at 44.1 and 48 kHz. Not measured, reported as ERROR:
// T9 stereo coherence (tg.eval.stereo/1 is not defined yet) and T11 listening (the owner's test).
//
// Usage: sv_s5_eval [--tsv FILE]
#include "eval/CandidateAdapters.h"
#include "eval/StretchHarness.h"
#include "eval/WsolaBaseline.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

namespace {

struct Verdict { const char* id; bool pass; std::string measured; };

std::string fmt (const char* f, double v) { char b[64]; std::snprintf (b, sizeof b, f, v); return b; }

} // namespace

int main (int argc, char** argv)
{
    std::string tsvPath;
    for (int i = 1; i + 1 < argc; ++i) if (std::strcmp (argv[i], "--tsv") == 0) tsvPath = argv[i + 1];
    std::vector<std::unique_ptr<sv::dsp::OfflineStretcher>> algos;
    algos.push_back (std::make_unique<svtest::eval::WsolaBaseline>());
#if SV_S5_HAVE_SIGNALSMITH
    algos.push_back (std::make_unique<svtest::eval::SignalsmithStretcher>());
#endif
#if SV_S5_HAVE_BUNGEE
    algos.push_back (std::make_unique<svtest::eval::BungeeStretcher>());
#endif
    std::ofstream tsv;
    if (! tsvPath.empty())
    {
        tsv.open (tsvPath);
        tsv << "algorithm\trate\tcondition\tprocessed\tlength_error\tpitch_cents_zero_crossings\tpitch_cents_fit\tonsets\trecall\tmedian_ms\tp95_ms\tattack_in_ms\tattack_out_ms\tpre_echo_db\tlsd_db\tdeterministic\n";
    }
    std::printf ("S-5 transparent criteria (S5-CRITERIA.md section 1); instruments tg.eval.onset/1, tg.eval.lsd/1\n");
    std::printf ("| algorithm | rate | condition | T1 length | T2 pitch, fit (cents) | T3 recall | T4 median / p95 (ms) | T5 extra onsets | T6 attack out/in | T7 pre-echo (dB) | T8 LSD (dB) | T10 determinism | failed |\n");
    std::printf ("|---|---|---|---|---|---|---|---|---|---|---|---|---|\n");
    for (auto& a : algos)
    {
        int failures = 0, cases = 0;
        auto row = [&] (int rate, const std::string& condition, const svtest::eval::StretchReport& r1, const svtest::eval::StretchReport& r2)
        {
            const bool det = r1.spectralOutput == r2.spectralOutput && r1.transientOutput == r2.transientOutput && r1.toneOutput == r2.toneOutput;
            const int extra = r1.onsetsDetected - 7;
            const double attackRatio = r1.attackInMs > 0 ? r1.attackOutMs / r1.attackInMs : 1e9;
            const std::vector<Verdict> v {
                { "T1", r1.processed && r1.lengthError == 0, std::to_string (r1.lengthError) },
                // T2 with the criterion's four-parameter fit; the zero-crossing estimate in brackets
                { "T2", r1.processed && std::abs (r1.pitchFitCents) <= 1.0, fmt ("%+.3f", r1.pitchFitCents) + " (zc " + fmt ("%+.3f", r1.pitchErrorCents) + ")" },
                { "T3", r1.processed && r1.onsetRecall >= 0.95, fmt ("%.2f", r1.onsetRecall) },
                { "T4", r1.processed && r1.onsetMedianErrorMs <= 5.0 && r1.onsetP95ErrorMs <= 10.0, fmt ("%.2f", r1.onsetMedianErrorMs) + " / " + fmt ("%.2f", r1.onsetP95ErrorMs) },
                { "T5", r1.processed && extra <= 1, std::to_string (extra) },
                { "T6", r1.processed && attackRatio <= 2.0, fmt ("%.2f", attackRatio) },
                { "T7", r1.processed && r1.preEchoDb <= -20.0, fmt ("%.1f", r1.preEchoDb) },
                { "T8", r1.processed && r1.spectralDistanceDb < 4.0, fmt ("%.2f", r1.spectralDistanceDb) },
                { "T10", r1.processed && det, det ? "identical" : "differs" },
            };
            std::string failed;
            for (const auto& x : v) if (! x.pass) failed += (failed.empty() ? "" : " ") + std::string (x.id);
            ++cases;
            if (! failed.empty()) ++failures;
            std::printf ("| %s | %d | %s |", a->info().algorithmId.c_str(), rate, condition.c_str());
            if (! r1.processed) std::printf (" refused by the algorithm |||||||||");
            else for (const auto& x : v) std::printf (" %s%s |", x.measured.c_str(), x.pass ? "" : " **FAIL**");
            std::printf (" %s |\n", r1.processed ? (failed.empty() ? "none" : failed.c_str()) : "all (not processed)");
            if (tsv)
                tsv << a->info().algorithmId << '\t' << rate << '\t' << condition << '\t' << r1.processed << '\t' << r1.lengthError << '\t' << r1.pitchErrorCents
                    << '\t' << r1.pitchFitCents << '\t' << r1.onsetsDetected << '\t' << r1.onsetRecall << '\t' << r1.onsetMedianErrorMs << '\t' << r1.onsetP95ErrorMs << '\t'
                    << r1.attackInMs << '\t' << r1.attackOutMs << '\t' << r1.preEchoDb << '\t' << r1.spectralDistanceDb << '\t' << det << '\n';
        };
        for (int rate : { 44100, 48000 })
        {
            for (double ratio : { 0.5, 0.8, 1.25, 2.0 })
                row (rate, "time x" + fmt ("%g", ratio), svtest::eval::evaluate (*a, ratio, rate), svtest::eval::evaluate (*a, ratio, rate));
            for (int st : { -12, -7, 7, 12 })
            {
                const double p = std::pow (2.0, st / 12.0);
                row (rate, "pitch " + std::string (st > 0 ? "+" : "") + std::to_string (st) + " st", svtest::eval::evaluateShift (*a, p, rate),
                     svtest::eval::evaluateShift (*a, p, rate));
            }
        }
        std::printf ("%s: %d of %d conditions fail at least one of T1-T8, T10. Not measured (ERROR): T9 stereo coherence (tg.eval.stereo/1 not defined), T11 listening (the owner's test).\n\n",
                     a->info().algorithmId.c_str(), failures, cases);
    }
    return 0;
}
