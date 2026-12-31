// The Break view without drawing: numbers, words, Undo and keys (D-74; pictures 1 and 2).
#include "BreaksTestSupport.h"
#include "sv/audio_io/PcmReader.h"
#include "sv/breaks/BreakView.h"
#include "sv/editor/EditorDocument.h"
#include "sv/editor/LoudGuard.h"
#include "sv/recipe/RecipeIO.h"

#include <cstdio>

using namespace svtest::breaks_;
using V = br::BreakView;
using C = br::SliceChoice;

namespace {
struct Sample
{
    std::shared_ptr<sv::render::SourcePcm> pcm = std::make_shared<sv::render::SourcePcm>();
    std::unique_ptr<sv::editor::EditSession> session;
    /** Two bars at 170 in the drawing: 62,269 to 186,787. Clicks at uneven places. */
    Sample (std::int64_t start = 62269, std::int64_t length = 124518, std::int64_t frames = 200000)
    {
        pcm->sampleRate = 44100;
        pcm->channels.assign (2, std::vector<float> ((std::size_t) frames));
        std::mt19937_64 r (3);
        for (std::int64_t hit : { 0, 8100, 16000, 24500, 31400, 47000, 63000, 78500, 94000, 110000 })
            for (std::int64_t i = 0; i < 6000 && start + hit + i < frames; ++i)
                for (auto& c : pcm->channels) c[(std::size_t) (start + hit + i)] += (float) between (r, -30000, 30000) / 32767.0f * (float) std::exp (-(double) i / 900);
        auto rec = sv::recipe::makeNeutral ({ "01890000-0000-7000-8000-000000000001", sv::render::pcmHash (*pcm), 44100, 2, frames });
        rec.region.startFrame = start;
        rec.region.endFrame = start + length;
        session = std::make_unique<sv::editor::EditSession> (rec, pcm);
    }
};
br::Tempo project (std::int64_t id, const char* name, double bpm)
{
    sv::contracts::NodeInfo n;
    n.id = { id };
    n.kind = sv::contracts::NodeKind::songProject;
    n.name = name;
    n.tempoBpm = bpm;
    return *br::projectTempo (n);
}
} // namespace

TEST_CASE ("Break view: the numbers and words of the drawing", "[breaks][view]")
{
    Sample s;
    V v (*s.session, "Amen_Break_Chopped_170");
    CHECK (v.partText() == "1.412 s to 4.236 s");                                 // the drawing's 4.235 is cut off, not rounded
    CHECK (v.formatText() == "124,518 frames, 44.1 kHz stereo");
    // nothing is guessed: no bars, no tempo, no grid
    CHECK (v.bars() == 0);
    CHECK (v.tempoText() == "\u2013");
    CHECK_FALSE (v.tempo().ok());
    CHECK (v.lines().empty());
    CHECK_FALSE (v.canChoose (C::eighth));
    CHECK (v.canChoose (C::hits));
    CHECK_FALSE (v.choose (C::eighth));
    CHECK_FALSE (v.refusal().empty());
    CHECK_FALSE (v.whyNoBreakOut().empty());
    CHECK_FALSE (s.session->canUndo());

    REQUIRE (v.setBars (2));
    CHECK (v.tempoText() == "170.00");
    CHECK (v.tempoNote() == "Worked out from the length, in 4/4");
    CHECK (v.tempo()->origin == br::TempoOrigin::source);
    CHECK_FALSE (s.session->canUndo());                                           // stating bars is no edit
    CHECK (v.sliceNote() == "Not sliced yet. Choose Hits, 1/8 or 1/16.");
    REQUIRE (v.choose (C::eighth));
    CHECK (v.choice() == C::eighth);
    CHECK (v.sliceCount() == 16);
    CHECK (v.undoText() == "Undo Beat Grid Slices");
    CHECK (v.breakOutText() == "Break Out 16 slices\u2026");
    CHECK (v.sliceNote() == "On the grid, not on zero crossings. \u201CHits\u201D keeps the break\u2019s own timing.");
    CHECK (v.timingText().find ("Straight MIDI notes on 1/8") != std::string::npos);
    CHECK (v.whyNoBreakOut().empty());
    const auto lines = v.lines();
    REQUIRE (lines.size() == 17);
    CHECK (lines.front().at.value == 62269);
    CHECK (lines.back().at.value == 186787);
    CHECK (std::count_if (lines.begin(), lines.end(), [] (const auto& l) { return l.level == br::Division::bar; }) == 3);
    for (std::size_t i = 0; i < 15; ++i) CHECK (s.session->slices()[i] == lines[i + 1].at.value);
    REQUIRE (v.choose (C::sixteenth));
    CHECK (v.sliceCount() == 32);
    CHECK (v.lines().size() == 33);

    REQUIRE (v.typeTarget ("174.00"));
    CHECK (v.targetText() == "2.824 s \u2192 2.759 s");
    CHECK (v.targetNote() == "a little faster");
    const auto w = v.ways();
    REQUIRE (w.size() == 2);
    CHECK (w[0].name == "Slices to tempo");
    CHECK (w[0].badge == "Not available yet");
    CHECK_FALSE (w[0].available);
    CHECK (w[1].name == "Classic Akai style");
    CHECK (w[1].badge == "Available");
    CHECK (s.session->recipe().time.mode == sv::recipe::TimeMode::none);          // a target changes nothing
}

