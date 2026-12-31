#pragma once
// Which ways of changing a break's tempo can really be heard (BREAK-WORKFLOW-SPEC.md section 4; rule 15). The renderer is
// asked with the recipe it would get, so a way cannot be called available when its render would be refused.
// Library target sv_breaks_editor.
#include "sv/breaks/Target.h"
#include "sv/recipe/Recipe.h"
#include "sv/render/Render.h"

#include <string>
#include <vector>

namespace sv::breaks {

struct TimeWay
{
    std::string id;                                             // "slices", "akai_classic", "akai_revised", "akai_hard", "transparent"
    std::string name;                                           // for people
    bool available = false;
    std::string reason;                                         // why not, in plain words; empty when available
    std::optional<recipe::Recipe> recipe;                       // available: the recipe that does it (nothing is saved)
};

/** Every way, always in the same order, whether it is available or not. `base`: the break's own recipe. `options`: those
    the app renders with. Slices to tempo has no recipe value in this version: never available here. */
std::vector<TimeWay> timeWays (const recipe::Recipe& base, const Tempo& source, const Tempo& target, const render::RenderOptions& options = {});

} // namespace sv::breaks
