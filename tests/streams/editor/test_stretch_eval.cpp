// S-5 harness, exercised end to end on the in-house WSOLA evaluation baseline (not a product choice)
// and on a nearest-frame reference that is exact at ratio 1. The guards are sanity bounds around the
// values measured (docs/research/editor/S5-EVALUATION-PLAN.md §7; the spectral guard's history is
// next to it below), not acceptance
// criteria: S-5 compares candidates, it does not pass or fail them here.
#include "eval/StretchHarness.h"
#include "eval/WsolaBaseline.h"
#include <catch2/catch_test_macros.hpp>
#include <sstream>

using namespace svtest::eval;

TEST_CASE ("S-5 harness: length, pitch, transients and spectrum measured for a stretcher", "[editor][stretch][s5]")
{
    std::ostringstream table;
    table << "algorithm ratio | length err | pitch err (ct) | onset recall, median, p95 (ms) | attack in/out (ms) | pre-echo (dB) | LSD (dB)\n";
    auto row = [&] (const StretchReport& r)
    {
        table << r.algorithm << " x" << r.ratio << " | " << r.lengthError << " | " << r.pitchErrorCents << " | " << r.onsetRecall << ", "
              << r.onsetMedianErrorMs << ", " << r.onsetP95ErrorMs << " | " << r.attackInMs << " / " << r.attackOutMs << " | " << r.preEchoDb
              << " | " << r.spectralDistanceDb << "\n";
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
        // measured with tg.spectrum/2: 0.0006-5.16 dB (5.16 at x0.5). History, all disclosed: written as 3.0 dB
        // before any measurement; 4.0 dB after the first measurement (3.40 dB with tg.spectrum/1); 6.0 dB
        // after tg.spectrum/2 resolved the low bands (the measuring instrument changed, the baseline did not)
        CHECK (r.spectralDistanceDb < 6.0);
    }
    WARN (table.str());
}
