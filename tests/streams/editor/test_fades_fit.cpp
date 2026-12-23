// D-59 (found by the export stream): an edit that makes the sound shorter than a fade, or leaves too little room for a loop crossfade,
// must fit them in the same undo step. Until then a fade of 15,000 frames followed by +12 semitones was accepted and saved, and could
// be neither played nor exported. Undo gives back the lengths exactly as they were. A stored recipe that has the fault opens as it is.
#include "sv/editor/EditSession.h"
#include "sv/editor/EditorController.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Render.h"
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <functional>

using namespace sv::editor;
namespace rc = sv::recipe;
namespace rd = sv::render;

namespace {

constexpr std::int64_t frames = 20000;

std::shared_ptr<const rd::SourcePcm> pcm()
{
    auto p = std::make_shared<rd::SourcePcm>();
    p->sampleRate = 44100;
    p->channels.assign (1, std::vector<float> ((std::size_t) frames));
    for (std::int64_t i = 0; i < frames; ++i) p->channels[0][(std::size_t) i] = (float) (0.25 * std::sin (2 * 3.14159265358979 * 220 * (double) i / 44100));
    return p;
}
rc::Recipe neutral (const rd::SourcePcm& p) { return rc::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", rd::pcmHash (p), p.sampleRate, 1, p.frames() }); }
Command cmd (std::string name, std::int64_t a = 0, std::int64_t b = 0, std::string text = {})
{
    Command c;
    c.name = std::move (name);
    c.a = a;
    c.b = b;
    c.text = std::move (text);
    return c;
}
void apply (EditorController& c, const Command& k)
{
    const auto a = c.apply (k);
    INFO (k.name << " " << k.a << " " << k.b << " " << k.text << ": " << (a.errors.empty() ? std::string ("ok") : a.errors[0]));
    REQUIRE (a.kind == Applied::Kind::recipe);
}

} // namespace

TEST_CASE ("Fades fit a sound that an edit makes shorter: in one undo step, whatever the edit; Undo gives the lengths back exactly", "[editor][fades][d59]")
{
    struct Case { const char* what; std::vector<Command> before; Command edit; };
    const std::vector<Case> cases = {
        { "transpose up", {}, cmd ("pitch", 12) },
        { "cents up", {}, cmd ("pitch", 0, 0, "100") },
        { "pitch off again after a negative pitch", { cmd ("pitch", -12) }, cmd ("stage", 0, 0, "5a") },
        { "pitch on again", { cmd ("pitch", 12), cmd ("stage", 0, 0, "5a") }, cmd ("stage", 1, 0, "5a") },
        { "Start and End moved", {}, cmd ("region", 5000, 12000) },
        { "region on again", { cmd ("region", 5000, 12000), cmd ("stage", 0, 0, "2") }, cmd ("stage", 1, 0, "2") },
    };
    for (const auto& k : cases)
        for (const bool in : { false, true })
        {
            INFO (k.what << (in ? ", fade in" : ", fade out"));
            const auto p = pcm();
            EditorController c (neutral (*p), p);
            for (const auto& b : k.before) apply (c, b);
            const auto length = rd::outputFrames (c.recipe());
            apply (c, cmd (in ? "fade-in" : "fade-out", length - 100));                  // nearly all of the sound as it is now
            const auto was = rc::canonicalJson (c.recipe());
            const auto depth = c.session().undoLabels().size();
            apply (c, k.edit);
            CHECK (rd::outputFrames (c.recipe()) < length);
            CHECK (rd::checkRenderable (c.recipe()).empty());
            CHECK ((in ? c.recipe().envelope.fadeIn : c.recipe().envelope.fadeOut).frames == rd::outputFrames (c.recipe()));
            CHECK (c.session().undoLabels().size() == depth + 1);
            REQUIRE (c.session().undo());
            CHECK (rc::canonicalJson (c.recipe()) == was);
        }
}

TEST_CASE ("Fades fit during a drag: back at the old pitch in the same gesture, the fade is as long as before", "[editor][fades][d59]")
{
    const auto p = pcm();
    EditorController c (neutral (*p), p);
    apply (c, cmd ("fade-out", 15000));
    const auto was = rc::canonicalJson (c.recipe());
    auto drag = [&] (std::int64_t st, bool first) { auto k = cmd ("pitch", st); k.continues = ! first; return c.apply (k).kind; };
    CHECK (drag (6, true) == Applied::Kind::recipe);
    CHECK (rd::checkRenderable (c.recipe()).empty());
    (void) drag (12, false);
    CHECK (c.recipe().envelope.fadeOut.frames == rd::outputFrames (c.recipe()));
    (void) drag (0, false);
    CHECK (rc::canonicalJson (c.recipe()) == was);
}

TEST_CASE ("Fades switched off and on again over a sound that became shorter come back as long as fits", "[editor][fades][d59]")
{
    const auto p = pcm();
    EditorController c (neutral (*p), p);
    apply (c, cmd ("fade-out", 15000));
    apply (c, cmd ("stage", 0, 0, "8"));
    apply (c, cmd ("pitch", 12));
    apply (c, cmd ("stage", 1, 0, "8"));
    CHECK (c.recipe().envelope.fadeOut.frames == rd::outputFrames (c.recipe()));
    CHECK (rd::checkRenderable (c.recipe()).empty());
}

TEST_CASE ("A loop crossfade fits the room an edit leaves it, in the same undo step", "[editor][fades][d59]")
{
    const auto p = pcm();
    for (const auto& edit : { cmd ("region", 3000, frames), cmd ("pitch", 7) })          // less before the loop; other rounding
    {
        INFO (edit.name);
        auto r = neutral (*p);
        r.loop = { true, 4001, 12000, rc::LoopMode::forward, 3999, rc::Curve::equalPower };
        EditorController c (r, p);
        REQUIRE (rd::checkRenderable (c.recipe()).empty());
        const auto was = rc::canonicalJson (c.recipe());
        apply (c, edit);
        CHECK (rd::checkRenderable (c.recipe()).empty());
        const auto xf = c.recipe().loop.crossfadeFrames.value_or (-1);
        CHECK (xf > 0);
        CHECK (xf <= c.recipe().loop.startFrame.value_or (0) - c.recipe().region.startFrame);
        REQUIRE (c.session().undo());
        CHECK (rc::canonicalJson (c.recipe()) == was);
    }
}

TEST_CASE ("A stored recipe whose fade is too long opens as it is, is named, and is not changed by itself or by an edit that shortens nothing", "[editor][fades][d59]")
{
    const auto p = pcm();
    auto stored = neutral (*p);
    stored.pitch.transposeSemitones = 12;
    stored.envelope.fadeOut = { 15000, rc::Curve::linear, std::nullopt };
    REQUIRE_FALSE (rd::checkRenderable (stored).empty());
    const auto text = rc::canonicalJson (stored);
    EditorController c (stored, p);
    CHECK (rc::canonicalJson (c.recipe()) == text);
    REQUIRE (c.view().refusals.size() == 1);
    CHECK (c.view().refusals[0].rfind ("The fade out (", 0) == 0);                       // in plain words since D-61 (render::inPlainWords)
    apply (c, cmd ("gain", 0, 0, "-3"));
    CHECK (c.recipe().envelope.fadeOut.frames == 15000);                                 // still theirs to change
    CHECK (c.view().refusals.size() == 1);
    apply (c, cmd ("pitch", 13));                                                        // shorter still: fitted, and it renders
    CHECK (rd::checkRenderable (c.recipe()).empty());
    // as a saved version of another edit: loaded as stored
    EditorController d (neutral (*p), p);
    REQUIRE (d.session().replaceRecipe (stored, "Version 1").ok());
    CHECK (rc::canonicalJson (d.recipe()) == text);
}
