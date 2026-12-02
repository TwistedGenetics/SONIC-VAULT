// S-5 harness, exercised end to end on the in-house WSOLA evaluation baseline (not a product choice)
// and on a nearest-frame reference that is exact at ratio 1. The guards are sanity bounds around the
// values measured (docs/research/editor/S5-EVALUATION-PLAN.md §7; the spectral guard's history is
// next to it below), not acceptance
// criteria: S-5 compares candidates, it does not pass or fail them here.
#include "eval/StretchHarness.h"
#include "eval/WsolaBaseline.h"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <sstream>

using namespace svtest::eval;

namespace {
// With SV_S5_DUMP=<dir>: the spectral test signals as raw float64 and this test's tg.eval.lsd/1 values,
// for tools/check_lsd.py (SciPy).
void dumpSignals (const StretchReport& r)
{
    const char* dir = std::getenv ("SV_S5_DUMP");
    if (! dir) return;
    std::ostringstream name;
    std::string algorithm = r.algorithm;
    std::replace (algorithm.begin(), algorithm.end(), '/', '-');
    name << algorithm << "_x" << r.ratio;
    auto write = [&] (const std::string& file, const std::vector<double>& y)
    { std::ofstream (std::string (dir) + "/" + file, std::ios::binary).write ((const char*) y.data(), (std::streamsize) (y.size() * sizeof (double))); };
    write ("lsd_in.f64", r.spectralInput);
    write ("lsd_out_" + name.str() + ".f64", r.spectralOutput);
    std::ofstream (std::string (dir) + "/lsd_measures.tsv", std::ios::app) << std::setprecision (17) << "lsd_out_" << name.str() << ".f64\t" << r.spectralDistanceDb << "\t"
                                                                         << r.spectralBandsCompared << "\n";
}
} // namespace

TEST_CASE ("S-5 harness: length, pitch, transients and spectrum measured for a stretcher", "[editor][stretch][s5]")
{
    std::ostringstream table;
    table << std::setprecision (10) << "algorithm ratio | length err | pitch err (ct) | onset recall, median, p95 (ms) | attack in/out (ms) | pre-echo (dB) | LSD tg.eval.lsd/1 (dB)\n";
    auto row = [&] (const StretchReport& r)
    {
        table << r.algorithm << " x" << r.ratio << " | " << r.lengthError << " | " << r.pitchErrorCents << " | " << r.onsetRecall << ", "
              << r.onsetMedianErrorMs << ", " << r.onsetP95ErrorMs << " | " << r.attackInMs << " / " << r.attackOutMs << " | " << r.preEchoDb
              << " | " << r.spectralDistanceDb << " (" << r.spectralBandsCompared << " bands)\n";
    };
    NearestFrame nearest;
    const auto ref = evaluate (nearest, 1.0);
    row (ref);
    REQUIRE (ref.processed);
    CHECK (ref.lengthError == 0);
    CHECK (std::abs (ref.pitchErrorCents) < 0.01);
    CHECK (ref.spectralDistanceDb < 0.01);
    CHECK (ref.onsetRecall == 1.0);

    WsolaBaseline wsola;
    CHECK_FALSE (wsola.process ({ 44100, 1, 1.25, 1.5, false, true }, nullptr, 0, nullptr, 0, nullptr));   // time only
    for (double ratio : { 0.5, 0.8, 1.0, 1.25, 2.0 })
    {
        const auto r = evaluate (wsola, ratio);
        row (r);
        INFO ("ratio " << ratio);
        REQUIRE (r.processed);
        CHECK (r.lengthError == 0);
        CHECK (std::abs (r.pitchErrorCents) < 5.0);
        CHECK (r.onsetRecall >= 0.85);
        // tg.eval.lsd/1 (the harness's own instrument, lead decision E-103). The guard is 4.0 dB, its value from
        // the first measurement; it is not raised again (history in S5-EVALUATION-PLAN.md §7: 3.0 dB guess,
        // 4.0 dB, 6.0 dB when the product's spectrum changed, back to 4.0 dB with the independent instrument).
        CHECK (r.spectralDistanceDb < 4.0);
        dumpSignals (r);
    }
    WARN (table.str());
}
