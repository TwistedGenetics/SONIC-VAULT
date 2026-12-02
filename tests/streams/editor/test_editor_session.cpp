// sv_editor: markers, selection, loops, zero-crossing snapping, silence trimming, edits mapped to
// recipe stages, undo and redo restoring exact recipe states, and audition of a processed sample on
// the real-time engine without real-time violations.
#include "EditorTestSupport.h"
#include "sv/core/Realtime.h"
#include "sv/editor/Audition.h"
#include "sv/editor/EditSession.h"
#include "sv/render/Render.h"
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <random>

using namespace sv::editor;
namespace rc = sv::recipe;
namespace rd = sv::render;

namespace {

std::shared_ptr<rd::SourcePcm> sinePcm (std::int64_t frames, int rate, double hz, double phase, int channels = 2)
{
    auto p = std::make_shared<rd::SourcePcm>();
    p->sampleRate = rate;
    p->channels.assign ((std::size_t) channels, std::vector<float> ((std::size_t) frames));
    for (std::int64_t n = 0; n < frames; ++n)
        for (int c = 0; c < channels; ++c)
            p->channels[(std::size_t) c][(std::size_t) n] = (float) ((0.8 - 0.3 * c) * std::sin (2 * 3.14159265358979323846 * hz * n / rate + phase));
    return p;
}

rc::Recipe recipeFor (const rd::SourcePcm& p)
{
    return rc::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", rd::pcmHash (p), p.sampleRate, (std::int64_t) p.channels.size(), p.frames() });
}

} // namespace

TEST_CASE ("markers, crop and selection map to the region; selection is not part of the recipe", "[editor][session]")
{
    auto pcm = sinePcm (10000, 44100, 220, 0.1);
    EditSession s (recipeFor (*pcm), pcm);
    const std::string original = s.recipeHash();
    CHECK_FALSE (s.isModified());

    s.setSelection (7000, 2000);
    CHECK (s.selection() == Selection { 2000, 7000 });
    s.setSelection (-5, 20000);
    CHECK (s.selection() == Selection { 0, 10000 });
    CHECK (s.recipeHash() == original);    // the selection never changes the recipe
    CHECK (s.undoDepth() == 0);            // nor the history

    CHECK (s.setStartMarker (1000).changed);
    CHECK (s.setEndMarker (9000).changed);
    CHECK (s.recipe().region.startFrame == 1000);
    CHECK (s.recipe().region.endFrame == 9000);
    CHECK (s.isModified());

    s.setSelection (2500, 6000);
    CHECK (s.cropToSelection().changed);
    CHECK (s.recipe().region.startFrame == 2500);
    CHECK (s.recipe().region.endFrame == 6000);
    CHECK (s.undoLabel() == "Crop");

    // refused edits change nothing and add no history
    const auto before = s.recipeHash();
    const auto depth = s.undoDepth();
    CHECK_FALSE (s.setStartMarker (6000).ok());     // start == end
    CHECK_FALSE (s.setEndMarker (10001).ok());      // past the source
    CHECK_FALSE (s.setStartMarker (-1).ok());
    s.clearSelection();
    CHECK_FALSE (s.cropToSelection().ok());
    CHECK (s.recipeHash() == before);
    CHECK (s.undoDepth() == depth);
    // an edit to the value it already has is not a new state
    CHECK_FALSE (s.setStartMarker (2500).changed);
    CHECK (s.undoDepth() == depth);

    CHECK (s.resetRegion().changed);
    CHECK (s.recipe().region.startFrame == 0);
    CHECK (s.recipe().region.endFrame == 10000);
    CHECK (s.recipeHash() == original);
    CHECK_FALSE (s.isModified());                   // back to the opened state
}

