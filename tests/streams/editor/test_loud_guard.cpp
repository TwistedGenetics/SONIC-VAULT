// D-74 (Review 13, ruling 7; owner's decisions D-75, 5 to 8): the question before a very loud sound, Turn Down to Fit, and what the Peak and Output lines say.
// The sounds go through the app's own render, clip and engine code. The app's windows are tested by its self-tests.
#include "EffectTestSupport.h"
#include "sv/editor/Audition.h"
#include "sv/editor/EditorController.h"
#include "sv/editor/EditorDocument.h"
#include "sv/editor/KeyboardAudition.h"
#include "sv/editor/LoudGuard.h"
#include "sv/editor/LoudnessText.h"
#include <algorithm>
#include <type_traits>

using namespace svtest::effects;
using namespace sv::editor;
namespace en = sv::engine;
using Way = SoundGate::Way;
using Outcome = SoundGate::Outcome;

namespace {

Command cmd (std::string name, std::int64_t a = 0, std::int64_t b = 0, std::string text = {}) { Command c; c.name = std::move (name); c.a = a; c.b = b; c.text = std::move (text); return c; }
rd::RenderedAudio audioOf (Channels c, int rate = 44100) { rd::RenderedAudio a; a.sampleRate = rate; a.channels = std::move (c); return a; }
/** Renders of one source, as an editor's are: the engine exchanges no others. */
en::ClipPtr clipOf (double peak, const std::string& name, int id = 1) { static const int one = 0; return makeAuditionClip (audioOf ({ std::vector<double> (88200, peak) }), 44100, id, { &one, 0, 1 }, name); }
std::shared_ptr<rd::SourcePcm> source (float level = 0.5f) { return std::make_shared<rd::SourcePcm> (toPcm ({ noise (22050, 5, level), noise (22050, 9, level) })); }
std::string number (double v) { char b[40]; std::snprintf (b, sizeof b, "%.17g", v); return b; }
/** The largest |sample| an engine puts out in some blocks. */
float hear (en::AuditionEngine& e, int blocks = 4)
{
    std::vector<float> l (512), r (512);
    float* out[] { l.data(), r.data() };
    float top = 0;
    for (int b = 0; b < blocks; ++b) { e.process (out, 2, 512); for (float v : l) top = std::max (top, std::abs (v)); }
    return top;
}
Headroom measured (const EditorController& c)
{
    Headroom h;
    h.wanted (soundName (c.recipe()));
    const auto a = c.renderForAudition();
    if (a.ok()) h.measured (soundName (c.recipe()), rd::peakReport (*a)); else h.failed (soundName (c.recipe()), a.error().message);
    return h;
}

/** An editor's transport and keys as the app has them: one engine behind one gate. */
struct Desk
{
    en::AuditionEngine engine;
    SoundGate gate;
    int asked = 0, withdrawn = 0;
    double askedPeak = 0;
    std::string refused;
    Desk()
    {
        engine.prepare (44100, 512);
        gate.onAsk = [this] (const en::ClipLevel& l) { ++asked; askedPeak = l.peak; };
        gate.onWithdrawn = [this] { ++withdrawn; };
        gate.onRefused = [this] (const std::string& why) { refused = why; };
    }
    Outcome play (en::ClipPtr c, bool loop = false) { return gate.offer (Way::transport, std::move (c), [this, loop] (LoudGuard::Pass p) { engine.play (p.clip(), loop); }); }
    Outcome change (en::ClipPtr c, bool dragging = false)
    { return gate.offer (Way::transport, std::move (c), [this] (LoudGuard::Pass p) { engine.exchangeAtPlace (p.clip(), true, en::AuditionEngine::Place::source, en::AuditionEngine::Curve::equalPower); }, dragging); }
    Outcome note (int key, en::ClipPtr c, float gain = 1) { return gate.offer (Way::note, std::move (c), [this, key, gain] (LoudGuard::Pass p) { (void) engine.noteOn (key, p.clip(), gain); }); }
};

} // namespace

// nothing but a guard makes a Pass: a door that asks for one cannot be opened around the question
static_assert (! std::is_constructible_v<LoudGuard::Pass, en::ClipPtr> && ! std::is_default_constructible_v<LoudGuard::Pass> && ! std::is_convertible_v<en::ClipPtr, LoudGuard::Pass>);

