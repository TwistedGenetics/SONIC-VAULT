// D-70 (Review 10, decision 7): the filter (tg.svf/1) and the transient shaper (tg.transient/1) render, and no path of the editor makes or switches on one, until
// the owner has approved their controls. A recipe that already has one keeps it, whatever else is edited, saved, copied or cut into slices.
#include "EffectTestSupport.h"
#include "sv/editor/EditorController.h"
#include "sv/editor/EditorDocument.h"
#include <algorithm>

using namespace svtest::effects;
using namespace sv::editor;

namespace {

Command cmd (std::string name, std::int64_t a = 0, std::int64_t b = 0, std::string text = {}) { Command c; c.name = std::move (name); c.a = a; c.b = b; c.text = std::move (text); return c; }
rc::Effect filterOf (bool bypass = false) { return { "0c6270f9-3f9b-5ced-8d6d-18f970136a4a", bypass, "tg.svf/1", std::nullopt, rc::FilterParams { rc::FilterShape::lowpass, 900, 0.4, 24 } }; }
rc::Effect shaperOf (bool bypass = false) { return { "0c6270f9-3f9b-5ced-8d6d-18f970136a4b", bypass, "tg.transient/1", std::nullopt, rc::TransientParams { 6, -3, 0.5 } }; }
bool gated (const rc::Effect& e) { return std::holds_alternative<rc::FilterParams> (e.params) || std::holds_alternative<rc::TransientParams> (e.params); }
/** The two stages of a recipe, in their order. */
std::vector<rc::Effect> held (const rc::Recipe& r) { std::vector<rc::Effect> out; for (const auto& e : r.effects) if (gated (e)) out.push_back (e); return out; }
std::shared_ptr<rd::SourcePcm> stereo() { return std::make_shared<rd::SourcePcm> (toPcm ({ noise (44100, 5, 0.3f), noise (44100, 9, 0.3f) })); }

/** Every command the window or its host can send, with ordinary values. "undo", "redo" and "history" are asked for by themselves. */
std::vector<Command> everyCommand()
{
    std::vector<Command> all {
        cmd ("region", 100, 40000), cmd ("slice-add", 20000), cmd ("slice-move", 20000, 21000), cmd ("slice-remove", 21000), cmd ("pitch", 3, 0, "5"), cmd ("pitch-mode", 0),
        cmd ("time-mode", 3), cmd ("time-set", 0, 0, "ratio 1.5"), cmd ("time-mode", 5), cmd ("fade-in", 500, 0, "linear"), cmd ("fade-out", 500, 0, "linear"), cmd ("gain", 0, 0, "-3"),
        cmd ("loop", 1), cmd ("effect-add", 0, 0, "Equaliser"), cmd ("effect-add", 0, 0, "Stereo width"), cmd ("effect-add", 0, 0, "Vintage sampler"), cmd ("effect-move", 0, 1), cmd ("effect-move", 1, 0) };
    for (const auto* stage : { "1", "2", "3", "4", "5a", "5b", "6", "7", "8", "9", "10" }) for (int on : { 0, 1 }) all.push_back (cmd ("stage", on, 0, stage));
    for (int i = 0; i < 6; ++i)
    {
        all.push_back (cmd ("eq-band", i, 0, "lowpass 900 0 0.7")); all.push_back (cmd ("eq-band", 0, i, "lowpass 900 0 0.7"));
        all.push_back (cmd ("width", 0, i, "1.5")); all.push_back (cmd ("vintage", 0, i, "mpc60 0.2 1")); all.push_back (cmd ("eq-band-remove", 0, i));
    }
    for (const auto* text : { "filter", "Filter", "transient_shaper", "Transient shaper", "tg.svf/1", "tg.transient/1", "Compressor", "Saturation", "" })
        for (const auto* name : { "effect-add", "add", "paste", "preset", "effect", "effect-paste", "import" }) all.push_back (cmd (name, 1, 0, text));
    return all;
}

} // namespace

