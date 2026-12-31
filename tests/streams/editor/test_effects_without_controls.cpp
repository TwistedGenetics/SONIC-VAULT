// D-70 (Review 10, decision 7): the filter (tg.svf/1) and the transient shaper (tg.transient/1) render, and no path of the editor makes or switches on one, until
// the owner has approved their controls. A recipe that already has one keeps it, whatever else is edited, saved, copied or cut into slices.
// D-71 (Review 11, decision 7): one that is on may be switched off, once the person has been warned; the last tests here.
// D-74: the owner approved the controls (D-75). The filter has them now (its tests: the end of this file); the shaper's stay hidden behind shaperHasControls
// (Review 13, ruling 7), so everything here that says "no controls" is about the shaper, as it was.
// D-77 (Review 14, ruling 2): the shaper has its controls. The tests of "no controls" stay, for a build with the switch off (NoControls); the shaper's own are at the end.
#include "EffectTestSupport.h"
#include "sv/audio_io/PcmReader.h"
#include "sv/db/Database.h"
#include "sv/editor/EditorController.h"
#include "sv/editor/EditorDocument.h"
#include "sv/editor/RecipeStore.h"
#include <algorithm>

using namespace svtest::effects;
using namespace sv::editor;

namespace {

/** While it lives the shaper has no controls, as before D-77. */
struct NoControls { bool was = shaperHasControls; NoControls() { shaperHasControls = false; } ~NoControls() { shaperHasControls = was; } };
Command cmd (std::string name, std::int64_t a = 0, std::int64_t b = 0, std::string text = {}) { Command c; c.name = std::move (name); c.a = a; c.b = b; c.text = std::move (text); return c; }
rc::Effect filterOf (bool bypass = false) { return { "0c6270f9-3f9b-5ced-8d6d-18f970136a4a", bypass, "tg.svf/1", std::nullopt, rc::FilterParams { rc::FilterShape::lowpass, 900, 0.4, 24 } }; }
rc::Effect shaperOf (bool bypass = false) { return { "0c6270f9-3f9b-5ced-8d6d-18f970136a4b", bypass, "tg.transient/1", std::nullopt, rc::TransientParams { 6, -3, 0.5 } }; }
bool gated (const rc::Effect& e) { return std::holds_alternative<rc::FilterParams> (e.params) || std::holds_alternative<rc::TransientParams> (e.params); }
/** What still has no controls. */
std::vector<rc::Effect> hidden (const rc::Recipe& r) { std::vector<rc::Effect> out; for (const auto& e : r.effects) if (std::holds_alternative<rc::TransientParams> (e.params)) out.push_back (e); return out; }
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

TEST_CASE ("no controls yet: no command of the editor makes a transient shaper", "[editor][controller][d70]")
{
    const NoControls hiddenAsBefore;
    EditorController c (recipeFor (*stereo()), stereo());
    int applied = 0;
    for (int round = 0; round < 2; ++round)
        for (const auto& x : everyCommand())
        {
            applied += c.apply (x).kind == Applied::Kind::recipe;
            INFO (x.name << " " << x.a << " " << x.b << " " << x.text);
            REQUIRE (hidden (c.recipe()).empty());
        }
    CHECK (applied > 15);                                  // the commands did something
    // nor by going back and forward over all that
    for (std::int64_t i = (std::int64_t) c.session().undoDepth(); i >= 0; --i) { (void) c.apply (cmd ("history", i)); REQUIRE (hidden (c.recipe()).empty()); }
    while (c.apply (cmd ("redo")).kind == Applied::Kind::recipe) REQUIRE (hidden (c.recipe()).empty());
    {
        const auto a = c.apply (cmd ("effect-add", 0, 0, "Transient shaper"));
        CHECK (a.kind == Applied::Kind::refused);
        REQUIRE (a.errors.size() == 1);
        CHECK (a.errors[0].find ("controls") != std::string::npos);
    }
}

TEST_CASE ("no controls yet: a shaper that is off cannot be switched on, one that is on can be switched off, and Undo brings it back", "[editor][controller][d70]")
{
    const NoControls hiddenAsBefore;
    for (const auto& make : { &shaperOf })
    {
        auto pcm = stereo();
        auto r = recipeFor (*pcm);
        r.effects = { make (true) };
        EditorController off (r, pcm);
        for (const auto& x : everyCommand())
        {
            (void) off.apply (x);
            INFO (x.name << " " << x.a << " " << x.b << " " << x.text);
            REQUIRE (hidden (off.recipe()) == std::vector<rc::Effect> { make (true) });      // still there, still off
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
    const NoControls hiddenAsBefore;
    auto pcm = stereo();
    auto r = recipeFor (*pcm);
    r.effects = { filterOf(), shaperOf() };
    EditorController c (r, pcm);
    for (const auto& x : everyCommand())
    {
        if (x.name == "effect") continue;                // switching off is asked for above
        (void) c.apply (x);
        INFO (x.name << " " << x.a << " " << x.b << " " << x.text);
        REQUIRE (hidden (c.recipe()) == std::vector<rc::Effect> { shaperOf() });
        const auto& all = c.recipe().effects;                                                                // another order is the person's own act
        REQUIRE (std::count (all.begin(), all.end(), filterOf()) == 1);                                      // no command here is one of the filter's own
        REQUIRE (c.recipe().schemaVersion == r.schemaVersion);
    }
    const auto heard = c.renderForAudition();
    REQUIRE (heard.ok());
    for (const auto* m : { "tg.svf/1", "tg.transient/1" }) CHECK (std::count (heard->methods.begin(), heard->methods.end(), m) == 1);
    // the rows: the renderer renders them, nothing in them can be set
    const auto v = c.view();
    int rows = 0;
    for (const auto& e : v.effects) if (e.type == "transient_shaper") { ++rows; CHECK (e.unavailable.empty()); CHECK_FALSE (e.editable); CHECK_FALSE (e.withoutControls.empty()); CHECK_FALSE (e.detail.empty()); }
    CHECK (rows == 1);
    // every slice of it has them too
    EditorController s (r, pcm);
    REQUIRE (s.apply (cmd ("slice-add", 20000)).kind == Applied::Kind::recipe);
    for (const auto& one : s.session().sliceRecipes()) CHECK (one.effects == r.effects);
}

// ---- D-71: one-way off -----------------------------------------------------------------------------------------------------------------------------
namespace {

/** A library with one original on disk, and edits made through the app's own store. */
struct Library
{
    svtest::TempDir tmp;
    std::filesystem::path wav;
    std::string bytes;
    std::unique_ptr<sv::db::Database> db;
    SourceInfo info;
    DecodedSource pcm;
    Library()
    {
        std::filesystem::create_directories (tmp.path / "lib");
        wav = tmp.path / "lib" / "Amen_170.wav";
        svtest::editor::writeWav16 (wav, svtest::editor::integerSignal ("lcg", 44100, 2, 17), 44100, 2);
        bytes = svtest::editor::fileSha256 (wav);
        db = sv::db::openLibraryDatabase (tmp.path / "library.sqlite");
        db->exec ("INSERT INTO volumes (id, name) VALUES (1, 'SSD');"
                  "INSERT INTO libraries (id, uuid, name, volume_id, root_rel_path, added_at) VALUES (1, 'L', 'Lib', 1, '', 'now');"
                  "INSERT INTO folders (id, library_id, name, rel_path, depth) VALUES (1, 1, '', '', 0);"
                  "INSERT INTO sample_files (id, uuid, library_id, folder_id, rel_path, filename, extension, size_bytes, mtime_ns, first_seen_at, last_seen_at)"
                  "  VALUES (7, '9d4b1e2c-0f6a-5b7d-8c9e-1a2b3c4d5e6f', 1, 1, 'Amen_170.wav', 'Amen_170.wav', 'wav', 10, 1, 'now', 'now');");
        info = *EditorDocument::sourceInfo (*db, 7, wav);
        pcm = *EditorDocument::decode (info);
    }
    ~Library() { CHECK (svtest::editor::fileSha256 (wav) == bytes); }          // the original, after everything
    rc::Recipe with (std::vector<rc::Effect> fx) const
    {
        auto r = rc::makeNeutral ({ info.sampleUuid, pcm.pcmHash, pcm.pcm->sampleRate, 2, pcm.pcm->frames() });
        r.effects = std::move (fx);
        return r;
    }
    std::int64_t add (const rc::Recipe& r) { auto v = RecipeStore (*db).create (7, "Edit", r); REQUIRE (v.ok()); return v->id; }
    std::unique_ptr<EditorDocument> open (std::optional<std::int64_t> id) { auto d = EditorDocument::open (*db, info, pcm, id); REQUIRE (d.ok()); return std::move (*d); }
    /** What Export Audio and a pack write, read back: exactly what the audition gives, as 32-bit floats. The methods used. */
    std::vector<std::string> exported (const rc::Recipe& r, const char* folder)
    {
        const auto to = tmp.path / folder;
        std::filesystem::create_directories (to);
        const rd::MemoryPcmSource src (*pcm.pcm);
        sv::contracts::CancelToken never;
        rd::FileRenderer f;
        const auto out = f.render (src, r, { 44100, 32, true, 2, "none", "wav", {} }, to, never);
        REQUIRE (out.ok());
        const auto heard = rd::renderAudio (*pcm.pcm, r);
        REQUIRE (heard.ok());
        auto reader = sv::audio::PcmReader::open (out->file);
        REQUIRE (reader.ok());
        const auto file = rd::readAll (**reader);
        REQUIRE (file.ok());
        REQUIRE (file->channels.size() == 2);
        for (std::size_t k = 0; k < 2; ++k) CHECK (file->channels[k] == std::vector<float> (heard->channels[k].begin(), heard->channels[k].end()));
        return heard->methods;
    }
};
rc::Effect off (rc::Effect e) { e.bypass = true; return e; }
Channels sound (const EditorController& c) { const auto a = c.renderForAudition(); REQUIRE (a.ok()); return a->channels; }
long times (const std::vector<std::string>& v, const char* m) { return std::count (v.begin(), v.end(), m); }

} // namespace

TEST_CASE ("one-way off: the warning comes before, says what brings the stage back, and is given for nothing else", "[editor][controller][d71]")
{
    const NoControls hiddenAsBefore;
    auto pcm = stereo();
    auto r = recipeFor (*pcm);
    r.effects = { filterOf(), shaperOf(), off (shaperOf()), { "0c6270f9-3f9b-5ced-8d6d-18f970136a4c", false, "tg.width/1", std::nullopt, rc::StereoWidthParams { 1.5, std::nullopt } } };
    r.effects[2].id = "0c6270f9-3f9b-5ced-8d6d-18f970136a4d";
    EditorController c (r, pcm);
    {
        const auto w = c.warningBefore (cmd ("effect", 0, 1));
        INFO (w);
        for (const auto* part : { "no controls in this version", "Undo", "earlier version", "transient shaper" }) CHECK (w.find (part) != std::string::npos);
        CHECK (w.size() < 400);                                                   // a few lines in the question
    }
    CHECK (c.recipe() == r);                                                      // asking changes nothing
    CHECK (c.session().undoDepth() == 0);
    for (const auto& x : { cmd ("effect", 1, 0), cmd ("effect", 0, 0), cmd ("effect", 0, 2), cmd ("effect", 1, 2), cmd ("effect", 0, 3), cmd ("effect", 0, 9), cmd ("effect", 0, -1), cmd ("stage", 0, 0, "8"), cmd ("undo"), cmd ("effect-move", 0, 1) })
        CHECK (c.warningBefore (x).empty());
    // the row says why it cannot be switched on, and what brings it back; a row that is on says what switching off means
    const auto v = c.view();
    REQUIRE (v.effects.size() == 4);
    CHECK (v.effects[2].withoutControls.find ("switched off") != std::string::npos);
    CHECK (v.effects[2].withoutControls.find ("Undo") != std::string::npos);
    CHECK (v.effects[2].withoutControls.find ("earlier version") != std::string::npos);
    CHECK (v.effects[1].withoutControls.find ("no controls in this version") != std::string::npos);
    CHECK (v.effects[1].withoutControls != v.effects[2].withoutControls);
    CHECK (v.effects[0].withoutControls.empty());                                 // the filter has a switch that works both ways
    CHECK (v.effects[3].withoutControls.empty());
}

TEST_CASE ("one-way off: Undo, Redo and the history keep every parameter and the stage's identity", "[editor][controller][d71]")
{
    auto pcm = stereo();
    auto r = recipeFor (*pcm);
    r.effects = { filterOf(), shaperOf() };
    for (int i : { 0, 1 })
    {
        EditorController c (r, pcm);
        const auto before = sound (c);
        auto without = r;
        without.effects[(std::size_t) i].bypass = true;                           // that one switch, nothing else
        REQUIRE (c.apply (cmd ("gain", 0, 0, "-3")).kind == Applied::Kind::recipe);
        REQUIRE (c.apply (cmd ("undo")).kind == Applied::Kind::recipe);
        REQUIRE (c.apply (cmd ("effect", 0, i)).kind == Applied::Kind::recipe);
        CHECK (c.recipe() == without);
        const auto other = sound (c);
        CHECK (other != before);
        for (int round = 0; round < 3; ++round)
        {
            REQUIRE (c.apply (cmd ("undo")).kind == Applied::Kind::recipe);
            REQUIRE (c.recipe() == r);
            REQUIRE (sound (c) == before);
            REQUIRE (c.apply (cmd ("redo")).kind == Applied::Kind::recipe);
            REQUIRE (c.recipe() == without);
            REQUIRE (sound (c) == other);
        }
        // more edits over it, then back through the history
        for (const auto& x : { cmd ("gain", 0, 0, "-6"), cmd ("effect-move", 0, 1), cmd ("region", 500, 40000), cmd ("fade-out", 300, 0, "linear") }) REQUIRE (c.apply (x).kind == Applied::Kind::recipe);
        auto stages = held (c.recipe());
        std::sort (stages.begin(), stages.end(), [] (const auto& a, const auto& b) { return a.id < b.id; });
        CHECK (stages == without.effects);
        REQUIRE (c.apply (cmd ("history", 1)).kind == Applied::Kind::recipe);
        CHECK (c.recipe() == without);
        REQUIRE (c.apply (cmd ("history", 0)).kind == Applied::Kind::recipe);
        CHECK (c.recipe() == r);
    }
}

TEST_CASE ("one-way off: saved, opened again, an earlier version, copies, slices and files: nothing is lost and nothing is switched on or off by itself", "[editor][document][d71]")
{
    const NoControls hiddenAsBefore;
    Library l;
    const auto on = l.with ({ filterOf(), shaperOf() }), half = l.with ({ filterOf(), off (shaperOf()) });
    const auto id = l.add (on);
    {
        auto d = l.open (id);
        CHECK (d->controller().recipe() == on);
        CHECK_FALSE (d->modified());
        REQUIRE (d->controller().apply (cmd ("effect", 0, 1)).kind == Applied::Kind::recipe);
        REQUIRE (d->save().ok());
    }
    auto d = l.open (id);                                                         // another session: no Undo left
    auto& c = d->controller();
    CHECK (c.recipe() == half);
    CHECK_FALSE (d->modified());
    CHECK (c.session().undoDepth() == 0);
    CHECK (c.apply (cmd ("effect", 1, 1)).kind == Applied::Kind::refused);
    CHECK (c.apply (cmd ("undo")).kind != Applied::Kind::recipe);
    CHECK (c.recipe() == half);
    // the earlier version has it on, and is another ordinary step
    REQUIRE (d->versions().size() == 2);
    REQUIRE (d->openVersion (1).ok());
    CHECK (c.recipe() == on);
    REQUIRE (c.apply (cmd ("undo")).kind == Applied::Kind::recipe);
    CHECK (c.recipe() == half);
    REQUIRE (d->openVersion (1).ok());
    REQUIRE (d->save().ok());
    CHECK (l.open (id)->controller().recipe() == on);
    // copies: as they were, on and off
    for (const auto& r : { on, half })
    {
        const auto from = l.add (r);
        for (bool variation : { false, true })
        {
            auto copy = l.open (from);
            REQUIRE ((variation ? copy->saveAsVariation ("Copy") : copy->saveAs ("Copy")).ok());
            CHECK (copy->virtualSample()->id != from);
            CHECK (l.open (copy->virtualSample()->id)->controller().recipe() == r);
        }
        auto cut = l.open (from);
        REQUIRE (cut->controller().apply (cmd ("slice-add", 20000)).kind == Applied::Kind::recipe);
        const auto slices = cut->controller().session().sliceRecipes();
        CHECK (slices.size() == 2);
        for (const auto& one : slices) CHECK (one.effects == r.effects);
        const auto methods = l.exported (r, r.effects[1].bypass ? "half" : "on");
        CHECK (times (methods, "tg.svf/1") == 1);
        CHECK (times (methods, "tg.transient/1") == (r.effects[1].bypass ? 0 : 1));
    }
}

TEST_CASE ("a stage this version does not know fails closed: no sound of the edit, no switch, nothing changed, and the original is named", "[editor][document][d71]")
{
    Library l;
    for (const auto* method : { "tg.svf/2", "tg.transient/9" })
    {
        auto e = std::string (method).find ("svf") != std::string::npos ? filterOf() : shaperOf();
        e.algorithm = method;
        const auto r = l.with ({ e });
        const auto id = l.add (r);
        auto d = l.open (id);
        auto& c = d->controller();
        const auto heard = c.renderForAudition();
        REQUIRE_FALSE (heard.ok());
        CHECK (heard.error().message.find (method) != std::string::npos);
        const auto v = c.view();
        REQUIRE (v.refusals.size() == 1);
        CHECK (v.refusals[0].find (method) != std::string::npos);
        CHECK (v.effects[0].unavailable.find (method) != std::string::npos);
        // switching it off here would make an edit of it that sounds and is not what was made: refused, on and off alike
        CHECK (c.apply (cmd ("effect", 0, 0)).kind == Applied::Kind::refused);
        CHECK (c.apply (cmd ("effect", 1, 0)).kind == Applied::Kind::refused);
        CHECK (c.warningBefore (cmd ("effect", 0, 0)).empty());
        CHECK (c.recipe() == r);
        // another edit is saved around it, and the stage stays
        REQUIRE (c.apply (cmd ("gain", 0, 0, "-3")).kind == Applied::Kind::recipe);
        REQUIRE (d->save().ok());
        CHECK (l.open (id)->controller().recipe().effects == r.effects);
    }
    // a kind of stage from a later version: its edit does not open, the reason names the original, and the original opens
    const auto good = l.add (l.with ({ filterOf() }));
    auto json = rc::canonicalJson (l.with ({ filterOf() }));
    const auto at = json.find ("\"type\":\"filter\"");
    REQUIRE (at != std::string::npos);
    json.replace (at, 15, "\"type\":\"shimmer\"");
    std::vector<unsigned char> hash (32, 77);
    auto s = l.db->prepare ("INSERT INTO recipes (hash, schema_version, render_version, json, created_at) VALUES (?, '1.0.0', '0.9.0', ?, 'now')");
    s.bindBlob (1, hash.data(), hash.size()).bind (2, json);
    s.exec();
    const auto stored = l.db->lastInsertId();
    l.db->exec ("UPDATE virtual_samples SET recipe_id = " + std::to_string (stored) + " WHERE id = " + std::to_string (good));
    const auto refused = EditorDocument::open (*l.db, l.info, l.pcm, good);
    REQUIRE_FALSE (refused.ok());
    INFO (refused.error().message);
    for (const auto* part : { "shimmer", "Amen_170.wav", "original", "not changed" }) CHECK (refused.error().message.find (part) != std::string::npos);
    CHECK (l.db->scalarText ("SELECT json FROM recipes WHERE id = " + std::to_string (stored)) == json);
    CHECK (l.open (std::nullopt)->controller().recipe() == l.with ({}));
}

// ---- D-74 (owner's decision D-75, 1 and 2): the filter's controls ---------------------------------------------------------------------------------
TEST_CASE ("filter controls: added switched off and changes nothing until it is switched on; both ways, without a question", "[editor][controller][filter][d74]")
{
    auto pcm = stereo();
    EditorController c (recipeFor (*pcm), pcm);
    const auto plain = sound (c);
    REQUIRE (c.apply (cmd ("effect-add", 0, 0, "Filter")).kind == Applied::Kind::recipe);
    REQUIRE (c.recipe().effects.size() == 1);
    CHECK (c.recipe().effects[0].bypass);
    CHECK (c.recipe().effects[0].algorithm == "tg.svf/1");
    CHECK (std::get<rc::FilterParams> (c.recipe().effects[0].params) == rc::FilterParams { rc::FilterShape::lowpass, 1000, 0, 12 });
    CHECK (sound (c) == plain);
    CHECK (c.recipe().schemaVersion == recipeFor (*pcm).schemaVersion);
    auto v = c.view().effects[0];
    CHECK (v.name == "Filter");
    CHECK (v.detail == "Low-pass \xc2\xb7 1,000 Hz");
    CHECK (v.editable);
    CHECK (v.bypassed);
    CHECK (v.withoutControls.empty());
    REQUIRE (v.filter.has_value());
    CHECK (v.filter->slope == 12);
    CHECK (c.warningBefore (cmd ("effect", 1, 0)).empty());
    REQUIRE (c.apply (cmd ("effect", 1, 0)).kind == Applied::Kind::recipe);
    CHECK (sound (c) != plain);
    CHECK (c.view().history.back().first == "Filter on");
    CHECK (c.warningBefore (cmd ("effect", 0, 0)).empty());
    REQUIRE (c.apply (cmd ("effect", 0, 0)).kind == Applied::Kind::recipe);
    CHECK (sound (c) == plain);
    CHECK (c.session().undoDepth() == 3);
    for (int i = 0; i < 3; ++i) REQUIRE (c.apply (cmd ("undo")).kind == Applied::Kind::recipe);
    CHECK (c.recipe() == recipeFor (*pcm));
}

TEST_CASE ("filter controls: every shape, slope and range; outside it is refused with the reason and nothing changes; a drag is one step", "[editor][controller][filter][d74]")
{
    auto pcm = stereo();
    EditorController c (recipeFor (*pcm), pcm);
    REQUIRE (c.apply (cmd ("effect-add", 0, 0, "Filter")).kind == Applied::Kind::recipe);
    REQUIRE (c.apply (cmd ("effect", 1, 0)).kind == Applied::Kind::recipe);
    const auto now = [&] { return std::get<rc::FilterParams> (c.recipe().effects[0].params); };
    for (const auto* shape : { "highpass", "bandpass", "notch", "lowpass" })
        for (const auto* rest : { "20 0 12", "19845 1 24", "440.5 0.65 12" })
        {
            INFO (shape << " " << rest);
            REQUIRE (c.apply (cmd ("filter", 0, 0, std::string (shape) + " " + rest)).kind == Applied::Kind::recipe);
            CHECK (rc::toString (now().shape) == shape);
            CHECK (c.renderForAudition().ok());
        }
    CHECK (now() == rc::FilterParams { rc::FilterShape::lowpass, 440.5, 0.65, 12 });
    const auto before = c.recipe();
    const auto depth = c.session().undoDepth();
    struct Bad { const char* text; const char* says; };
    for (const auto& b : { Bad { "lowpass 19.9 0 12", "20 Hz to 19,845 Hz" }, Bad { "lowpass 19846 0 12", "20 Hz to 19,845 Hz" }, Bad { "lowpass 1000 1.01 12", "0 to 100 %" }, Bad { "lowpass 1000 -0.01 12", "0 to 100 %" },
                           Bad { "lowpass 1000 0 18", "12 or 24" }, Bad { "comb 1000 0 12", "not a filter shape" }, Bad { "lowpass x 0 12", "numbers" }, Bad { "lowpass 1000 0", "a filter is" } })
    {
        const auto a = c.apply (cmd ("filter", 0, 0, b.text));
        INFO (b.text);
        CHECK (a.kind == Applied::Kind::refused);
        REQUIRE (a.errors.size() == 1);
        CHECK (a.errors[0].find (b.says) != std::string::npos);
        CHECK (c.recipe() == before);
        CHECK (c.session().undoDepth() == depth);
    }
    CHECK (c.apply (cmd ("filter", 0, 5, "lowpass 1000 0 12")).kind == Applied::Kind::refused);
    for (int i = 0; i < 40; ++i) { auto x = cmd ("filter", 0, 0, "lowpass " + std::to_string (500 + i * 10) + " 0.65 12"); x.continues = i > 0; REQUIRE (c.apply (x).kind == Applied::Kind::recipe); }
    CHECK (c.session().undoDepth() == depth + 1);
    CHECK (c.view().history.back().first == "Cut-off 890 Hz");
    REQUIRE (c.apply (cmd ("undo")).kind == Applied::Kind::recipe);
    CHECK (c.recipe() == before);
    CHECK (cutoffText (62.5) == "62.5 Hz");
    CHECK (cutoffText (19845) == "19,845 Hz");
}

TEST_CASE ("shaper controls: there, and with the switch off no command reaches them", "[editor][controller][transient][d74][d77]")
{
    CHECK (shaperHasControls);
    auto pcm = stereo();
    auto r = recipeFor (*pcm);
    r.effects = { shaperOf() };
    const NoControls off;
    EditorController c (r, pcm);
    CHECK (c.apply (cmd ("transient", 0, 0, "1 1 0.5")).kind == Applied::Kind::refused);
    CHECK (c.recipe() == r);
}

TEST_CASE ("shaper controls: added on at 0 dB and changes no bit; its switch works both ways without a question; Undo, Redo", "[editor][controller][transient][d77]")
{
    auto pcm = stereo();
    pcm->channels[0][7] = -0.0f;
    pcm->channels[1][9] = -0x1p-149f;
    EditorController c (recipeFor (*pcm), pcm);
    const auto plain = sound (c);
    const auto same = [] (const Channels& a, const Channels& b) { for (std::size_t k = 0; k < a.size(); ++k) if (! sameBits (a[k], b[k])) return false; return a.size() == b.size(); };
    REQUIRE (c.apply (cmd ("effect-add", 0, 0, "Transient shaper")).kind == Applied::Kind::recipe);
    CHECK (c.view().history.back().first == "Add shaper");
    CHECK_FALSE (c.recipe().effects[0].bypass);
    CHECK (std::get<rc::TransientParams> (c.recipe().effects[0].params) == rc::TransientParams { 0, 0, 0.5 });
    CHECK (c.recipe().schemaVersion == recipeFor (*pcm).schemaVersion);
    CHECK (same (sound (c), plain));
    CHECK (c.view().effects[0].detail == "Attack 0.0 \xc2\xb7 sustain 0.0 dB");
    CHECK (c.view().effects[0].editable);
    CHECK (c.view().effects[0].withoutControls.empty());
    REQUIRE (c.apply (cmd ("transient", 0, 0, "12 -12 1")).kind == Applied::Kind::recipe);
    const auto shaped = sound (c);
    CHECK_FALSE (same (shaped, plain));
    for (int round = 0; round < 2; ++round)
        for (const int on : { 0, 1 })
        {
            CHECK (c.warningBefore (cmd ("effect", on, 0)).empty());
            REQUIRE (c.apply (cmd ("effect", on, 0)).kind == Applied::Kind::recipe);
            CHECK (same (sound (c), on ? shaped : plain));
        }
    REQUIRE (c.session().undoDepth() == 6);
    while (c.session().undoDepth() > 0) REQUIRE (c.apply (cmd ("undo")).kind == Applied::Kind::recipe);
    CHECK (c.recipe() == recipeFor (*pcm));
    while (c.apply (cmd ("redo")).kind == Applied::Kind::recipe) {}
    CHECK (same (sound (c), shaped));
}

TEST_CASE ("shaper controls: the ranges; outside them it is refused with the reason and nothing changes; a drag is one step", "[editor][controller][transient][d74][d77]")
{
    auto pcm = stereo();
    EditorController c (recipeFor (*pcm), pcm);
    REQUIRE (c.apply (cmd ("effect-add", 0, 0, "Transient shaper")).kind == Applied::Kind::recipe);
    for (const auto* good : { "12 -12 1", "-12 12 0", "0.1 -0.1 0.01", "6 -3 0.35" }) { REQUIRE (c.apply (cmd ("transient", 0, 0, good)).kind == Applied::Kind::recipe); CHECK (c.renderForAudition().ok()); }
    const auto before = c.recipe();
    const auto depth = c.session().undoDepth();
    for (const auto* bad : { "12.1 0 0.5", "0 -12.1 0.5", "0 0 1.1", "0 0 -0.1", "0 0", "a b c", "nan 0 0.5", "inf 0 0.5", "" })
    {
        INFO (bad);
        const auto a = c.apply (cmd ("transient", 0, 0, bad));
        CHECK (a.kind == Applied::Kind::refused);
        REQUIRE (a.errors.size() == 1);
        CHECK (c.recipe() == before);
        CHECK (c.session().undoDepth() == depth);
    }
    for (int i = 0; i < 40; ++i) { auto x = cmd ("transient", 0, 0, std::to_string (6.1 + i * 0.1) + " -3 0.35"); x.continues = i > 0; REQUIRE (c.apply (x).kind == Applied::Kind::recipe); }
    CHECK (c.session().undoDepth() == depth + 1);
    CHECK (c.view().history.back().first == "Attack +10.0 dB");
    REQUIRE (c.apply (cmd ("undo")).kind == Applied::Kind::recipe);
    CHECK (c.recipe() == before);
}
