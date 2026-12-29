#pragma once
// Stage 5b for recipes with time.algorithm "slices" (tg.slicefit/1, schema 1.1, ADR-0041). A stage of its own with its own
// tests; it is NOT connected to renderRegion() or checkRenderable(), which refuse every time mode. The lead connects it in
// the dispatcher of stage 5b (TimeStage.cpp) after the compatibility gate.
#include "sv/render/Render.h"

namespace sv::render {

/** Why this recipe's slices cannot be rendered (empty = they can): invalid_recipe, unsupported_stage (not a slice recipe),
    slices_combination (reverse, pitch, loop: the mapping of the points is not verified), and dsp::planSliceFit's codes. */
std::vector<Error> checkSliceStage (const recipe::Recipe& r);
/** Output frames of the stage; nullopt when checkSliceStage() refuses. */
std::optional<std::int64_t> sliceStageFrames (const recipe::Recipe& r);
/** The stage: `channels` holds the region (after stages 3 and 3b) and is replaced by the result, or left as it is on an
    error. Appends the method to `methods` unless the ratio is 1. */
Result<void> applySliceStage (const recipe::Recipe& r, std::vector<std::vector<double>>& channels, std::vector<std::string>& methods, CancelCheck cancelled = {});
/** Boundary p in source frames (region start to end) to output frames. What a cut slice loses maps to the end of its slot. */
std::optional<std::int64_t> sliceStageOutputOf (const recipe::Recipe& r, std::int64_t sourceBoundary);
/** The inverse, for a play position: inside a gap or a repeated tail, the end of the slice's material. */
std::optional<std::int64_t> sliceStageSourceOf (const recipe::Recipe& r, std::int64_t outputBoundary);

} // namespace sv::render
