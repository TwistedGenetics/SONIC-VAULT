// sv_editor's EditorController: the variant A window's commands applied to an EditSession, one undo step
// per command with a descriptive label; stages switched off and on again restore their values; the
// renderer's refusals, the recipe id and the render key shown are the engine's own; slices; refused edits
// leave nothing behind; interface-only and host commands never change the recipe.
#include "EditorTestSupport.h"
#include "sv/editor/EditorController.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Renderer.h"
#include <catch2/catch_test_macros.hpp>
#include <cmath>

using namespace sv::editor;
namespace rc = sv::recipe;
namespace rd = sv::render;

namespace {

std::shared_ptr<rd::SourcePcm> tonePcm (std::int64_t frames = 88200, int rate = 44100)
{
    auto p = std::make_shared<rd::SourcePcm>();
    p->sampleRate = rate;
    p->channels.assign (2, std::vector<float> ((std::size_t) frames));
    for (std::int64_t n = 0; n < frames; ++n)
        for (int c = 0; c < 2; ++c)
            p->channels[(std::size_t) c][(std::size_t) n] = (float) ((0.5 - 0.2 * c) * std::sin (2 * 3.14159265358979323846 * 330.0 * n / rate + 0.3 * c));
    return p;
}

rc::Recipe neutralFor (const rd::SourcePcm& p)
{
    return rc::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", rd::pcmHash (p), p.sampleRate, (std::int64_t) p.channels.size(), p.frames() });
}

Command cmd (std::string name, std::int64_t a = 0, std::int64_t b = 0, std::string text = {})
{
    Command c;
    c.name = std::move (name);
    c.a = a;
    c.b = b;
    c.text = std::move (text);
    return c;
}

const StageView& stageOf (const EditorView& v, const std::string& n)
{
    for (const auto& s : v.stagesBefore) if (s.number == n) return s;
    for (const auto& s : v.stagesAfter) if (s.number == n) return s;
    throw std::runtime_error ("no stage " + n);
}

bool isHex64 (const std::string& s)
{
    if (s.size() != 64) return false;
    for (char ch : s) if (! ((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f'))) return false;
    return true;
}

} // namespace

TEST_CASE ("controller: window commands edit the recipe, one labelled undo step each; history jumps restore exact states", "[editor][controller]")
{
    auto pcm = tonePcm();
    EditorController c (neutralFor (*pcm), pcm);
    c.setOpenedLabel ("Opened version 3");
    auto v = c.view();
    REQUIRE (v.history.size() == 1);
    CHECK (v.history[0].first == "Opened version 3");
    CHECK (v.history[0].second == "saved");
    CHECK (v.historyCurrent == 0);
    CHECK (v.refusals.empty());
    CHECK (isHex64 (v.renderKey));
    CHECK_FALSE (stageOf (v, "2").on);
    CHECK (stageOf (v, "2").value == "whole file");
    CHECK (v.slices == std::vector<std::int64_t> { 0 });

    std::vector<std::string> hashes { c.session().recipeHash() };
    auto a = c.apply (cmd ("region", 80000, 1000));
    CHECK (a.kind == Applied::Kind::recipe);
    hashes.push_back (c.session().recipeHash());
    CHECK (c.recipe().region.startFrame == 1000);
    CHECK (c.recipe().region.endFrame == 80000);
    a = c.apply (cmd ("pitch", 3, 0, "0"));
    CHECK (a.kind == Applied::Kind::recipe);
    hashes.push_back (c.session().recipeHash());
    CHECK (c.recipe().pitch.transposeSemitones == 3);
    a = c.apply (cmd ("stage", 1, 0, "10"));
    CHECK (a.kind == Applied::Kind::recipe);
    hashes.push_back (c.session().recipeHash());
    REQUIRE (c.recipe().level.normalise.mode == rc::NormaliseMode::peak);
    CHECK (*c.recipe().level.normalise.target == EditSession::defaultPeakNormaliseDb);

    v = c.view();
    REQUIRE (v.history.size() == 4);
    CHECK (v.history[1].first == "Region 1,000 \xe2\x80\x93 80,000");
    CHECK (v.history[2].first == "Pitch +3 st");
    CHECK (v.history[2].second == "repitch");
    CHECK (v.history[3].first == "Normalise \xe2\x88\x92" "0.3 dBFS");
    CHECK (v.history[3].second == "now");
    CHECK (v.historyCurrent == 3);
    CHECK (v.undoLabel == "Normalise \xe2\x88\x92" "0.3 dBFS");
    CHECK (stageOf (v, "2").on);
    CHECK (stageOf (v, "2").value == "1,000 \xe2\x80\x93 80,000");
    CHECK (stageOf (v, "10").value == "peak \xe2\x88\x92" "0.3 dBFS");
    CHECK (v.semitones == 3);
    CHECK (v.recipeId == rc::recipeHash (c.recipe()));
    CHECK (v.modified);

    // an edit that changes nothing adds no step
    CHECK (c.apply (cmd ("stage", 1, 0, "10")).kind == Applied::Kind::view);
    CHECK (c.session().undoDepth() == 3);

    CHECK (c.apply (cmd ("undo")).kind == Applied::Kind::recipe);
    CHECK (c.session().recipeHash() == hashes[2]);
    v = c.view();
    CHECK (v.historyCurrent == 2);
    CHECK (v.history[3].second == "redo");
    CHECK (v.redoLabel == "Normalise \xe2\x88\x92" "0.3 dBFS");
    CHECK (c.apply (cmd ("redo")).kind == Applied::Kind::recipe);
    CHECK (c.session().recipeHash() == hashes[3]);
    for (int target : { 0, 2, 1, 3, 0 })
    {
        c.apply (cmd ("history", target));
        CHECK (c.session().recipeHash() == hashes[(std::size_t) target]);
        CHECK (c.view().historyCurrent == target);
    }
    CHECK_FALSE (c.view().modified);
    CHECK (c.apply (cmd ("undo")).kind == Applied::Kind::refused);
}

TEST_CASE ("controller: a stage switched off writes the neutral value and switching it on restores it", "[editor][controller]")
{
    auto pcm = tonePcm();
    EditorController c (neutralFor (*pcm), pcm);
    auto& s = c.session();
    REQUIRE (s.setGain (-4.5).changed);
    REQUIRE (s.setLoop (20000, 60000).changed);
    REQUIRE (s.setLoopCrossfade (1000, rc::Curve::equalPower).changed);
    REQUIRE (s.setFadeOut (2646, rc::Curve::equalPower).changed);
    REQUIRE (s.setPeakNormalise (-1.0).changed);
    REQUIRE (c.apply (cmd ("region", 1000, 80000)).kind == Applied::Kind::recipe);
    auto v = c.view();
    CHECK (stageOf (v, "9").on);
    CHECK (stageOf (v, "9").value == "\xe2\x88\x92" "4.5 dB");
    CHECK (stageOf (v, "7").value == "forward \xc2\xb7 20,000 \xe2\x80\x93 60,000 \xc2\xb7 crossfade 1,000 fr");
    CHECK (stageOf (v, "8").value == "out 60 ms \xc2\xb7 2,646 fr \xc2\xb7 eq. power");
    REQUIRE (v.fadeOut.has_value());
    CHECK (v.fadeOutLabel == "Fade out 60 ms");
    CHECK (v.fadeOut->first == 80000 - 2646);
    CHECK (v.fadeOut->second == 80000);
    REQUIRE (c.apply (cmd ("pitch", -5, 0, "37")).kind == Applied::Kind::recipe);
    CHECK (c.view().cents == 37);
    const auto before = s.recipeHash();

    for (const std::string n : { "2", "5a", "7", "8", "9", "10" })
    {
        INFO ("stage " << n);
        const auto off = c.apply (cmd ("stage", 0, 0, n));
        CHECK (off.kind == Applied::Kind::recipe);
        CHECK (s.recipeHash() != before);
    }
    const auto& r = c.recipe();
    CHECK (r.region.startFrame == 0);
    CHECK (r.region.endFrame == pcm->frames());
    CHECK (r.pitch.transposeSemitones == 0);
    CHECK (r.pitch.fineCents == 0);
    CHECK_FALSE (r.loop.enabled);
    CHECK (r.envelope.fadeOut.frames == 0);
    CHECK (r.level.gainDb == 0);
    CHECK (r.level.normalise.mode == rc::NormaliseMode::none);
    v = c.view();
    CHECK_FALSE (v.pitchOn);
    CHECK (v.semitones == -5);   // the bypassed value is still shown
    for (const std::string n : { "2", "7", "8", "9", "10" }) CHECK_FALSE (stageOf (v, n).on);

    // on again, in another order: every value comes back exactly
    for (const std::string n : { "10", "9", "8", "7", "5a", "2" })
    {
        INFO ("stage " << n);
        CHECK (c.apply (cmd ("stage", 1, 0, n)).kind == Applied::Kind::recipe);
    }
    CHECK (s.recipeHash() == before);
    CHECK (c.view().pitchOn);
    // twelve steps since `before` (six off, six on): undoing them all returns to it
    for (int i = 0; i < 12; ++i) REQUIRE (s.undo());
    CHECK (s.recipeHash() == before);

    // nothing to restore: refused, nothing changed
    EditorController fresh (neutralFor (*pcm), pcm);
    CHECK (fresh.apply (cmd ("stage", 1, 0, "9")).kind == Applied::Kind::refused);
    CHECK (fresh.apply (cmd ("stage", 1, 0, "2")).kind == Applied::Kind::refused);
    CHECK (fresh.apply (cmd ("stage", 1, 0, "3")).kind == Applied::Kind::refused);   // DC removal: proposed, unreviewed
    CHECK (fresh.apply (cmd ("stage", 1, 0, "1")).kind == Applied::Kind::refused);   // Source is not switched
    CHECK (fresh.session().undoDepth() == 0);
    CHECK_FALSE (fresh.view().stagesBefore[2].unavailable.empty());
}

TEST_CASE ("controller: refusals, recipe id and render key are the renderer's; refused stages can only be switched off", "[editor][controller]")
{
    auto pcm = tonePcm();
    rc::Recipe r = neutralFor (*pcm);
    r.time.mode = rc::TimeMode::bpmSync;
    r.time.sourceBpm = 170.0;
    r.time.targetBpm = 174.0;
    r.time.algorithm = rc::TimeAlgorithm::transparent;
    r.time.transientPreserve = true;
    r.effects.push_back ({ "2c8f3b51-4d66-5e7f-9a01-b2c3d4e5f6a7", false, "tg.eracrush/1", std::nullopt, rc::VintageSamplerParams { rc::SamplerMachine::sp1200, 0.3, 1.0 } });
    r.effects.push_back ({ "1b7e2a40-3c55-5d6e-8f90-a1b2c3d4e5f6", false, "tg.eq.biquad/1", std::nullopt,
                           rc::EqParams { rc::EqPhase::minimum, { { rc::EqBandKind::highpass, 40.0, 0.0, 0.7071 } } } });
    REQUIRE (rc::validate (r).empty());
    EditorController c (r, pcm);
    auto v = c.view();
    const auto refused = rd::checkRenderable (r);
    REQUIRE (refused.size() == 2);
    REQUIRE (v.refusals.size() == 2);
    CHECK (v.refusals[0] == refused[0].message);
    CHECK (v.refusals[1] == refused[1].message);
    CHECK (v.renderKey == "none (does not render)");
    CHECK (v.timeOn);
    CHECK (v.timeMode == 0);
    CHECK (v.tempoFrom == 170);
    CHECK (v.tempoTo == 174);
    CHECK_FALSE (v.timeUnavailable.empty());
    REQUIRE (v.effects.size() == 2);
    CHECK (v.effects[0].name == "Vintage sampler");
    CHECK (v.effects[0].detail == "SP-1200 style \xc2\xb7 drive 0.30");
    CHECK (v.effects[0].unavailable.find ("vintage_sampler") != std::string::npos);
    CHECK (v.effects[1].name == "Filter");
    CHECK (v.effects[1].detail == "High-pass 40 Hz \xc2\xb7 12 dB/oct");
    CHECK (v.effects[1].unavailable.empty());

    CHECK (c.apply (cmd ("time-mode", 1)).kind == Applied::Kind::refused);
    CHECK (c.apply (cmd ("pitch-mode", 1)).kind == Applied::Kind::refused);
    CHECK (c.session().undoDepth() == 0);
    CHECK (c.apply (cmd ("time-mode", 5)).kind == Applied::Kind::recipe);
    CHECK (c.recipe().time == rc::Time {});
    CHECK (c.view().history.back().first == "Time stretch off");
    CHECK (c.apply (cmd ("effect", 0, 0, "Vintage sampler")).kind == Applied::Kind::recipe);
    CHECK (c.recipe().effects[0].bypass);
    CHECK (c.view().history.back().first == "Bypass vintage sampler");
    // now it renders: the key shown is FileRenderer's, and the render made with it has that key
    v = c.view();
    CHECK (v.refusals.empty());
    REQUIRE (isHex64 (v.renderKey));
    rd::FileRenderer renderer;
    const rd::MemoryPcmSource src (*pcm);
    svtest::TempDir tmp;
    const sv::contracts::CancelToken never;
    auto rendered = renderer.render (src, c.recipe(), EditorController::defaultSettings(), tmp.path, never);
    REQUIRE (rendered);
    CHECK (sv::contracts::renderKeyDigest (rendered->key) == v.renderKey);
    CHECK (v.recipeId == rendered->key.recipeHash);
    // a refused effect cannot be switched on again: the renderer's message, nothing changed
    const auto hash = c.session().recipeHash();
    auto on = c.apply (cmd ("effect", 1, 0, "Vintage sampler"));
    CHECK (on.kind == Applied::Kind::refused);
    REQUIRE (on.errors.size() == 1);
    CHECK (on.errors[0].find ("vintage_sampler") != std::string::npos);
    CHECK (c.session().recipeHash() == hash);
    // the audition render is the renderer's own
    auto heard = c.renderForAudition();
    auto direct = rd::renderAudio (*pcm, c.recipe());
    REQUIRE (heard);
    REQUIRE (direct);
    CHECK (heard->channels == direct->channels);
}

TEST_CASE ("controller: effects are added, bypassed and reordered; only built effects can be added", "[editor][controller]")
{
    auto pcm = tonePcm();
    EditorController c (neutralFor (*pcm), pcm);
    CHECK (c.apply (cmd ("effect-add", 0, 0, "Equaliser")).kind == Applied::Kind::recipe);
    CHECK (c.apply (cmd ("effect-add", 0, 0, "Stereo width")).kind == Applied::Kind::recipe);
    CHECK (c.apply (cmd ("effect-add", 0, 0, "Compressor")).kind == Applied::Kind::refused);
    auto v = c.view();
    REQUIRE (v.effects.size() == 2);
    CHECK (v.effects[0].name == "Equaliser");
    CHECK (v.effects[0].detail == "flat");
    CHECK (v.effects[1].name == "Stereo width");
    CHECK (v.effects[1].detail == "100 % \xc2\xb7 no change");   // SV-BETA-002: said, not left to be heard
    CHECK (v.refusals.empty());
    CHECK (c.apply (cmd ("effect-move", 1, 0)).kind == Applied::Kind::recipe);
    CHECK (c.recipe().effects[0].algorithm == "tg.width/1");
    CHECK (c.view().history.back().first == "Move stereo width");
    CHECK (c.apply (cmd ("effect", 0, 1)).kind == Applied::Kind::recipe);
    CHECK (c.recipe().effects[1].bypass);
    CHECK (c.apply (cmd ("effect", 1, 1)).kind == Applied::Kind::recipe);
    CHECK_FALSE (c.recipe().effects[1].bypass);
    CHECK (c.apply (cmd ("effect", 1, 7)).kind == Applied::Kind::refused);
    CHECK (c.apply (cmd ("effect-move", 0, 9)).kind == Applied::Kind::refused);
}

TEST_CASE ("controller: slices from the window become session slices; the region start is implicit", "[editor][controller]")
{
    auto pcm = tonePcm();
    EditorController c (neutralFor (*pcm), pcm);
    REQUIRE (c.apply (cmd ("region", 1000, 80000)).kind == Applied::Kind::recipe);
    Command detected = cmd ("slices-detected", 4, 2);
    detected.frames = { 1000, 20750, 40500, 60250 };   // the window's list: the region start first
    CHECK (c.apply (detected).kind == Applied::Kind::recipe);
    CHECK (c.session().slices() == std::vector<std::int64_t> { 20750, 40500, 60250 });
    auto v = c.view();
    CHECK (v.slices == std::vector<std::int64_t> { 1000, 20750, 40500, 60250 });
    CHECK (v.history.back().first == "Detect 4 slices");
    CHECK (v.history.back().second == "now");
    CHECK (c.session().undoLabels().back() == "Detect 4 slices\tequal");
    CHECK (c.apply (cmd ("slice-remove", 1000)).kind == Applied::Kind::refused);
    CHECK (c.apply (cmd ("slice-remove", 40500)).kind == Applied::Kind::recipe);
    CHECK (c.apply (cmd ("slice-add", 30000)).kind == Applied::Kind::recipe);
    CHECK (c.session().slices() == std::vector<std::int64_t> { 20750, 30000, 60250 });
    CHECK (c.session().sliceRecipes().size() == 4);
    c.apply (cmd ("undo"));
    c.apply (cmd ("undo"));
    CHECK (c.session().slices() == std::vector<std::int64_t> { 20750, 40500, 60250 });
    // a slice outside the region is refused
    CHECK (c.apply (cmd ("slice-add", 85000)).kind == Applied::Kind::refused);
}

TEST_CASE ("controller: a refused edit leaves no state and no undo step; view and host commands never touch the recipe", "[editor][controller]")
{
    auto pcm = tonePcm();
    EditorController c (neutralFor (*pcm), pcm);
    REQUIRE (c.apply (cmd ("region", 1000, 5000)).kind == Applied::Kind::recipe);
    // the new start lies beyond the old end: the end moves first, so every intermediate state is valid
    CHECK (c.apply (cmd ("region", 6000, 9000)).kind == Applied::Kind::recipe);
    CHECK (c.recipe().region.startFrame == 6000);
    CHECK (c.recipe().region.endFrame == 9000);
    const auto hash = c.session().recipeHash();
    const auto depth = c.session().undoDepth();
    // the start is valid, the end is beyond the source: the half-done edit is cancelled
    auto bad = c.apply (cmd ("region", 2000, pcm->frames() + 10));
    CHECK (bad.kind == Applied::Kind::refused);
    CHECK_FALSE (bad.errors.empty());
    CHECK (c.session().recipeHash() == hash);
    CHECK (c.session().undoDepth() == depth);
    CHECK_FALSE (c.session().canRedo());
    CHECK (c.apply (cmd ("pitch", 1, 0, "abc")).kind == Applied::Kind::refused);

    for (const char* name : { "view-tab", "lanes", "snap", "playhead", "slice-select", "follow", "keys-mode", "note-names" })
        CHECK (c.apply (cmd (name, 1)).kind == Applied::Kind::view);
    for (const char* name : { "save", "render", "export", "close", "version", "save-variation", "audition", "play", "stop", "loop",
                              "note-on", "note-off", "play-slice", "copy-as", "name", "collection" })
        CHECK (c.apply (cmd (name, 60, 96)).kind == Applied::Kind::host);
    CHECK (c.apply (cmd ("no-such-command")).kind == Applied::Kind::unknown);
    CHECK (c.session().recipeHash() == hash);   // the auditioned note is never stored (doc 11 §1.4)
    CHECK (c.session().undoDepth() == depth);
}

TEST_CASE ("controller: thousands separators and a source that is not the recipe's", "[editor][controller]")
{
    CHECK (groupedNumber (0) == "0");
    CHECK (groupedNumber (999) == "999");
    CHECK (groupedNumber (1000) == "1,000");
    CHECK (groupedNumber (186782) == "186,782");
    CHECK (groupedNumber (1234567) == "1,234,567");
    auto pcm = tonePcm();
    rc::Recipe r = neutralFor (*pcm);
    r.source.audioHash = "xxh3-128:00000000000000000000000000000000";
    EditorController c (r, pcm);
    const auto v = c.view();
    CHECK (v.renderKey == "none (does not render)");
    CHECK_FALSE (v.refusals.empty());
    CHECK (v.stagesBefore[0].value == "changed: not the recipe's audio");
}

TEST_CASE ("controller: a drag is one undo step from where it began to where it ended", "[editor][controller]")
{
    auto pcm = tonePcm();
    EditorController c (neutralFor (*pcm), pcm);
    REQUIRE (c.apply (cmd ("region", 1000, 80000)).kind == Applied::Kind::recipe);
    const auto start = c.session().recipeHash();
    const auto depth = c.session().undoDepth();
    auto drag = [&] (std::int64_t s, bool continues)
    {
        auto x = cmd ("region", s, 80000);
        x.continues = continues;
        return c.apply (x);
    };
    CHECK (drag (2000, false).kind == Applied::Kind::recipe);   // the drag's first step
    CHECK (drag (3000, true).kind == Applied::Kind::recipe);
    CHECK (drag (4000, true).kind == Applied::Kind::recipe);
    CHECK (c.session().undoDepth() == depth + 1);
    CHECK (c.recipe().region.startFrame == 4000);
    CHECK (c.view().history.back().first == "Region 4,000 \xe2\x80\x93 80,000");
    // refused in the middle of the drag: the drag's last good state stands
    CHECK (drag (90000, true).kind == Applied::Kind::refused);
    CHECK (c.recipe().region.startFrame == 4000);
    CHECK (c.session().undoDepth() == depth + 1);
    c.apply (cmd ("undo"));
    CHECK (c.session().recipeHash() == start);
    c.apply (cmd ("redo"));
    CHECK (c.recipe().region.startFrame == 4000);
    // a drag that ends where it began leaves no step and nothing to redo
    CHECK (drag (5000, false).kind == Applied::Kind::recipe);
    CHECK (drag (4000, true).kind == Applied::Kind::recipe);
    CHECK (c.recipe().region.startFrame == 4000);
    CHECK (c.session().undoDepth() == depth + 1);
    CHECK_FALSE (c.session().canRedo());
    // D-59: nor does it take the redo steps away, which a drag that does change something does
    c.apply (cmd ("undo"));
    REQUIRE (c.session().redoLabels().size() == 1);
    CHECK (drag (5000, false).kind == Applied::Kind::recipe);
    CHECK_FALSE (c.session().canRedo());
    CHECK (drag (1000, true).kind == Applied::Kind::recipe);
    CHECK (c.session().undoDepth() == depth);
    REQUIRE (c.session().redoLabels().size() == 1);
    CHECK (drag (6000, true).kind == Applied::Kind::recipe);   // on again in the same drag, and back again
    CHECK (drag (1000, true).kind == Applied::Kind::recipe);
    REQUIRE (c.session().redoLabels().size() == 1);
    c.apply (cmd ("redo"));
    CHECK (c.recipe().region.startFrame == 4000);
    CHECK (c.session().undoDepth() == depth + 1);
    // a continuing command after another command starts a new step (it does not replace the other one)
    REQUIRE (c.apply (cmd ("pitch", 2, 0, "0")).kind == Applied::Kind::recipe);
    CHECK (drag (6000, true).kind == Applied::Kind::recipe);
    CHECK (c.session().undoDepth() == depth + 3);
    CHECK (c.recipe().pitch.transposeSemitones == 2);
}
