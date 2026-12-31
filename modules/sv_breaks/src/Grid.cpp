#include "sv/breaks/Grid.h"

namespace sv::breaks {

namespace {
/** Lines in one bar. */
int perBar (Division d)
{
    switch (d)
    {
        case Division::bar: return 1;
        case Division::beat: return beatsPerBar;
        case Division::eighth: return 2 * beatsPerBar;
        case Division::sixteenth: return 4 * beatsPerBar;
    }
    return 1;
}
} // namespace

Result<std::vector<GridLine>> gridLines (const SourceRegion& region, const Tempo& tempo, Division division)
{
    if (auto ok = checkRegion (region); ! ok) return ok.error();
    const auto beat = framesPerBeat (tempo, region.sampleRate);
    const int n = perBar (division);
    const auto step = beat ? times (*beat, *fraction (beatsPerBar, n)) : std::nullopt;
    if (! step) return Error { errc::badTempo, "The grid needs a tempo." };
    std::vector<GridLine> out;
    for (std::int64_t k = 0;; ++k)
    {
        const auto offset = roundedTimes (k, *step, Rounding::halfUp);
        if (! offset || *offset > region.length()) break;
        if (out.size() == maxGridLines)
            return Error { errc::gridTooFine, "The grid would have more than " + std::to_string (maxGridLines) + " lines. Select a shorter part or a coarser grid." };
        const std::int64_t sixteenths = k * (16 / n);
        GridLine l;
        l.at = SourceFrame { region.start + *offset };
        l.bar = (int) (sixteenths / 16) + 1;
        l.beat = (int) (sixteenths % 16 / 4) + 1;
        l.sixteenth = (int) (sixteenths % 4) + 1;
        l.level = sixteenths % 16 == 0 ? Division::bar : sixteenths % 4 == 0 ? Division::beat : sixteenths % 2 == 0 ? Division::eighth : Division::sixteenth;
        out.push_back (l);
    }
    return out;
}

Result<GridSlices> gridSlices (const SourceRegion& region, const Tempo& tempo, Division division, const SnapBack& snap)
{
    if (division != Division::eighth && division != Division::sixteenth)
        return Error { errc::badDivision, "Slices can be made on 1/8 or 1/16." };
    auto lines = gridLines (region, tempo, division);
    if (! lines) return lines.error();
    GridSlices out { region, tempo, division, (bool) snap, {} };
    for (const auto& l : *lines)
    {
        if (l.at.value >= region.end) break;                    // a line on the end starts nothing
        GridSlice s { l.at, l.at };
        if (snap && ! out.slices.empty())
        {
            const auto to = snap (l.at.value);
            if (to < l.at.value && to > out.slices.back().marker.value) s.marker = SourceFrame { to };
        }
        out.slices.push_back (s);
    }
    return out;
}

} // namespace sv::breaks