TEST_CASE ("loud guard: more than 6 dB over full scale is asked about, exactly 6 dB is not; unmeasured and not finite do not start", "[editor][loud][d74]")
{
    LoudGuard g;
    using V = LoudGuard::Verdict;
    // the border, in the numbers the guard itself uses
    double at = std::pow (10.0, 6.0 / 20);
    while (rd::levelDb (at) > askOverDb) at = std::nextafter (at, 0);
    while (! (rd::levelDb (std::nextafter (at, 9.0)) > askOverDb)) at = std::nextafter (at, 9.0);
    CHECK (std::abs (at - 1.9952623149688795) < 1e-12);
    for (const double sign : { 1.0, -1.0 })
    {
        CHECK (g.look (clipOf (sign * at, "a")) == V::start);
        CHECK (g.look (clipOf (sign * std::nextafter (at, 9.0), "a")) == V::ask);
    }
    for (const double p : { 0.0, 0x1p-1000, 0.5, 1.0, 1.5 }) CHECK (g.look (clipOf (p, "a")) == V::start);
    CHECK (g.look (clipOf (100, "a")) == V::ask);
    CHECK (g.look (makeAuditionClip (audioOf ({ {} }), 44100, 1, {}, "empty")) == V::start);                  // no frames: silent
    CHECK (g.look (nullptr) == V::refused);
    CHECK (g.look (std::make_shared<en::AudioClip>()) == V::refused);                                          // never measured
    for (const double bad : { std::nan (""), std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity() })
    {
        CHECK (g.look (makeAuditionClip (audioOf ({ { 0.1, bad, 0.1 } }), 44100, 1, {}, "bad")) == V::refused);
        CHECK (LoudGuard::whyRefused (makeAuditionClip (audioOf ({ { bad } }), 44100, 1)).find ("not numbers") != std::string::npos);
    }
    // one loud frame, in the second channel, at the very end
    std::vector<double> l (4410, 0.1), r = l;
    r.back() = -4;
    CHECK (g.look (makeAuditionClip (audioOf ({ l, r }), 48000, 1, {}, "end")) == V::ask);
    CHECK_FALSE (g.pass (clipOf (4, "a")).has_value());
    CHECK (g.pass (clipOf (1, "a")).has_value());
    // a yes is for that render only
    g.accept (clipOf (4, "a"));
    CHECK (g.look (clipOf (4, "a", 9)) == V::start);
    CHECK (g.look (clipOf (4, "b")) == V::ask);
    g.accept (clipOf (4, ""));                                                                                // without a name: asked every time
    CHECK (g.look (clipOf (4, "")) == V::ask);
}

TEST_CASE ("loud guard: the peak in a clip is that render's, for the edit, a slice, the original and a note, at every device rate", "[editor][loud][d74]")
{
    const auto pcm = source();
    auto r = recipeFor (*pcm);
    r.level.gainDb = 20;
    const auto truth = rd::peakReport (*rd::renderAudio (*pcm, r));
    for (const double rate : { 44100.0, 48000.0, 96000.0 })
    {
        rd::PeakReport told;
        const auto c = EditorDocument::processedClip (pcm, r, rate, 1, {}, &told);
        REQUIRE (c.ok());
        REQUIRE ((*c)->level != nullptr);
        CHECK ((*c)->level->peak == truth.peak);
        CHECK (told.peak == truth.peak);
        CHECK ((*c)->level->sound == soundName (r));
        CHECK_FALSE ((*c)->level->original);
        const auto o = EditorDocument::originalClip (*pcm, rate, 2);
        CHECK (o->level->original);
        CHECK (o->level->sound == originalSoundName);
        CHECK (rd::levelDb (truth.peak) - rd::levelDb (o->level->peak) > 19.999);
        const auto a = *rd::renderAudio (*pcm, r);
        for (const double ratio : { 0.5, 1.0, 2.0 }) CHECK (noteClip (a, ratio, rate, 3, soundName (r))->level->peak == truth.peak);
    }
    auto other = r;
    other.level.gainDb = 20.0001;
    CHECK (soundName (other) != soundName (r));
}

