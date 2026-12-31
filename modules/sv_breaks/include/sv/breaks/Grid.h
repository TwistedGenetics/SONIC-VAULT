#pragma once
// The bar and beat grid, and slices on it (BREAK-WORKFLOW-SPEC.md section 3): places in the SOURCE. Places at a
// target tempo are another type (Target.h), so the two timelines cannot be mixed up.
#include "sv/breaks/Tempo.h"

#include <compare>
#include <functional>

namespace sv::breaks {

namespace errc {
inline constexpr const char* gridTooFine = "break_grid_too_fine";
inline constexpr const char* badDivision = "break_division_invalid";
} // namespace errc

/** A frame of the source file (not of the region, not of a render). */
struct SourceFrame
{
    std::int64_t value = 0;
    explicit SourceFrame (std::int64_t v = 0) : value (v) {}
    auto operator<=> (const SourceFrame&) const = default;
};

enum class Division { bar, beat, eighth, sixteenth };

/** One line. Bars, beats and sixteenths count from 1, as people do. */
struct GridLine
{
    SourceFrame at;
    int bar = 1, beat = 1, sixteenth = 1;
    Division level = Division::bar;                             // the largest division that has a line here
};

/** At most this many lines or slices (virt::maxSliceMarkers). */
inline constexpr std::size_t maxGridLines = 4096;

/** Every line from the region's start to its end, the end included when a line falls on it (always, when the tempo
    comes from bars). Line k is at start + round (k x frames per beat x beats per line), a half up. */
Result<std::vector<GridLine>> gridLines (const SourceRegion&, const Tempo&, Division);

struct GridSlice
{
    SourceFrame grid;                                           // where the grid puts it
    SourceFrame marker;                                         // where the slice starts: the same, unless it was snapped
    bool operator== (const GridSlice&) const = default;
};

struct GridSlices
{
    SourceRegion region;
    Tempo tempo;
    Division division = Division::eighth;
    bool snapped = false;                                       // zero crossings were asked for
    std::vector<GridSlice> slices;                              // in order; the first at the region's start, never moved
    /** Slice i ends where the next begins, the last at the region's end. */
    SourceFrame endOf (std::size_t i) const { return i + 1 < slices.size() ? slices[i + 1].marker : SourceFrame { region.end }; }
};

/** Looks backwards from a frame for a zero crossing; gives the frame itself when there is none near. */
using SnapBack = std::function<std::int64_t (std::int64_t frame)>;

/** Slices on 1/8 or 1/16. Without `snap` every marker is on its grid line. With it a marker can only go back; one that
    would reach the slice before stays on its line. */
Result<GridSlices> gridSlices (const SourceRegion&, const Tempo&, Division, const SnapBack& snap = {});

} // namespace sv::breaks
