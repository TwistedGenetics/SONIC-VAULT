#pragma once
// Stage 6, the filter tg.svf/1 (docs/research/editor/SPEC-SVF-1.md): what it refuses, and the stage itself. Internal to sv_render.
#include "sv/render/Render.h"
#include <vector>

namespace sv::render {

/** Why this filter is refused; empty when it renders. It is never rendered at another cut-off, slope or method than the recipe says. */
std::vector<Error> checkFilterStage (const recipe::Effect& effect, const recipe::FilterParams& params, const recipe::Recipe& recipe);
/** In place, every channel alike and apart. The filter passed checkFilterStage. */
void applyFilterStage (RenderedAudio& audio, const recipe::FilterParams& params);

} // namespace sv::render