TEST_CASE ("loud guard, every way of starting: Play, Play with Repeat, a slice, A/B, keys, MIDI, a list: silent until answered, then heard", "[editor][loud][d74]")
{
    const auto pcm = source();
    EditorController c (recipeFor (*pcm), pcm);
    REQUIRE (c.apply (cmd ("slice-add", 9000)).kind == Applied::Kind::recipe);
    REQUIRE (c.apply (cmd ("gain", 0, 0, "24")).kind == Applied::Kind::recipe);
    const auto edit = *EditorDocument::processedClip (pcm, c.recipe(), 44100, 1);
    const auto slice = *EditorDocument::processedClip (pcm, c.session().sliceRecipes()[1], 44100, 1);
    const auto rendered = *c.renderForAudition();
    const auto key = noteClip (rendered, 1.5, 44100, 3, soundName (c.recipe()));
    struct Entry { const char* name; std::function<Outcome (Desk&)> start; };
    const std::vector<Entry> entries {
        { "Play", [&] (Desk& d) { return d.play (edit); } }, { "Play with Repeat", [&] (Desk& d) { return d.play (edit, true); } }, { "a slice", [&] (Desk& d) { return d.play (slice); } },
        { "a key", [&] (Desk& d) { return d.note (60, key, en::AuditionEngine::velocityGain (127)); } }, { "a quiet MIDI note", [&] (Desk& d) { return d.note (61, key, en::AuditionEngine::velocityGain (40)); } },
        { "an edited sample in a list", [&] (Desk& d) { return d.play (*EditorDocument::processedClip (pcm, c.recipe(), 44100, -7)); } } };
    for (const auto& e : entries)
    {
        INFO (e.name);
        Desk d;
        CHECK (e.start (d) == Outcome::held);
        CHECK (d.asked == 1);
        CHECK (d.askedPeak > 1.99526);
        CHECK (hear (d.engine) == 0);                  // nothing at all: not the edit, not the original
        CHECK (d.engine.clipsStarted() == 0);
        CHECK (d.engine.notesStarted() == 0);
        // Cancel: never heard, and asked again the next time
        d.gate.cancel();
        CHECK (d.withdrawn == 1);
        CHECK_FALSE (d.gate.playAnyway());
        CHECK (hear (d.engine) == 0);
        CHECK (e.start (d) == Outcome::held);
        CHECK (d.asked == 2);
        // Play Anyway: heard as it is, not turned down
        CHECK (d.gate.playAnyway());
        CHECK_FALSE (d.gate.holding());
        CHECK (hear (d.engine) > (std::string (e.name) == "a quiet MIDI note" ? 0.0f : 1.99f));
        // the same sound again needs no second yes
        CHECK (e.start (d) == Outcome::started);
        CHECK (d.asked == 2);
    }
}

