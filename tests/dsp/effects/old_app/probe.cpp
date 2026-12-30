// What an app of an earlier commit does with a recipe that has tg.svf/1 or tg.transient/1 in it. Built against that commit's own modules by run.sh
// and against this tree; it uses only interfaces that both have: the reader, checkRenderable, the render, and the editor's controller.
#include "sv/editor/EditorController.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Render.h"
#include <cmath>
#include <cstdio>
using namespace sv;
int main()
{
    auto pcm = std::make_shared<render::SourcePcm>();
    pcm->sampleRate = 44100; pcm->channels.assign (2, std::vector<float> (4410));
    for (int c = 0; c < 2; ++c) for (int n = 0; n < 4410; ++n) pcm->channels[(std::size_t) c][(std::size_t) n] = (float) (.3 * std::sin (.05 * n + c));
    const auto neutral = recipe::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", render::pcmHash (*pcm), 44100, 2, 4410 });
    const recipe::Effect filter { "11111111-2222-4333-8444-555555555555", false, "tg.svf/1", std::nullopt, recipe::FilterParams { recipe::FilterShape::lowpass, 900, .2, 24 } };
    const recipe::Effect shaper { "11111111-2222-4333-8444-555555555556", false, "tg.transient/1", std::nullopt, recipe::TransientParams { 6, -3, .5 } };
    int rendered = 0;
    for (int which = 0; which < 3; ++which) for (bool bypass : { false, true })
    {
        auto made = neutral;
        if (which != 1) made.effects.push_back (filter);
        if (which != 0) made.effects.push_back (shaper);
        for (auto& e : made.effects) e.bypass = bypass;
        const auto text = recipe::canonicalJson (made); const auto read = recipe::parse (text);
        std::printf ("%s%s: read %s, text kept %s", which == 0 ? "filter" : which == 1 ? "shaper" : "filter and shaper", bypass ? ", bypassed" : "", read.ok() ? "yes" : "NO", read.ok() && recipe::canonicalJson (*read.recipe) == text ? "yes" : "NO");
        if (! read.ok()) { std::printf ("\n"); continue; }
        const auto r = render::renderAudio (*pcm, *read.recipe);
        editor::EditorController c (*read.recipe, pcm);
        const auto v = c.view(); const auto heard = c.renderForAudition();
        rendered += r.ok() && ! bypass;
        std::printf ("; render: %s; editor: preview %s, %zu refusals, render key: %s, first row \"%s\" %s", r.ok() ? "renders" : (r.error().code + ": " + r.error().message).c_str(), heard.ok() ? "plays" : "refused",
                     v.refusals.size(), v.renderKey.rfind ("none", 0) == 0 ? v.renderKey.c_str() : "given", v.effects[0].name.c_str(), v.effects[0].unavailable.empty() ? "available" : "unavailable");
        // the person goes on editing in this app: a gain change; the effect stays in the recipe as it was
        c.apply ({ "gain", 0, 0, "-3" });
        std::printf ("; after a gain edit the effects are %s\n", c.recipe().effects == read.recipe->effects ? "unchanged" : "CHANGED");
    }
    std::printf ("%d of 3 active recipes render\n", rendered);
}
