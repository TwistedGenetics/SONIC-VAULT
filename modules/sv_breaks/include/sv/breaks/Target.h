#pragma once
// The target tempo and where slices go at it (BREAK-WORKFLOW-SPEC.md section 4). Arithmetic only: it needs no recipe
// and makes no sound, and it says nothing about whether a sound can be made (TimeWays.h does).
#include "sv/breaks/Grid.h"

namespace sv::breaks {

namespace errc {
inline constexpr const char* badTarget = "break_target_invalid";
inline constexpr const char* badSlices = "break_slices_invalid";
} // namespace errc

/** A frame at the target tempo, counted from the start of the break. Never a frame of the source. */
struct TargetFrame
{
    std::int64_t value = 0;
    explicit TargetFrame (std::int64_t v = 0) : value (v) {}
    auto operator<=> (const TargetFrame&) const = default;
};

/** Ratios outside this are refused (recipe.time.ratio's own limits). */
inline constexpr Fraction minRatio { 1, 4 }, maxRatio { 4, 1 };

struct TargetPlan
{
    Tempo source, target;
    Fraction ratio;                                             // source / target tempo, exact: below 1 is faster
    std::vector<SourceFrame> from;                              // the slices' starts in the source
    std::vector<TargetFrame> to;                                // the same slices at the target tempo
    std::int64_t sourceLength = 0, targetLength = 0;            // the whole break, in frames
};

/** Slice i at s frames from the region's start goes to round-half-even (s x ratio); the length by the same rule.
    `target` must be typed or from a project. The starts must begin at the region's start, rise, and lie inside it. */
Result<TargetPlan> planTarget (const SourceRegion&, const Tempo& source, const Tempo& target, const std::vector<SourceFrame>& starts);

} // namespace sv::breaks