TEST_CASE ("loud guard, while something plays: the last safe sound goes on, a drag asks when it is let go, and an old answer starts nothing", "[editor][loud][d74]")
{
    const auto safe = clipOf (0.25, "safe"), loud = clipOf (4, "loud"), louder = clipOf (8, "louder"), quiet = clipOf (0.1, "quiet");
    Desk d;
    REQUIRE (d.play (safe, true) == Outcome::started);
    CHECK (hear (d.engine) == 0.25f);
    // dragged up: held without a question, the old sound untouched
    CHECK (d.change (loud, true) == Outcome::held);
    CHECK (d.change (louder, true) == Outcome::held);
    CHECK (d.asked == 0);
    CHECK_FALSE (d.gate.playAnyway());                 // nobody was asked
    CHECK (hear (d.engine) == 0.25f);
    // back down before letting go: no question at all
    CHECK (d.change (quiet, true) == Outcome::started);
    d.gate.release();
    CHECK (d.asked == 0);
    hear (d.engine);
    CHECK (hear (d.engine) == 0.1f);
    // up, and let go: asked about the newest
    CHECK (d.change (loud, true) == Outcome::held);
    CHECK (d.change (louder, true) == Outcome::held);
    d.gate.release();
    CHECK (d.asked == 1);
    CHECK (d.askedPeak == 8);
    d.gate.release();
    CHECK (d.asked == 1);                              // once
    CHECK (hear (d.engine) == 0.1f);
    REQUIRE (d.gate.playAnyway());
    hear (d.engine);
    CHECK (hear (d.engine) == 8.0f);
    // the edit changes while the question is open: that question goes, and its answer starts nothing
    CHECK (d.change (loud) == Outcome::held);
    d.gate.onlyFor ({ "another edit" });
    CHECK (d.withdrawn == 2);                          // one by the answer, one now
    CHECK_FALSE (d.gate.playAnyway());
    CHECK (d.change (loud) == Outcome::held);
    d.gate.onlyFor ({ "loud", "original" });
    CHECK (d.gate.asking());
    // a safe Play takes the question away; a safe key does not, and does not start the held sound
    CHECK (d.note (60, quiet) == Outcome::started);
    CHECK (d.gate.asking());
    CHECK (d.play (safe) == Outcome::started);
    CHECK_FALSE (d.gate.holding());
    // a chord on a very loud sound: one question
    const int before = d.asked;
    for (int k = 0; k < 4; ++k) CHECK (d.note (60 + k, loud) == Outcome::held);
    CHECK (d.asked == before + 1);
    // something that cannot be played: said, and nothing is held any more
    CHECK (d.play (makeAuditionClip (audioOf ({ { std::nan ("") } }), 44100, 1, {}, "bad")) == Outcome::refused);
    CHECK (d.refused.find ("not numbers") != std::string::npos);
    CHECK_FALSE (d.gate.holding());
}

TEST_CASE ("Turn Down to Fit: ordinary Gain, one undo step, -0.1 dBFS, whatever the edit is; the render before Gain is the same", "[editor][loud][filter][transient][d74]")
{
    const auto pcm = source (0.9f);
    rc::Effect f { "0c6270f9-3f9b-5ced-8d6d-18f970136a4a", false, "tg.svf/1", std::nullopt, rc::FilterParams { rc::FilterShape::lowpass, 900, 1, 24 } };
    rc::Effect w { "0c6270f9-3f9b-5ced-8d6d-18f970136a4c", false, "tg.width/1", std::nullopt, rc::StereoWidthParams { 2, std::nullopt } };
    for (const double gain : { -3.0, 0.0, 12.3, 48.0 })
        for (const auto& fx : { std::vector<rc::Effect> {}, { f }, { w, f } })
        {
            auto r = recipeFor (*pcm);
            r.effects = fx;
            r.region.startFrame = 100;
            r.envelope.fadeOut.frames = 500;
            r.level.gainDb = gain;
            EditorController c (r, pcm);
            const auto h = measured (c);
            const auto fit = c.fit (h);
            if (h.state() != Headroom::State::over) { CHECK_FALSE (fit.ok()); CHECK (fit.why.find ("does not exceed") != std::string::npos); continue; }
            REQUIRE (fit.ok());
            CHECK (c.recipe() == r);                  // asking changes nothing
            REQUIRE (c.turnDownToFit (h).kind == Applied::Kind::recipe);
            CHECK (c.session().undoDepth() == 1);
            const auto after = measured (c);
            REQUIRE (after.report() != nullptr);
            CHECK (std::abs (rd::levelDb (after.report()->peak) - fitPeakDb) < 1e-9);
            CHECK (after.report()->clipped16 + after.report()->clipped24 == 0);
            auto only = r;
            only.level.gainDb = fit.gainDb;
            CHECK (c.recipe() == only);               // that one value and nothing else
            CHECK (c.view().history.back().first == "Turn down to fit");
            CHECK (c.turnDownToFit (after).kind == Applied::Kind::refused);           // it fits now
            CHECK (c.turnDownToFit (h).kind == Applied::Kind::refused);               // the old number is not used again
            REQUIRE (c.apply (cmd ("undo")).kind == Applied::Kind::recipe);
            CHECK (c.recipe() == r);
            CHECK (c.session().undoDepth() == 0);
            REQUIRE (c.apply (cmd ("redo")).kind == Applied::Kind::recipe);
            CHECK (c.recipe() == only);
        }
}

