#pragma once
// Stage 5b for recipes with time.algorithm "slices" (schema 1.1, ADR-0041): tg.slicefit/1, or tg.slicefit/2 with the tail gap, as the recipe pins it.
// The dispatcher of stage 5b (TimeStage.cpp) calls it only with RenderOptions::enableSlices, which nothing in the app sets.
#include "sv/render/Render.h"

namespace sv::render {

/** Why this recipe's slices cannot be rendered (empty = they can): invalid_recipe, unsupported_stage (not a slice recipe),
    slices_combination (reverse, pitch, loop: the mapping of the points is not verified), dsp::planSliceFit's codes, and for tg.slicefit/2
    slices_short: a slice under 25 ms that would fade out before a gap (Review 13, ruling 4), or
    slices_attack: a slice cut so short that its fade would reach into its first 10 ms (Review 12). It is named; nothing is moved, merged or replaced.
    Both are the rule of use tg.slicefit.use/2 (GAP-FADE-RULES.md, section 6): they decide what renders, never how it sounds. */
std::vector<Error> checkSliceStage (const recipe::Recipe& r);
/** Whether the ratio lies in the range in which the method was measured and passed (x0.8 to x1.25, tg.slicefit/2 only; generated natural breaks, nothing
    else). Outside it the stage works and is not qualified. False when it is not a slice recipe that renders. */
bool sliceRatioQualified (const recipe::Recipe& r);
/** Output frames of the stage; nullopt when checkSliceStage() refuses. */
std::optional<std::int64_t> sliceStageFrames (const recipe::Recipe& r);
/** The stage: `channels` holds the region (after stages 3 and 3b) and is replaced by the result, or left as it is on an
    error. Appends the method to `methods` unless the ratio is 1. */
Result<void> applySliceStage (const recipe::Recipe& r, std::vector<std::vector<double>>& channels, std::vector<std::string>& methods, CancelCheck cancelled = {});
/** Where each slice lies: in source frames, and in output frames. Ends exclusive. */
struct SlicePlace
{
    std::int64_t source = 0, material = 0;    // its start in the source (not in the region), its length there
    std::int64_t output = 0, slot = 0;        // its start in the render, and how long until the next one
    bool operator== (const SlicePlace&) const = default;
};
/** All of them, in order; empty when checkSliceStage() refuses. */
std::vector<SlicePlace> slicePlaces (const recipe::Recipe& r);
/** Boundary p in source frames (region start to end) to output frames. What a cut slice loses maps to the end of its slot. */
std::optional<std::int64_t> sliceStageOutputOf (const recipe::Recipe& r, std::int64_t sourceBoundary);
/** The inverse, for a play position: inside a gap or a repeated tail, the end of the slice's material. */
std::optional<std::int64_t> sliceStageSourceOf (const recipe::Recipe& r, std::int64_t outputBoundary);

} // namespace sv::render
