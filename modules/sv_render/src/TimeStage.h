#pragma once
// Stage 5b, time (doc 09 §2 and §3): what it refuses, its ratio, and the stage itself. Internal to sv_render.
#include "sv/render/Render.h"
#include <optional>
#include <vector>

namespace sv::render {

/** Region frames after stage 5a: round-half-even (region length / pitch ratio). */
std::int64_t repitchedFrames (const recipe::Recipe& r);
/** An offset into the region (source frames) as an offset into the output, by doc 09 §3, not yet rounded; and back. */
double toOutputOffset (const recipe::Recipe& r, std::int64_t offset);
double toRegionOffset (const recipe::Recipe& r, std::int64_t outputOffset);
/** Why the recipe's time stage is refused; empty when it renders or is off. */
std::vector<Error> checkTimeStage (const recipe::Recipe& r, const RenderOptions& options);
/** Stage 5b in place, on the audio of stage 5a. Does nothing when time.mode is none, or when the ratio is exactly 1.
    An error: cancelled, or a slice plan that is refused. The recipe passed checkTimeStage. */
std::optional<Error> applyTimeStage (RenderedAudio& audio, const recipe::Recipe& r, CancelCheck cancelled);

} // namespace sv::render
