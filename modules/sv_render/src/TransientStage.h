#pragma once
// Stage 6, the transient shaper tg.transient/1 (docs/research/editor/SPEC-TRANSIENT-1.md): what it refuses, and the stage itself. Internal to sv_render.
#include "sv/render/Render.h"
#include <vector>

namespace sv::render {

/** Why this shaper is refused; empty when it renders. It is never rendered with another value or method than the recipe says. */
std::vector<Error> checkTransientStage (const recipe::Effect& effect, const recipe::TransientParams& params);
/** In place, one gain for all channels. The shaper passed checkTransientStage. */
void applyTransientStage (RenderedAudio& audio, const recipe::TransientParams& params);

} // namespace sv::render