TEST_CASE ("Turn Down to Fit refuses with the reason and changes nothing: measuring, another edit, failed, Normalise, the lowest Gain", "[editor][loud][d74]")
{
    const auto pcm = source();
    const auto refuses = [] (EditorController& c, const Headroom& h, const char* part)
    {
        const auto before = c.recipe();
        const auto a = c.turnDownToFit (h);
        CHECK (a.kind == Applied::Kind::refused);
        REQUIRE (a.errors.size() == 1);
        INFO (a.errors[0]);
        CHECK (a.errors[0].find (part) != std::string::npos);
        CHECK (a.errors[0].find ("Nothing was changed") != std::string::npos);
        CHECK (c.recipe() == before);
        CHECK (c.session().undoDepth() == 0);
    };
    auto r = recipeFor (*pcm);
    r.level.gainDb = 24;
    EditorController c (r, pcm);
    Headroom h;
    refuses (c, h, "still being measured");
    h.wanted (soundName (r));
    refuses (c, h, "still being measured");
    h.failed (soundName (r), "it cannot be made");
    refuses (c, h, "it cannot be made");
    Headroom other;
    other.wanted ("edit of something else");
    other.measured ("edit of something else", rd::peakReport (audioOf ({ { 9 } })));
    refuses (c, other, "still being measured");
    r.level.normalise = { rc::NormaliseMode::peak, 0.0, std::nullopt };
    EditorController n (r, pcm);
    refuses (n, measured (n), "does not exceed");
    Headroom loud;                                   // Normalise to a target over 0 dB, or loudness: over although Normalise is on
    loud.wanted (soundName (r));
    loud.measured (soundName (r), rd::peakReport (audioOf ({ { 1.5 } })));
    refuses (n, loud, "Normalise is on");
    r.level.normalise = {};
    r.level.gainDb = -95;
    EditorController low (r, pcm);
    loud.wanted (soundName (r));
    loud.measured (soundName (r), rd::peakReport (audioOf ({ { std::pow (10.0, 1.2 / 20) } })));
    refuses (low, loud, "\xe2\x88\x92" "96.3 dB, and the lowest is \xe2\x88\x92" "96.0 dB");
}

TEST_CASE ("Turn Down to Fit after a drag of Gain is a step of its own", "[editor][loud][d74]")
{
    const auto pcm = source();
    EditorController c (recipeFor (*pcm), pcm);
    for (int i = 1; i <= 5; ++i) { auto x = cmd ("gain", 0, 0, number (i * 5)); x.continues = i > 1; REQUIRE (c.apply (x).kind == Applied::Kind::recipe); }
    CHECK (c.session().undoDepth() == 1);
    REQUIRE (c.turnDownToFit (measured (c)).kind == Applied::Kind::recipe);
    CHECK (c.session().undoDepth() == 2);
    auto x = cmd ("gain", 0, 0, "1");
    x.continues = true;                               // a drag that was cut off goes on: it must not swallow the step
    REQUIRE (c.apply (x).kind == Applied::Kind::recipe);
    CHECK (c.session().undoDepth() == 3);
}