TEST_CASE ("Break view: one undo step each, and the bars come back with the slices", "[breaks][view]")
{
    Sample s;
    V v (*s.session, "A");
    REQUIRE (v.setBars (2));
    REQUIRE (v.choose (C::eighth));
    CHECK (s.session->undoDepth() == 1);
    REQUIRE (v.choose (C::eighth));                                               // already so
    CHECK (s.session->undoDepth() == 1);
    REQUIRE (v.setBars (1));                                                      // the slices follow in one step
    CHECK (s.session->undoDepth() == 2);
    CHECK (v.sliceCount() == 8);
    CHECK (v.choice() == C::eighth);
    REQUIRE (v.choose (C::hits));
    CHECK (v.choice() == C::hits);
    CHECK (v.sliceCount() > 5);
    CHECK (v.timingText().find ("own timing") != std::string::npos);
    CHECK (s.session->undoDepth() == 3);
    REQUIRE (v.undo());
    CHECK (v.choice() == C::eighth);
    CHECK (v.bars() == 1);
    REQUIRE (v.undo());
    CHECK (v.bars() == 2);
    CHECK (v.sliceCount() == 16);
    REQUIRE (s.session->redo());                                                  // from the Edit view
    v.refresh();
    CHECK (v.bars() == 1);
    CHECK (v.choice() == C::eighth);
    REQUIRE (v.undo());
    REQUIRE (v.undo());
    CHECK (v.sliceCount() == 1);
    CHECK (v.choice() == C::own);
    CHECK_FALSE (v.undo());
    CHECK (v.undoText() == "Nothing to undo");
}

TEST_CASE ("Break view: a hit at the end of the part belongs to the next bar: no slice of a few frames", "[breaks][view]")
{
    Sample s;
    for (std::int64_t i = 0; i < 6000; ++i)                                       // the next bar's first hit, 100 frames early
        for (auto& c : s.pcm->channels) c[(std::size_t) (186787 - 100 + i)] = (i % 3 == 0 ? 0.9f : -0.8f) * (float) std::exp (-(double) i / 900);
    auto rec = s.session->recipe();
    rec.source.audioHash = sv::render::pcmHash (*s.pcm);
    sv::editor::EditSession session (rec, s.pcm);
    sv::editor::EditResult why;
    const auto plain = session.plannedSlices ({}, why);
    REQUIRE (! plain.empty());
    REQUIRE (186787 - plain.back().frame < 1323);                                 // the detector does find it there
    V v (session, "A");
    REQUIRE (v.choose (C::hits));
    CHECK (v.choice() == C::hits);
    CHECK (session.slices().size() == plain.size() - 1);
    CHECK (186787 - session.slices().back() >= 1323);
}

