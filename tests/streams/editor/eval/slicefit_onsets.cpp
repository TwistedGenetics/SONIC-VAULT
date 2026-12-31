// Criterion B5 of tg.slicefit/1 (docs/research/editor/SLICEFIT-SPEC.md section 7), with the instrument tg.eval.onset/1. Evaluation only: never linked
// into the app and not a ctest test.
//   sv_slicefit_onsets development   the development seeds
//   sv_slicefit_onsets run-once      the held-out seeds: once, at the end, and recorded
#include "slicefit/HeldOutBreaks.h"
#include "sv/dsp/SliceFit.h"
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {

using svtest::breaks::Break;
constexpr double toleranceMs = 20.0;

template <typename T>
std::vector<double> mono (const std::vector<std::vector<T>>& c)
{
    std::vector<double> m (c[0].size(), 0.0);
    for (const auto& x : c) for (std::size_t i = 0; i < m.size(); ++i) m[i] += (double) x[i] / (double) c.size();
    return m;
}

struct Count { int hits = 0, found = 0, heard = 0, heardFound = 0, extra = 0; void add (const Count& o) { hits += o.hits; found += o.found; heard += o.heard; heardFound += o.heardFound; extra += o.extra; } };
double share (int a, int b) { return b > 0 ? (double) a / b : 1.0; }
bool passes (int found, int of, int extra, int hits) { return found >= 0.95 * of && extra <= hits / 7.0; }

bool measure (const Break& b, double ratio, sv::dsp::SliceTail tail, Count& n)
{
    using namespace svtest;
    sv::dsp::SliceFitRequest q { b.rate, (std::int64_t) b.pcm[0].size(), ratio, { 0 }, tail };
    for (auto at : b.onsets) if (at > 0) q.starts.push_back (at);
    std::vector<std::vector<double>> in, out;
    for (const auto& c : b.pcm) in.emplace_back (c.begin(), c.end());
    if (const auto done = sv::dsp::applySliceFit (q, in, out); ! done) { std::printf ("ERROR %s: %s\n", b.name.c_str(), done.error().message.c_str()); return false; }
    const auto place = [&] (std::int64_t f) { return (std::int64_t) std::nearbyint ((double) f * ratio); };
    const double tol = toleranceMs / 1000 * b.rate;
    std::vector<std::int64_t> hits, heard;
    for (auto at : b.onsets) hits.push_back (place (at));
    for (auto t : eval::onset::detect (mono (b.pcm), b.rate))             // what the instrument hears in the unprocessed break, moved with its hit
    {
        auto nearest = b.onsets[0];
        for (auto at : b.onsets) if (std::abs ((double) (t - at)) < std::abs ((double) (t - nearest))) nearest = at;
        if (std::abs ((double) (t - nearest)) > tol) { nearest = 0; for (auto at : q.starts) if (at <= t) nearest = at; }
        std::int64_t next = place (q.frames);
        for (auto at : q.starts) if (at > nearest) { next = place (at); break; }
        if (place (nearest) + t - nearest < next) heard.push_back (place (nearest) + t - nearest);
    }
    const auto got = eval::onset::detect (mono (out), b.rate);
    n.hits += (int) hits.size();
    n.found += breaks::score (got, hits, b.rate, toleranceMs).truePositives;
    n.heard += (int) heard.size();
    n.heardFound += breaks::score (got, heard, b.rate, toleranceMs).truePositives;
    for (auto g : got)
    {
        bool known = false;
        for (const auto* list : { &hits, &heard }) for (auto at : *list) known |= std::abs ((double) (g - at)) <= tol;
        n.extra += ! known;
    }
    return true;
}

} // namespace

int main (int argc, char** argv)
{
    const bool heldOut = argc == 2 && std::strcmp (argv[1], "run-once") == 0;
    if (! heldOut && ! (argc == 2 && std::strcmp (argv[1], "development") == 0)) { std::puts ("usage: sv_slicefit_onsets development | run-once"); return 2; }
    std::printf ("%s, %s, %s, tolerance %.0f ms\n", heldOut ? "HELD-OUT DATA" : "development data", sv::dsp::sliceFitMethod, svtest::eval::onset::method, toleranceMs);
    bool r1 = true, r2 = true;
    for (int which = 0; which < 2; ++which)
    {
        const auto set = which == 0 ? (heldOut ? svtest::slicefit::heldOutDense() : svtest::slicefit::developmentDense())
                                    : (heldOut ? svtest::slicefit::heldOutSeparated() : svtest::slicefit::developmentSeparated());
        const char* name = which == 0 ? "D dense" : "S separated";
        int hits = 0, heard = 0;
        for (const auto& b : set)
        {
            hits += (int) b.onsets.size();
            heard += svtest::breaks::score (svtest::eval::onset::detect (mono (b.pcm), b.rate), b.onsets, b.rate, toleranceMs).truePositives;
        }
        std::printf ("\nset %s: %zu breaks, %d annotated hits; in the UNPROCESSED breaks the instrument hears %d (recall %.4f)\n", name, set.size(), hits, heard, share (heard, hits));
        for (const double ratio : { 0.8, 0.9, 1.1, 1.25 })
            for (const auto tail : { sv::dsp::SliceTail::gap, sv::dsp::SliceTail::repeat })
            {
                Count all;
                std::string below;
                for (const auto& b : set)
                {
                    Count one;
                    if (! measure (b, ratio, tail, one)) return 1;
                    all.add (one);
                    if (! passes (one.heardFound, one.heard, one.extra, one.hits))
                    {
                        char t[320];
                        std::snprintf (t, sizeof t, "    below the limit alone: %s: R1 %d/%d, R2 %d/%d, extra %d\n", b.name.c_str(), one.found, one.hits, one.heardFound, one.heard, one.extra);
                        below += t;
                    }
                }
                const bool p1 = passes (all.found, all.hits, all.extra, all.hits), p2 = passes (all.heardFound, all.heard, all.extra, all.hits);
                r1 &= p1; r2 &= p2;
                std::printf ("  x%.2f %-6s  R1 %d/%d = %.4f %s   R2 %d/%d = %.4f %s   extra %d (limit %.1f)\n%s", ratio, tail == sv::dsp::SliceTail::gap ? "gap" : "repeat",
                             all.found, all.hits, share (all.found, all.hits), p1 ? "PASS" : "FAIL", all.heardFound, all.heard, share (all.heardFound, all.heard), p2 ? "PASS" : "FAIL",
                             all.extra, all.hits / 7.0, below.c_str());
            }
    }
    std::printf ("\nR1 (all annotated hits) on both sets: %s; R2 (hits the instrument hears unprocessed) on both sets: %s\n", r1 ? "PASS" : "FAIL", r2 ? "PASS" : "FAIL");
    return 0;
}