TEST_CASE ("the Peak line and the Output line, every state, in the approved words", "[editor][loud][d74]")
{
    const auto line = [] (Channels ch, bool original = false) { Headroom h; h.wanted ("x"); h.measured ("x", rd::peakReport (audioOf (std::move (ch)))); return peakLine (h, original); };
    const auto at = [] (double dB) { return std::pow (10.0, dB / 20); };
    using L = LoudLine::Look;
    CHECK (line ({ { at (-3.2) } }).text == "Peak \xe2\x88\x92" "3.2 dBFS");
    CHECK (line ({ { at (-3.2) } }).look == L::plain);
    CHECK (line ({ { 1.0 } }).text == "Peak 0.0 dBFS");
    CHECK (line ({ { 1.0 } }).look == L::plain);
    CHECK (line ({ { at (-0.03) } }).text == "Peak 0.0 dBFS");            // never "-0.0"
    CHECK (line ({ { at (7.4) } }).text == "Over by 7.4 dB");
    CHECK (line ({ { at (7.4) } }).button == "Details");
    CHECK (line ({ { at (7.4) } }).look == L::warning);
    const auto hair = line ({ { std::nextafter (1.0, 2.0) } });
    CHECK (hair.text == "Over by under 0.1 dB");
    CHECK (hair.button.empty());
    CHECK (hair.details);
    CHECK (line ({ { 0, 0 } }).text == "Silent");
    const auto b = line ({ { at (-4) } }, true);
    CHECK (b.text == "Peak \xe2\x88\x92" "4.0 dBFS");
    CHECK (b.note == "Original");
    Headroom h;
    h.wanted ("x");
    CHECK (peakLine (h, false).text == "Peak: measuring\xe2\x80\xa6");
    CHECK (peakLine (h, false).look == L::quiet);
    h.failed ("x", "no");
    CHECK (peakLine (h, false).text == "Peak not known");
    CHECK (line ({ { std::nan ("") } }).text == "Peak not known");

    en::OutputReport o;
    CHECK (outputLine (o).text == "Output: nothing played yet");
    o.peak = 1;
    CHECK (outputLine (o).text == "Output not over 0 dBFS");
    CHECK (outputLine (o).button.empty());
    o.over = 1;
    o.peak = std::nextafter (1.0f, 2.0f);
    CHECK (outputLine (o).text == "Output over 0 dBFS");
    CHECK (outputLine (o).button == "Clear");
    // no line, tooltip or question claims what is not measured
    Fit can { -14.3, {} }, cannot { 0, "Not turned down: x." };
    en::ClipLevel l { "edit", at (14.2), false, false };
    const auto q = loudQuestion (l, &can);
    CHECK (q.title == "This is 14.2 dB over full scale");
    CHECK (q.canFit);
    CHECK (q.fit.find ("Gain to \xe2\x88\x92" "14.3 dB") != std::string::npos);
    CHECK_FALSE (loudQuestion (l, &cannot).canFit);
    CHECK (loudQuestion (l, &cannot).fit == cannot.why);
    CHECK_FALSE (loudQuestion (l, nullptr).canFit);
    std::string all = q.title + q.says + q.advice + q.fit + peakLine (h, false).tooltip + hair.tooltip + outputLine (o).text + b.tooltip;
    for (const auto* word : { "true peak", "True peak", "clipped", "LUFS" }) CHECK (all.find (word) == std::string::npos);
}

TEST_CASE ("the Output line: what the engine really put out, over by three notes that each fit; it stays until Clear", "[editor][loud][d74]")
{
    Desk d;
    const auto fits = clipOf (0.5, "fits");
    REQUIRE (d.note (60, fits) == Outcome::started);
    hear (d.engine);
    CHECK (outputLine (d.engine.outputReport()).text == "Output not over 0 dBFS");
    d.note (64, fits); d.note (67, fits);
    hear (d.engine);
    d.engine.allNotesOff();
    hear (d.engine, 40);
    CHECK (d.asked == 0);
    CHECK (outputLine (d.engine.outputReport()).text == "Output over 0 dBFS");
    d.engine.clearOutputReport();
    CHECK (outputLine (d.engine.outputReport()).text == "Output: nothing played yet");
}

TEST_CASE ("Details: the numbers the files would have, and no title when nothing is over", "[editor][loud][d74]")
{
    Headroom h;
    h.wanted ("x");
    CHECK (loudDetails (h, 44100).rows.empty());
    std::vector<double> l (88200, 0.1), r = l;
    r[62269] = 2.5;
    r[70000] = -1.5;
    h.measured ("x", rd::peakReport (audioOf ({ l, r })));
    const auto d = loudDetails (h, 44100);
    REQUIRE (d.rows.size() == 3);
    CHECK (d.title == "Output exceeds full scale by 8.0 dB");
    CHECK (d.rows[0].second == "**+8.0 dBFS** (sample peak), right, at 0:01.412");
    CHECK (d.rows[1].second == "**2 samples would clip** (no dither)");
    CHECK (d.rows[2].second == "**keeps every value**");
    CHECK (loudDetails (h, 44100, 1).rows[0].second == "**+8.0 dBFS** (sample peak), at 0:01.412");      // one channel has no left
}