TEST_CASE ("Break view: a person's markers stay and are counted", "[breaks][view]")
{
    Sample s;
    V v (*s.session, "A");
    REQUIRE (v.setBars (2));
    REQUIRE (s.session->addSlice (62269 + 11000).ok());
    v.refresh();
    CHECK (v.choice() == C::own);
    CHECK (v.sliceNote() == "At the markers you placed.");
    REQUIRE (v.choose (C::eighth));
    CHECK (v.choice() == C::eighth);
    CHECK (v.sliceCount() == 17);
    CHECK (v.sliceNote().find ("1 marker is yours.") != std::string::npos);
    // moved by hand by 11 ms: it is the person's now and stands for its line, just as when 1/8 is chosen with it there
    REQUIRE (s.session->moveSlice (4, s.session->slices()[4] + 500).ok());
    v.refresh();
    CHECK (v.choice() == C::eighth);
    CHECK (v.sliceNote().find ("2 markers are yours.") != std::string::npos);
    CHECK (s.session->undoDepth() == 3);
    REQUIRE (v.choose (C::eighth));
    CHECK (s.session->undoDepth() == 3);
    // moved by 68 ms: its line has no marker now, so these are not the grid's slices
    REQUIRE (s.session->moveSlice (4, s.session->slices()[4] + 3000).ok());
    v.refresh();
    CHECK (v.choice() == C::own);
    CHECK (v.bars() == 2);
}

TEST_CASE ("Break view: what is typed is checked, and refusals change nothing", "[breaks][view]")
{
    Sample s;
    V v (*s.session, "A");
    for (const char* bad : { "", "0", "65", "2.5", "-1", "two", "9999" }) { INFO (bad); CHECK_FALSE (v.setBarsText (bad)); CHECK (v.bars() == 0); CHECK_FALSE (v.refusal().empty()); }
    CHECK (v.setBarsText (" 2 "));
    CHECK (v.refusal().empty());
    CHECK_FALSE (v.setBars (64));                                                 // 5,440 BPM
    CHECK (v.bars() == 2);
    CHECK (v.targetText() == "Type a tempo.");
    CHECK (v.ways()[1].badge == "Needs both tempos");
    CHECK_FALSE (v.typeTarget ("abc"));
    CHECK (v.typedText() == "abc");
    CHECK_FALSE (v.target().has_value());
    CHECK_FALSE (v.typeTarget ("10"));
    CHECK (v.typeTarget ("20"));                                                  // a tempo, but eight times slower
    CHECK (v.targetText().find ("\u2192") == std::string::npos);
    CHECK (v.targetNote().empty());
    CHECK (v.typeTarget ("170.0004"));
    CHECK (v.typeTarget (""));
    CHECK_FALSE (s.session->canUndo());
}

TEST_CASE ("Break view: a song project's tempo is never picked between different ones", "[breaks][view]")
{
    Sample s;
    br::ProjectTempos two { { project (1, "Dark Jungle Track 001", 174), project (2, "Other", 160) }, {} };
    V v (*s.session, "A", two);
    REQUIRE (v.setBars (2));
    v.setTargetChoice (br::TargetChoice::project);
    CHECK (v.project() == -1);
    CHECK (v.targetText() == "Choose a song project.");
    v.chooseProject (0);
    CHECK (v.targetText() == "174.00 BPM");
    CHECK (v.targetNote() == "from this song project");
    CHECK (v.target()->project->name == "Dark Jungle Track 001");
    CHECK (v.ways()[1].available);
    V one (*s.session, "A", { { project (1, "X", 174) }, {} });
    CHECK (one.project() == 0);
    V none (*s.session, "A", { {}, { { { 3 }, "u", "No tempo" } } });
    none.setTargetChoice (br::TargetChoice::project);
    CHECK (none.targetText() == "\u201CNo tempo\u201D has no tempo.");
}

TEST_CASE ("Break view: Break Out is refused where it would not be the break's own tempo, and above 92 slices", "[breaks][view]")
{
    const auto refused = [] (auto edit)
    {
        Sample s;
        V v (*s.session, "A");
        REQUIRE (v.setBars (2));
        REQUIRE (v.choose (C::eighth));
        REQUIRE (v.whyNoBreakOut().empty());
        REQUIRE (edit (*s.session).ok());
        CHECK_FALSE (v.whyNoBreakOut().empty());
        CHECK (v.key (V::Part::breakOut, V::Key::press) == V::Action::none);
        REQUIRE (v.undo());
        CHECK (v.whyNoBreakOut().empty());
        CHECK (v.key (V::Part::breakOut, V::Key::press) == V::Action::breakOut);
    };
    refused ([] (auto& e) { return e.setReverse (true); });
    refused ([] (auto& e) { return e.setTranspose (3, 0); });
    refused ([] (auto& e) { sv::recipe::Time t; t.mode = sv::recipe::TimeMode::ratio; t.ratio = 1.1; t.algorithm = sv::recipe::TimeAlgorithm::akaiClassic; t.akai = sv::recipe::AkaiParams { 1000, std::nullopt }; return e.setTime (t); });
    Sample s (0, 44100 * 17, 44100 * 17);                                         // 12 bars: 96 slices
    V v (*s.session, "A");
    REQUIRE (v.setBars (12));
    REQUIRE (v.choose (C::eighth));
    CHECK (v.sliceCount() == 96);
    CHECK (v.whyNoBreakOut().find ("92 notes") != std::string::npos);
    REQUIRE (v.setBars (11));
    CHECK (v.sliceCount() == 88);
    CHECK (v.whyNoBreakOut().empty());
}

