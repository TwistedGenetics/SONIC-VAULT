#include "sv/breaks/TimeWays.h"
#include "sv/dsp/AkaiStretch.h"
#include "sv/recipe/RecipeIO.h"

namespace sv::breaks {

std::vector<TimeWay> timeWays (const recipe::Recipe& base, const Tempo& source, const Tempo& target, const render::RenderOptions& options)
{
    using recipe::TimeAlgorithm;
    std::vector<TimeWay> out;
    out.push_back ({ "slices", "Slices to tempo", false, "Slices to tempo is not part of this version yet.", std::nullopt });
    const struct { const char* id; const char* name; TimeAlgorithm algorithm; } ways[] = {
        { "akai_classic", "Classic Akai style, Classic", TimeAlgorithm::akaiClassic },
        { "akai_revised", "Classic Akai style, Revised", TimeAlgorithm::akaiRevised },
        { "akai_hard", "Classic Akai style, Hard", TimeAlgorithm::akaiHard },
        { "transparent", "Transparent", TimeAlgorithm::transparent } };
    for (const auto& w : ways)
    {
        TimeWay way { w.id, w.name, false, {}, std::nullopt };
        auto r = base;
        r.time = recipe::Time {};
        r.time.mode = recipe::TimeMode::bpmSync;
        r.time.sourceBpm = source.bpm.toDouble();
        r.time.targetBpm = target.bpm.toDouble();
        r.time.algorithm = w.algorithm;
        if (w.algorithm != TimeAlgorithm::transparent) r.time.akai = recipe::AkaiParams { dsp::akaiDefaultCycle, std::nullopt };
        const auto problems = render::checkRenderable (r, options);
        way.available = problems.empty();
        if (way.available) way.recipe = std::move (r);
        else way.reason = render::inPlainWords (problems.front(), r);
        out.push_back (std::move (way));
    }
    return out;
}

} // namespace sv::breaks