TEST_CASE ("undo and redo restore exact recipe states through a random edit sequence", "[editor][session][undo]")
{
    auto pcm = sinePcm (20000, 48000, 330, 0.7);
    EditSession s (recipeFor (*pcm), pcm);
    std::mt19937 g (12345);
    std::vector<std::string> states { s.recipeHash() };
    std::vector<std::string> canon { rc::canonicalJson (s.recipe()) };
    int applied = 0;
    while (applied < 120)
    {
        EditResult r;
        switch (g() % 9)
        {
            case 0: r = s.setStartMarker ((std::int64_t) (g() % 8000)); break;
            case 1: r = s.setEndMarker (12000 + (std::int64_t) (g() % 8000)); break;
            case 2: r = s.setReverse (g() % 2 == 0); break;
            case 3: r = s.setFadeIn ((std::int64_t) (g() % 3000), (rc::Curve) (g() % 5), (g() % 2) ? std::optional<double> (((int) (g() % 21) - 10) / 10.0) : std::nullopt); break;
            case 4: r = s.setFadeOut ((std::int64_t) (g() % 3000), (rc::Curve) (g() % 5)); break;
            case 5: r = s.setGain (((int) (g() % 200) - 100) / 4.0); break;
            case 6: r = s.setPeakNormalise ((g() % 3) ? std::optional<double> (-((int) (g() % 60)) / 10.0) : std::nullopt); break;
            case 7: { const auto a = s.recipe().region.startFrame; r = s.setLoop (a + 100, a + 2000 + (std::int64_t) (g() % 1000)); break; }
            default: r = s.clearLoop(); break;
        }
        if (! r.changed) continue;
        REQUIRE (rc::validate (s.recipe()).empty());
        states.push_back (s.recipeHash());
        canon.push_back (rc::canonicalJson (s.recipe()));
        ++applied;
    }
    REQUIRE (s.undoDepth() == 120);
    // undo all the way: each step is exactly the previous state
    for (int i = 120; i > 0; --i)
    {
        REQUIRE (s.undo());
        REQUIRE (s.recipeHash() == states[(std::size_t) i - 1]);
        REQUIRE (rc::canonicalJson (s.recipe()) == canon[(std::size_t) i - 1]);
    }
    CHECK_FALSE (s.undo());
    // and redo all the way forward
    for (int i = 1; i <= 120; ++i)
    {
        REQUIRE (s.redo());
        REQUIRE (s.recipeHash() == states[(std::size_t) i]);
    }
    CHECK_FALSE (s.redo());
    // a new edit after undoing drops the redo branch
    s.undo(); s.undo(); s.undo();
    CHECK (s.canRedo());
    const bool newEdit = s.setGain (-1.25).changed || s.setGain (-2.5).changed;
    REQUIRE (newEdit);
    CHECK_FALSE (s.canRedo());
    CHECK (s.undo());
    CHECK (s.recipeHash() == states[117]);
}

TEST_CASE ("a drag is one undo step; the history is bounded", "[editor][session][undo]")
{
    auto pcm = sinePcm (10000, 44100, 100, 0.0);
    EditSession s (recipeFor (*pcm), pcm);
    const auto before = s.recipeHash();
    s.beginGesture ("Drag Start");
    for (int f = 10; f <= 2000; f += 10) REQUIRE (s.setStartMarker (f).changed);
    s.endGesture();
    CHECK (s.undoDepth() == 1);
    CHECK (s.undoLabel() == "Drag Start");
    CHECK (s.recipe().region.startFrame == 2000);
    CHECK (s.undo());
    CHECK (s.recipeHash() == before);
    CHECK (s.redo());
    CHECK (s.recipe().region.startFrame == 2000);
    // a drag that ends where it began leaves no step
    s.beginGesture ("Drag End");
    s.setEndMarker (5000);
    s.setEndMarker (10000);
    s.endGesture();
    CHECK (s.undoDepth() == 1);
    // undo during a drag ends the drag first
    s.beginGesture ("Drag Fade");
    s.setFadeIn (300, rc::Curve::linear);
    CHECK (s.undo());
    CHECK (s.recipe().envelope.fadeIn.frames == 0);
    CHECK_FALSE (s.inGesture());

    for (int i = 0; i < 600; ++i) s.setGain ((i % 2) ? -1.0 : -2.0);
    CHECK (s.undoDepth() == EditSession::maxUndoSteps);
}