TEST_CASE ("Break view: what Play original plays is the selected part of the source, and its level is that part's", "[breaks][view][loud]")
{
    Sample s;
    for (auto& c : s.pcm->channels) { c[100] = 8.0f; c[62269 + 500] = -3.0f; }      // 18 dB over before the part, 9.5 dB over in it
    auto rec = s.session->recipe();
    rec.source.audioHash = sv::render::pcmHash (*s.pcm);
    rec.level.gainDb = -20;                                                       // the edit is quiet, reversed and pitched: the original is not
    rec.region.reverse = true;
    rec.pitch.transposeSemitones = 5;
    const auto clip = sv::editor::EditorDocument::originalPartClip (s.pcm, rec, 44100, 7);
    REQUIRE (clip.ok());
    CHECK ((*clip)->frames() == 124518);
    REQUIRE ((*clip)->level);
    CHECK ((*clip)->level->original);
    CHECK ((*clip)->level->peak == 3.0);
    CHECK ((*clip)->level->sound == sv::editor::EditorDocument::originalPartName (rec));
    CHECK ((*clip)->samples[1000] == s.pcm->channels[0][62269 + 500]);
    sv::editor::LoudGuard guard;
    CHECK (guard.look (*clip) == sv::editor::LoudGuard::Verdict::ask);
    CHECK_FALSE (guard.pass (*clip).has_value());
    guard.accept (*clip);
    CHECK (guard.look (*clip) == sv::editor::LoudGuard::Verdict::start);
    rec.region.startFrame += 1;                                                   // another part is another sound
    const auto other = sv::editor::EditorDocument::originalPartClip (s.pcm, rec, 44100, 7);
    REQUIRE (other.ok());
    CHECK (guard.look (*other) == sv::editor::LoudGuard::Verdict::ask);
}

TEST_CASE ("Break view: everything by keyboard", "[breaks][view]")
{
    Sample s;
    V v (*s.session, "A", { { project (1, "X", 174), project (2, "Y", 160) }, {} });
    using P = V::Part;
    using K = V::Key;
    using A = V::Action;
    auto at = P::views;
    std::set<int> seen;
    for (std::size_t i = 0; i < V::order().size(); ++i) { seen.insert ((int) at); CHECK (std::string (V::nameOf (at)).size() > 3); CHECK (V::next (V::next (at, false), true) == at); at = V::next (at, false); }
    CHECK (at == P::views);
    CHECK (seen.size() == 11);
    CHECK (v.key (P::barsMore, K::press) == A::done);
    CHECK (v.key (P::bars, K::up) == A::done);
    CHECK (v.bars() == 2);
    CHECK (v.key (P::slices, K::right) == A::done);                               // from nothing: Hits
    CHECK (v.choice() == C::hits);
    CHECK (v.key (P::slices, K::right) == A::done);
    CHECK (v.key (P::slices, K::right) == A::done);
    CHECK (v.choice() == C::sixteenth);
    CHECK (v.key (P::slices, K::right) == A::none);
    CHECK (v.key (P::slices, K::left) == A::done);
    CHECK (v.choice() == C::eighth);
    CHECK (v.key (P::undo, K::press) == A::done);
    CHECK (v.choice() == C::sixteenth);
    CHECK (v.key (P::barsLess, K::press) == A::done);
    CHECK (v.key (P::barsLess, K::press) == A::none);                             // one bar is the least
    CHECK (v.bars() == 1);
    CHECK (v.key (P::target, K::right) == A::done);
    CHECK (v.key (P::tempo, K::down) == A::done);
    CHECK (v.key (P::tempo, K::down) == A::done);
    CHECK (v.project() == 1);
    CHECK (v.key (P::tempo, K::down) == A::none);
    CHECK (v.key (P::target, K::left) == A::done);
    CHECK (v.key (P::views, K::left) == A::showEdit);
    CHECK (v.key (P::close, K::press) == A::close);
    CHECK (v.key (P::play, K::press) == A::play);
}