TEST_CASE ("no controls yet: no command of the editor makes a filter or a transient shaper", "[editor][controller][d70]")
{
    EditorController c (recipeFor (*stereo()), stereo());
    int applied = 0;
    for (int round = 0; round < 2; ++round)
        for (const auto& x : everyCommand())
        {
            applied += c.apply (x).kind == Applied::Kind::recipe;
            INFO (x.name << " " << x.a << " " << x.b << " " << x.text);
            REQUIRE (held (c.recipe()).empty());
        }
    CHECK (applied > 15);                                  // the commands did something
    // nor by going back and forward over all that
    for (std::int64_t i = (std::int64_t) c.session().undoDepth(); i >= 0; --i) { (void) c.apply (cmd ("history", i)); REQUIRE (held (c.recipe()).empty()); }
    while (c.apply (cmd ("redo")).kind == Applied::Kind::recipe) REQUIRE (held (c.recipe()).empty());
    for (const auto* text : { "Filter", "Transient shaper" })
    {
        const auto a = c.apply (cmd ("effect-add", 0, 0, text));
        CHECK (a.kind == Applied::Kind::refused);
        REQUIRE (a.errors.size() == 1);
        CHECK (a.errors[0].find ("controls") != std::string::npos);
    }
}

TEST_CASE ("no controls yet: a filter or shaper that is off cannot be switched on, one that is on can be switched off, and Undo brings it back", "[editor][controller][d70]")
{
    for (const auto& make : { &filterOf, &shaperOf })
    {
        auto pcm = stereo();
        auto r = recipeFor (*pcm);
        r.effects = { make (true) };
        EditorController off (r, pcm);
        for (const auto& x : everyCommand())
        {
            (void) off.apply (x);
            INFO (x.name << " " << x.a << " " << x.b << " " << x.text);
            REQUIRE (held (off.recipe()) == std::vector<rc::Effect> { make (true) });      // still there, still off
        }
        EditorController asked (r, pcm);
        const auto a = asked.apply (cmd ("effect", 1, 0));
        CHECK (a.kind == Applied::Kind::refused);
        REQUIRE (a.errors.size() == 1);
        CHECK (a.errors[0].find ("controls") != std::string::npos);
        CHECK (asked.session().undoDepth() == 0);
        CHECK (asked.recipe() == r);

        r.effects = { make (false) };
        EditorController on (r, pcm);
        const auto before = on.renderForAudition();
        REQUIRE (before.ok());
        REQUIRE (on.apply (cmd ("effect", 0, 0)).kind == Applied::Kind::recipe);
        CHECK (on.recipe().effects[0].bypass);
        CHECK (on.apply (cmd ("effect", 1, 0)).kind == Applied::Kind::refused);
        REQUIRE (on.apply (cmd ("undo")).kind == Applied::Kind::recipe);
        CHECK (on.recipe() == r);
        const auto after = on.renderForAudition();
        REQUIRE (after.ok());
        CHECK (after->channels == before->channels);
    }
}

TEST_CASE ("no controls yet: whatever else is edited, the filter and the shaper stay as they are, and are heard", "[editor][controller][d70]")
{
    auto pcm = stereo();
    auto r = recipeFor (*pcm);
    r.effects = { filterOf(), shaperOf() };
    EditorController c (r, pcm);
    for (const auto& x : everyCommand())
    {
        if (x.name == "effect") continue;                // switching off is asked for above
        (void) c.apply (x);
        INFO (x.name << " " << x.a << " " << x.b << " " << x.text);
        auto now = held (c.recipe());
        std::sort (now.begin(), now.end(), [] (const auto& a, const auto& b) { return a.id < b.id; });      // another order is the person's own act
        REQUIRE (now == std::vector<rc::Effect> { filterOf(), shaperOf() });
        REQUIRE (c.recipe().schemaVersion == r.schemaVersion);
    }
    const auto heard = c.renderForAudition();
    REQUIRE (heard.ok());
    for (const auto* m : { "tg.svf/1", "tg.transient/1" }) CHECK (std::count (heard->methods.begin(), heard->methods.end(), m) == 1);
    // the rows: the renderer renders them, nothing in them can be set
    const auto v = c.view();
    int rows = 0;
    for (const auto& e : v.effects) if (e.type == "filter" || e.type == "transient_shaper") { ++rows; CHECK (e.unavailable.empty()); CHECK_FALSE (e.editable); CHECK_FALSE (e.detail.empty()); }
    CHECK (rows == 2);
    // every slice of it has them too
    EditorController s (r, pcm);
    REQUIRE (s.apply (cmd ("slice-add", 20000)).kind == Applied::Kind::recipe);
    for (const auto& one : s.session().sliceRecipes()) CHECK (one.effects == r.effects);
}