TEST_CASE ("fades follow the region, loops stay inside it", "[editor][session]")
{
    auto pcm = sinePcm (10000, 44100, 100, 0.0);
    EditSession s (recipeFor (*pcm), pcm);
    REQUIRE (s.setFadeOut (3000, rc::Curve::equalPower).changed);
    CHECK_FALSE (s.setFadeIn (10001, rc::Curve::linear).ok());
    s.setSelection (0, 2000);
    const auto r = s.cropToSelection();
    REQUIRE (r.changed);
    CHECK (s.recipe().envelope.fadeOut.frames == 2000);
    CHECK_FALSE (r.notes.empty());
    CHECK (s.undo());   // one step restores both the region and the fade
    CHECK (s.recipe().envelope.fadeOut.frames == 3000);
    CHECK (s.recipe().region.endFrame == 10000);

    REQUIRE (s.setLoop (2000, 6000).changed);
    CHECK (s.recipe().loop.enabled);
    CHECK_FALSE (s.setStartMarker (2500).ok());      // would leave the loop outside the region
    CHECK_FALSE (s.setLoop (6000, 2000).ok());
    CHECK_FALSE (s.setLoop (0, 10001).ok());
    s.setSelection (3000, 4000);
    CHECK (s.loopSelection().changed);
    CHECK (*s.recipe().loop.startFrame == 3000);
    CHECK (s.clearLoop().changed);
    CHECK_FALSE (s.recipe().loop.enabled);
    CHECK (s.setStartMarker (2500).changed);
}

TEST_CASE ("markers and loops snap to zero crossings; silence is trimmed from the PCM", "[editor][session][zero]")
{
    const int rate = 48000;
    const double hz = 437.0, phase = 0.3, pi = 3.14159265358979323846;
    auto pcm = sinePcm (9600, rate, hz, phase);
    EditSession s (recipeFor (*pcm), pcm);
    // the first frame whose phase passes 2 pi k (rising crossing), k = 5
    const auto rising5 = (std::int64_t) std::ceil ((2 * pi * 5 - phase) * rate / (2 * pi * hz));
    const auto r = s.setStartMarker (rising5 + 17, { 40, sv::dsp::Slope::rising });
    REQUIRE (r.changed);
    REQUIRE (r.snappedTo.has_value());
    CHECK (*r.snappedTo == rising5);
    CHECK (s.recipe().region.startFrame == rising5);
    // nothing within reach: the position is kept and the note says so
    const auto far = s.setEndMarker (9055, { 2, sv::dsp::Slope::rising });   // rising crossings at 9002 and 9112
    CHECK_FALSE (far.snappedTo.has_value());
    CHECK (s.recipe().region.endFrame == 9055);
    CHECK_FALSE (far.notes.empty());
    // loop points on rising crossings: k = 10 and k = 20
    const auto rising10 = (std::int64_t) std::ceil ((2 * pi * 10 - phase) * rate / (2 * pi * hz));
    const auto rising20 = (std::int64_t) std::ceil ((2 * pi * 20 - phase) * rate / (2 * pi * hz));
    REQUIRE (s.setLoop (rising10 - 9, rising20 + 9, rc::LoopMode::forward, { 40, sv::dsp::Slope::rising }).changed);
    CHECK (*s.recipe().loop.startFrame == rising10);
    CHECK (*s.recipe().loop.endFrame == rising20);

    // silence: 1000 frames of zeros, 2000 of tone, the rest at -70 dBFS
    auto quiet = std::make_shared<rd::SourcePcm>();
    quiet->sampleRate = 44100;
    quiet->channels.assign (2, std::vector<float> (5000, 0.0f));
    for (int n = 1000; n < 3000; ++n) quiet->channels[1][(std::size_t) n] = 0.5f;
    for (int n = 3000; n < 5000; ++n) quiet->channels[0][(std::size_t) n] = (float) std::pow (10.0, -70.0 / 20.0);
    EditSession q (recipeFor (*quiet), quiet);
    REQUIRE (q.trimSilence (-60.0).changed);
    CHECK (q.recipe().region.startFrame == 1000);
    CHECK (q.recipe().region.endFrame == 3000);
    CHECK (q.undoLabel() == "Trim Silence");
    CHECK_FALSE (q.trimSilence (0.0).ok());   // everything at or below 0 dBFS
    // without PCM the tools say so instead of guessing
    EditSession noPcm (recipeFor (*quiet));
    CHECK_FALSE (noPcm.trimSilence (-60).ok());
    CHECK_FALSE (noPcm.setStartMarker (100, { 10 }).notes.empty());
}