TEST_CASE ("The owner's test files show what the checklist says (D-77)", "[breaks][owner-files]")
{
    svtest::TempDir tmp;
    const auto made = python ("../../fixtures/owner-checklist/make_files.py", { sv::pathToUtf8 (tmp.path) });
    if (! made) SKIP ("python3 was not found when configuring");
    REQUIRE (*made == 0);
    const auto open = [&] (char number)
    {
        fs::path file;
        for (const auto& e : fs::directory_iterator (tmp.path)) if (e.path().filename().string()[0] == number) file = e.path();
        auto r = sv::audio::PcmReader::open (file);
        REQUIRE (r.ok());
        const auto& info = (*r)->info();
        auto pcm = std::make_shared<sv::render::SourcePcm>();
        pcm->sampleRate = info.sampleRate;
        pcm->channels.assign ((std::size_t) info.channels, std::vector<float> ((std::size_t) info.frames));
        std::vector<float*> to;
        for (auto& c : pcm->channels) to.push_back (c.data());
        REQUIRE ((*r)->read (0, info.frames, to.data()).ok());
        return pcm;
    };
    const auto recipeOf = [] (const std::shared_ptr<sv::render::SourcePcm>& p) { return sv::recipe::makeNeutral ({ "01890000-0000-7000-8000-000000000001", sv::render::pcmHash (*p), (std::int64_t) p->sampleRate, (std::int64_t) p->channels.size(), (std::int64_t) p->channels[0].size() }); };
    const auto peakDb = [&] (const std::shared_ptr<sv::render::SourcePcm>& p, int semitones, double gain)
    {
        auto r = recipeOf (p);
        r.pitch.transposeSemitones = semitones;
        r.level.gainDb = gain;
        const auto a = sv::render::renderAudio (*p, r);
        REQUIRE_OK (a);
        double most = 0;
        for (const auto& c : a->channels) for (double v : c) most = std::max (most, std::abs (v));
        return 20 * std::log10 (most);
    };
    // 1: two bars are 170.00 BPM; Hits finds every kick and snare, and the late ghost notes where they are
    const auto swing = open ('1');
    sv::editor::EditSession session (recipeOf (swing), swing);
    V v (session, "Break");
    REQUIRE (v.setBars (2));
    CHECK (v.tempoText() == "170.00");
    REQUIRE (v.choose (C::hits));
    const auto starts = v.starts();
    std::printf ("  hits found: %zu:", starts.size());
    for (auto s : starts) std::printf (" %lld", (long long) s);
    std::printf ("\n");
    for (std::int64_t hit : { 0, 7782, 15565, 27939, 35721, 38912, 46694, 59068, 62259, 70041, 77824, 90198, 97980, 101171, 108953 })
        CHECK (std::any_of (starts.begin(), starts.end(), [hit] (auto s) { return std::abs (s - hit) <= 441; }));
    CHECK (starts.size() <= 21);
    CHECK (v.whyNoBreakOut().empty());
    // 2: both channels the same
    const auto mono = open ('2');
    CHECK (mono->channels[0] == mono->channels[1]);
    // 3 and 4: asked about, and not
    CHECK (std::abs (peakDb (open ('3'), 0, 0) - 9) < 0.001);
    const auto four = open ('4');
    CHECK (std::abs (peakDb (four, 0, 0) + 4) < 0.001);
    CHECK (std::abs (peakDb (four, 0, 12) - 8) < 0.001);
    for (int key = -12; key <= 12; ++key) { const double p = peakDb (four, key, 12); INFO (key << " semitones: " << p); CHECK (p > sv::editor::askOverDb + 0.5); }
    // 5: one key is not over full scale, by itself, on any key
    const auto tone = open ('5');
    for (int key = -12; key <= 12; ++key) { const double p = peakDb (tone, key, 0) + 40 * std::log10 (100 / 127.0); INFO (key << " semitones: " << p); CHECK (p < -3); }
}
