// The target tempo and slice places at it (BREAK-WORKFLOW-SPEC.md section 4; P1 and P2).
#include "BreaksTestSupport.h"
#include "sv/breaks/TimeWays.h"
#include "sv/recipe/RecipeIO.h"

using namespace svtest::breaks_;
using br::Division;
using br::SourceFrame;
using br::TargetFrame;

namespace {
br::Tempo typed (std::int64_t tenThousandths)
{
    auto t = br::typedTempo (br::bpmText (*br::fraction (tenThousandths, 10000), 4));
    REQUIRE (t.ok());
    return *t;
}
std::string text (br::Fraction f) { return std::to_string (f.num) + "/" + std::to_string (f.den); }
} // namespace

TEST_CASE ("target tempo: slice places and length equal to the reference, order kept (P1)", "[breaks][target]")
{
    svtest::TempDir tmp;
    const auto file = tmp.path / "place.txt";
    std::size_t lines = 0;
    {
        std::ofstream out (file);
        std::mt19937_64 r (75);
        while (lines < 1000)
        {
            const int rate = rates[lines % 6], bars = (int) between (r, 1, 8);
            const auto region = regionOf (rate, bars, (double) between (r, 50000, 250000) / 1000.0, between (r, 0, 500000));
            const auto source = br::tempoFromBars (region, bars);
            REQUIRE (source.ok());
            const auto target = typed (between (r, 200000, 9990000));
            std::vector<SourceFrame> starts;                       // the grid, or places off it as a person would set them
            const auto g = *br::gridSlices (region, *source, Division::sixteenth);
            if (lines % 2) for (const auto& s : g.slices) starts.push_back (s.marker);
            else
            {
                std::set<std::int64_t> at { region.start };
                for (int i = 0; i < 30; ++i) at.insert (between (r, region.start, region.end - 1));
                for (auto a : at) starts.push_back (SourceFrame { a });
            }
            const auto p = br::planTarget (region, *source, target, starts);
            const bool allowed = ! br::less (*br::over (source->bpm, target.bpm), { 1, 4 }) && ! br::less ({ 4, 1 }, *br::over (source->bpm, target.bpm));
            REQUIRE (p.ok() == allowed);
            if (! allowed) { CHECK (p.error().code == br::errc::badTarget); continue; }
            ++lines;
            out << "place " << text (source->bpm) << ' ' << text (target.bpm) << ' ' << p->sourceLength;
            for (auto s : p->from) out << ' ' << s.value - region.start;
            out << " = " << text (p->ratio) << ' ' << p->targetLength;
            for (auto t : p->to) out << ' ' << t.value;
            out << '\n';
            REQUIRE (std::is_sorted (p->to.begin(), p->to.end()));
            REQUIRE (p->to.front() == TargetFrame { 0 });
            REQUIRE (p->to.back().value <= p->targetLength);
        }
    }
    const auto rc = python ("check_exact.py", { sv::pathToUtf8 (file), "place:1000" });
    if (! rc) SKIP ("python3 was not found when configuring");
    CHECK (*rc == 0);
}

TEST_CASE ("target tempo: the same tempo changes nothing; refusals; the two timelines cannot be mixed", "[breaks][target]")
{
    const br::SourceRegion region { 500, 500 + 84672 * 2, 200000, 44100 };   // 2 bars at 125 BPM
    const auto source = *br::tempoFromBars (region, 2);
    REQUIRE (source.bpm == br::Fraction { 125, 1 });
    std::vector<SourceFrame> starts;
    const auto g = *br::gridSlices (region, source, Division::sixteenth);
    for (const auto& s : g.slices) starts.push_back (s.marker);
    const auto same = br::planTarget (region, source, *br::typedTempo ("125"), starts);
    REQUIRE (same.ok());
    CHECK (same->ratio == br::Fraction { 1, 1 });
    CHECK (same->targetLength == region.length());
    for (std::size_t i = 0; i < starts.size(); ++i) CHECK (same->to[i].value == starts[i].value - region.start);

    CHECK (br::planTarget (region, source, *br::typedTempo ("500"), starts).ok());              // four times faster: the limit
    CHECK_FALSE (br::planTarget (region, source, *br::typedTempo ("500.0001"), starts).ok());
    CHECK (br::planTarget (region, source, *br::typedTempo ("31.25"), starts).ok());
    CHECK_FALSE (br::planTarget (region, source, *br::typedTempo ("31.2499"), starts).ok());
    CHECK (br::planTarget (region, source, source, starts).error().code == br::errc::badTarget);  // bars are no target
    CHECK_FALSE (br::planTarget (region, br::Tempo {}, *br::typedTempo ("125"), starts).ok());
    const auto target = *br::typedTempo ("170");
    CHECK (br::planTarget (region, source, target, {}).error().code == br::errc::badSlices);
    CHECK (br::planTarget (region, source, target, { SourceFrame { 501 } }).error().code == br::errc::badSlices);
    CHECK (br::planTarget (region, source, target, { SourceFrame { 500 }, SourceFrame { 500 } }).error().code == br::errc::badSlices);
    CHECK (br::planTarget (region, source, target, { SourceFrame { 500 }, SourceFrame { region.end } }).error().code == br::errc::badSlices);
    static_assert (! std::is_convertible_v<SourceFrame, TargetFrame> && ! std::is_constructible_v<TargetFrame, SourceFrame>
                   && ! std::is_convertible_v<TargetFrame, SourceFrame> && ! std::is_constructible_v<SourceFrame, TargetFrame>);
}

TEST_CASE ("time ways: only what the renderer accepts is available, slices to tempo is not (P2)", "[breaks][target]")
{
    const auto base = sv::recipe::makeNeutral ({ "01890000-0000-7000-8000-000000000001", "xxh3-128:0123456789abcdef0123456789abcdef", 44100, 2, 169344 });
    const auto source = *br::tempoFromBars ({ 0, 169344, 169344, 44100 }, 2);
    const auto ways = br::timeWays (base, source, *br::typedTempo ("170"));
    REQUIRE (ways.size() == 5);
    CHECK (ways[0].id == "slices");
    for (const auto& w : ways)
    {
        INFO (w.id << ": " << w.reason);
        CHECK (w.available == (w.id.rfind ("akai_", 0) == 0));
        CHECK (w.available == w.reason.empty());
        CHECK (w.available == w.recipe.has_value());
        if (! w.recipe) continue;
        CHECK (sv::render::checkRenderable (*w.recipe).empty());
        CHECK (w.recipe->schemaVersion == base.schemaVersion);
        CHECK (sv::render::outputFrames (*w.recipe) == 124518);      // 169,344 x 125 / 170 = 124,517.6
    }
    // whatever refuses the recipe makes every way unavailable, with the reason
    auto broken = base;
    broken.envelope.fadeOut.frames = 1000000;
    for (const auto& w : br::timeWays (broken, source, *br::typedTempo ("170"))) { CHECK_FALSE (w.available); CHECK_FALSE (w.reason.empty()); }
}
