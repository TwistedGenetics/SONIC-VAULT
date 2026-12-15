// sv_s5_pghi: the preregistered research candidate tg.eval.pghi/1 (S5-EVALUATION-PLAN.md section 9, 054faf5c) measured
// once against the preregistered transparent criteria T1 to T11 (S5-CRITERIA.md, unchanged) with the unchanged
// harness and instruments (eval/StretchHarness.h), in the same 16 conditions as the candidates of section 8. The
// table and verdicts are sv_s5_eval's (eval/s5_candidates.cpp), unchanged.
//
// Evaluation only: built in the test tree, never linked into the app, never run by ctest. Nothing here changes
// the S-5 test (test_stretch_eval.cpp), which keeps failing on the WSOLA baseline, or S-5's gate.
//
// Usage: sv_s5_pghi [--tsv FILE] | --selfcheck
//
// --selfcheck: implementation sanity checks on a signal that is not the harness's (a 1 kHz sine at 0.3, 2 s,
// 44.1 kHz; not an S-5 criterion, not a tuning step): exact output length, and over the middle half the level
// within 0.5 dB and the frequency (rising zero crossings) within 5 cents, at time x1, time x2 and pitch +7 st.
// Exit status 1 if any fails, so that the single evaluation run is not started on a broken build.
#include "eval/PghiStretcher.h"
#include "eval/StretchHarness.h"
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

int selfcheck()
{
    constexpr double pi = 3.14159265358979323846, fs = 44100, f0 = 1000, a0 = 0.3;
    const std::int64_t n = 88200;
    std::vector<double> x ((std::size_t) n);
    for (std::int64_t i = 0; i < n; ++i) x[(std::size_t) i] = a0 * std::sin (2 * pi * f0 * (double) i / fs);
    int bad = 0;
    struct Case { const char* name; double time, pitch; };
    for (const Case c : { Case { "time x1", 1.0, 1.0 }, Case { "time x2", 2.0, 1.0 }, Case { "pitch +7 st", 1.0, std::pow (2.0, 7.0 / 12.0) } })
    {
        svtest::eval::PghiStretcher s;
        sv::dsp::StretchRequest r;
        r.sampleRate = fs;
        r.channels = 1;
        r.timeRatio = c.time;
        r.pitchRatio = c.pitch;
        const auto outN = (std::int64_t) std::llround ((double) n * c.time);
        std::vector<double> y ((std::size_t) outN, 0.0);
        const double* in[] = { x.data() };
        double* out[] = { y.data() };
        const bool ok = s.process (r, in, n, out, outN, nullptr);
        const std::int64_t a = outN / 4, b = 3 * outN / 4;
        double sq = 0;
        for (std::int64_t i = a; i < b; ++i) sq += y[(std::size_t) i] * y[(std::size_t) i];
        const double level = 20 * std::log10 (std::sqrt (2 * sq / (double) (b - a)) / a0);
        double first = -1, last = -1;
        int crossings = 0;
        for (std::int64_t i = a; i + 1 < b; ++i)
            if (y[(std::size_t) i] < 0 && y[(std::size_t) i + 1] >= 0)
            {
                const double t = (double) i + y[(std::size_t) i] / (y[(std::size_t) i] - y[(std::size_t) i + 1]);
                if (first < 0) first = t;
                last = t;
                ++crossings;
            }
        const double f = crossings > 1 ? (crossings - 1) * fs / (last - first) : 0;
        const double cents = f > 0 ? 1200 * std::log2 (f / (f0 * c.pitch)) : 1e9;
        const bool pass = ok && (std::int64_t) y.size() == outN && std::abs (level) <= 0.5 && std::abs (cents) <= 5.0;
        bad += pass ? 0 : 1;
        std::printf ("selfcheck %s: processed %d, %lld frames, level %+.3f dB, frequency %+.3f cents: %s\n", c.name, ok ? 1 : 0, (long long) y.size(), level, cents, pass ? "ok" : "FAILED");
    }
    return bad == 0 ? 0 : 1;
}

} // namespace

int main (int argc, char** argv)
{
    for (int i = 1; i < argc; ++i) if (std::strcmp (argv[i], "--selfcheck") == 0) return selfcheck();
    std::string tsvPath;
    for (int i = 1; i + 1 < argc; ++i) if (std::strcmp (argv[i], "--tsv") == 0) tsvPath = argv[i + 1];
    std::vector<std::unique_ptr<sv::dsp::OfflineStretcher>> algos;
    algos.push_back (std::make_unique<svtest::eval::PghiStretcher>());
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