TEST_CASE ("audition plays the offline render on the real-time engine without real-time violations", "[editor][session][audition]")
{
    auto pcm = sinePcm (22050, 44100, 330, 0.2);
    EditSession s (recipeFor (*pcm), pcm);
    s.setStartMarker (1000);
    s.setReverse (true);
    s.setFadeIn (441, rc::Curve::sCurve);
    s.setGain (-3.0);
    // the worker's part: render a copy of the current recipe and make a clip
    const auto rendered = rd::renderAudio (*pcm, s.recipe());
    REQUIRE (rendered.ok());
    auto clip = makeAuditionClip (rendered.value(), 44100, 7);
    REQUIRE (clip->frames() == 21050);
    sv::engine::AuditionEngine engine;
    engine.prepare (44100, 512);
    engine.play (clip, false);
    std::vector<float> l (512), r (512);
    float* out[] = { l.data(), r.data() };
    std::vector<float> heard;
    sv::rt::resetViolations();
    for (int block = 0; block < 50; ++block)
    {
        {
            sv::rt::RealtimeScope scope;
            engine.process (out, 2, 512);
        }
        heard.insert (heard.end(), l.begin(), l.end());
    }
    CHECK (sv::rt::violations().allocations == 0);
    CHECK (sv::rt::violations().frees == 0);
    if (sv::rt::blockingInstrumented()) { CHECK (sv::rt::violations().locks == 0); CHECK (sv::rt::violations().io == 0); }
    // what is heard is the render (float32), sample for sample
    double worst = 0;
    for (std::size_t i = 0; i < 20000; ++i) worst = std::max (worst, std::abs ((double) heard[i] - (double) (float) rendered.value().channels[0][i]));
    CHECK (worst < 1e-6);
    engine.stop();
    engine.collectGarbage();
    // a device at another rate gets a converted clip of the right length
    auto at48 = makeAuditionClip (rendered.value(), 48000, 8);
    CHECK (std::abs ((double) at48->frames() - 21050.0 * 48000 / 44100) <= 2);
}

TEST_CASE ("pitch commands keep target = root + transpose; capture needs a root; loop crossfade; labelled history", "[editor][session][pitch]")
{
    auto pcm = sinePcm (30000, 44100, 220, 0.0);
    EditSession s (recipeFor (*pcm), pcm);
    CHECK_FALSE (s.captureTargetNote (29).ok());                // no root note yet
    REQUIRE (s.setRootNote (30).changed);
    REQUIRE (s.captureTargetNote (29).changed);                 // the played F1 captured against root F#1
    CHECK (*s.recipe().pitch.targetNote.value == 29);
    CHECK (s.recipe().pitch.transposeSemitones == -1);
    REQUIRE (s.setTranspose (2, 10).changed);
    CHECK (*s.recipe().pitch.targetNote.value == 32);
    CHECK (s.recipe().pitch.fineCents == 10.0);
    REQUIRE (s.setRootNote (28).changed);
    CHECK (*s.recipe().pitch.targetNote.value == 30);           // follows root + transpose
    CHECK_FALSE (s.setTranspose (49, 0).ok());
    REQUIRE (s.setRootNote (std::nullopt).changed);
    CHECK ((s.recipe().pitch.targetNote.present && ! s.recipe().pitch.targetNote.value));
    CHECK (rd::renderAudio (*pcm, s.recipe()).ok());            // repitched by +2 st 10 ct

    CHECK_FALSE (s.setLoopCrossfade (100, rc::Curve::linear).ok());   // no loop yet
    REQUIRE (s.setLoop (5000, 20000).changed);
    REQUIRE (s.setLoopCrossfade (2000, rc::Curve::equalPower).changed);
    CHECK (rd::renderAudio (*pcm, s.recipe()).ok());
    s.setReverse (true);   // reversed, the audio before the loop is what followed it in the source
    s.setEndMarker (20500);
    CHECK_FALSE (s.setLoopCrossfade (1000, rc::Curve::linear).ok());   // 500 output frames before the loop once reversed

    const std::vector<std::string> expected { "Root Note", "Capture Pitch", "Transpose", "Root Note", "Root Note", "Set Loop", "Loop Crossfade", "Reverse", "Set End" };
    CHECK (s.undoLabels() == expected);
    s.undo(); s.undo();
    CHECK (s.redoLabels() == std::vector<std::string> { "Reverse", "Set End" });
}

TEST_CASE ("Normalise uses the default -0.3 dBFS target, stored explicitly in the recipe (Review 02)", "[editor][session]")
{
    auto pcm = sinePcm (4410, 44100, 220, 0.25);
    EditSession s (recipeFor (*pcm), pcm);
    REQUIRE (s.normaliseToDefaultPeak().ok());
    CHECK (s.recipe().level.normalise.mode == rc::NormaliseMode::peak);
    CHECK (s.recipe().level.normalise.target == -0.3);
    CHECK (EditSession::defaultPeakNormaliseDb == -0.3);
}
