#include "EditorFixesSelfTest.h"
#include "AppModel.h"
#include "EditorHost.h"
#include "sv/core/Util.h"
#include "sv/dsp/ZeroCrossing.h"
#include "sv/db/Database.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>

namespace sv::gui {

namespace fs = std::filesystem;
using W = editor::gui::EditorWindowA;

struct EditorFixesSelfTest::Impl final : private juce::Timer
{
    Impl (const juce::StringArray& args, std::function<void (int)> finish) : done (std::move (finish))
    {
        auto value = [&] (const char* name) { const int i = args.indexOf (name); return i >= 0 && i + 1 < args.size() ? args[i + 1].toStdString() : std::string(); };
        out = utf8ToPath (value (args.contains ("--editor-fixes-selftest") ? "--editor-fixes-selftest" : "--editor-selftest"));
        fs::create_directories (out);
        AppModel::Options o;
        o.database = value ("--db");
        o.peaks = value ("--peaks");
        o.audio = false;
        o.simulatedAudio = true;
        o.watchFolders = false;
        o.autoUpdate = false;
        model = std::make_unique<AppModel> (o);
        const std::string name = args.contains ("--select") ? value ("--select") : std::string ("Amen_Break");
        if (! model->selectBySubstring (name) || ! model->selectedId()) { check (false, "a sample matching " + name); end(); return; }
        stereoId = *model->selectedId();
        monoId = model->database().scalarInt ("SELECT COALESCE(min(id), 0) FROM sample_files WHERE channels = 1");
        remember (stereoId);
        if (monoId != 0) remember (monoId);
        std::printf ("editor fixes self-test (D-57): sample %lld, a mono sample %lld\n", (long long) stereoId, (long long) monoId);
        plan();
        startTimer (20);
    }
    ~Impl() override { stopTimer(); host.reset(); second.reset(); model.reset(); }

    // ---- the harness: each step returns true when it has finished, false to be called again (10 s at most)
    struct Step { std::string name; std::function<bool()> run; };
    void step (std::string name, std::function<bool()> f) { steps.push_back ({ std::move (name), std::move (f) }); }
    void now (std::function<void()> f) { step ("", [f = std::move (f)] { f(); return true; }); }
    /** Waits until `ready`, then goes on; a FAIL naming what was awaited after 10 s. */
    void until (std::string what, std::function<bool()> ready) { step (std::move (what), std::move (ready)); }
    void check (bool ok, const std::string& what)
    {
        std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
        std::fflush (stdout);
        if (! ok) ++failures;
    }
    void timerCallback() override
    {
        if (steps.empty()) { end(); return; }
        if (steps.front().run()) { steps.pop_front(); ticks = 0; return; }
        if (++ticks < 500) return;
        check (false, "waited 10 s for: " + steps.front().name);
        steps.pop_front();
        ticks = 0;
    }
    void end()
    {
        stopTimer();
        for (const auto& [file, bytes] : sources)
        {
            juce::MemoryBlock after;
            check (file.loadFileAsData (after) && after == bytes, "the source file is unchanged, byte for byte: " + file.getFileName().toStdString());
        }
        std::printf ("editor fixes: %d check(s) failed\n", failures);
        juce::MessageManager::callAsync ([d = done, rc = failures == 0 ? 0 : 1] { d (rc); });
    }
    void remember (std::int64_t id)
    {
        juce::File f (juce::String::fromUTF8 (pathToUtf8 (model->absolutePath (id)).c_str()));
        juce::MemoryBlock b;
        f.loadFileAsData (b);
        sources.emplace_back (f, b);
    }
    void open (std::int64_t id, std::unique_ptr<EditorHost>& into)
    {
        into.reset();
        EditorHost::openAsync (*model, id, [this, &into] (std::unique_ptr<EditorHost> h, std::string error)
        {
            if (! h) check (false, "the editor opens: " + error);
            into = std::move (h);
        });
    }
    W& win() { return host->editorWindow(); }
    static juce::MouseEvent mouse (juce::Component& c, juce::Point<float> p, juce::Point<float> down, bool dragged, juce::ModifierKeys mods = juce::ModifierKeys::leftButtonModifier, int clicks = 1)
    {
        return { juce::Desktop::getInstance().getMainMouseSource(), p, mods, 0.f, 0.f, 0.f, 0.f, 0.f, &c, &c, juce::Time::getCurrentTime(), down, juce::Time::getCurrentTime(), clicks, dragged };
    }
    static void click (juce::Component& c, juce::Point<float> p) { const auto e = mouse (c, p, p, false); c.mouseDown (e); c.mouseUp (e); }
    void clickPlay() { click (win().transportView(), { 23.f, 21.f }); }
    void clickStop() { click (win().transportView(), { 75.f, 21.f }); }
    void clickRepeat() { click (win().transportView(), { 127.f, 21.f }); }
    /** What the buttons show is what the engine does. */
    bool shown (bool playing, bool repeat)
    {
        const auto& t = win().transportView();
        return t.isPlaying() == playing && t.isLooping() == repeat && host->transportPlaying() == playing && model->looping() == repeat;
    }

    void plan()
    {
        transport();
        honest();
        live();
        slicing();
        markers();
        now ([this] { host.reset(); second.reset(); });
    }

    // ---- SV-BETA-019 and 021 ---------------------------------------------------------------------------------
    void transport()
    {
        now ([this] { model->setLoop (false); open (stereoId, host); });
        until ("the editor to open", [this] { return host != nullptr; });
        now ([this]
        {
            check (shown (false, false), "019/021: on opening, Play and Repeat are off, and nothing plays");
            win().onEvent ({ "region", 0, juce::jmin<std::int64_t> (win().content().pcm->frames(), win().content().pcm->sampleRate / 5) });   // 0.2 s: it ends soon
            win().onEvent ({ "region-done" });
            clickPlay();
        });
        until ("the first click on Play to be heard", [this] { return host->transportPlaying() && win().transportView().isPlaying(); });
        now ([this] { check (shown (true, false), "019: the first click on Play plays, and only then is Play lit"); });
        until ("the 0.2 s sample to end by itself", [this] { return ! host->transportPlaying() && ! win().transportView().isPlaying(); });
        now ([this]
        {
            check (shown (false, false), "019: when the sample ends by itself, Play goes off");
            clickRepeat();
            check (shown (false, true), "021: one click on Repeat turns the engine's repeat on");
            clickPlay();
        });
        until ("playback with Repeat on", [this] { return host->transportPlaying() && win().transportView().isPlaying(); });
        now ([this] { startedAt = juce::Time::getMillisecondCounter(); });
        until ("one second of repeating", [this] { return juce::Time::getMillisecondCounter() - startedAt > 1000; });
        now ([this]
        {
            check (shown (true, true), "021: with Repeat on, a 0.2 s sample still plays a second later, without turning Repeat off and on");
            clickStop();
        });
        until ("Stop", [this] { return ! host->transportPlaying() && ! win().transportView().isPlaying(); });
        now ([this] { check (shown (false, true), "019: Stop turns Play off and leaves Repeat on"); open (stereoId, host); });
        until ("the editor to open again", [this] { return host != nullptr; });
        now ([this]
        {
            check (shown (false, true), "021: reopened, Repeat shows the setting that is in force (on), and Play is off");
            win().onEvent ({ "region", 0, win().content().pcm->sampleRate / 5 });
            win().onEvent ({ "region-done" });
            clickPlay();
        });
        until ("the first click after reopening to be heard", [this] { return host->transportPlaying(); });
        now ([this] { startedAt = juce::Time::getMillisecondCounter(); });
        until ("one second of repeating", [this] { return juce::Time::getMillisecondCounter() - startedAt > 1000; });
        now ([this]
        {
            check (shown (true, true), "021: after reopening, the first Play repeats at once");
            open (monoId != 0 ? monoId : stereoId, second);   // another sample while this one plays
        });
        until ("the second editor to open", [this] { return second != nullptr; });
        now ([this]
        {
            check (! second->editorWindow().transportView().isPlaying() && second->editorWindow().transportView().isLooping() && win().transportView().isPlaying(),
                   "019: another sample's editor shows Play off while the first one plays");
            click (second->editorWindow().transportView(), { 23.f, 21.f });
        });
        until ("the second editor to take the engine", [this] { return second->transportPlaying(); });
        until ("the first editor's Play to go off", [this] { return ! win().transportView().isPlaying(); });
        now ([this]
        {
            check (! host->transportPlaying() && second->editorWindow().transportView().isPlaying(), "019: when another editor takes the sound, only that one's Play is lit");
            model->setLoop (false);   // the main window's Repeat button
        });
        until ("both editors to show the main window's Repeat", [this] { return ! win().transportView().isLooping() && ! second->editorWindow().transportView().isLooping(); });
        now ([this]
        {
            check (true, "021: Repeat changed in the main window shows in the open editors");
            click (second->editorWindow().transportView(), { 75.f, 21.f });
            second.reset();
        });
    }

    // ---- D-58 item 1 and SV-BETA-002 --------------------------------------------------------------------------
    void event (std::string n, std::int64_t a = 0, std::int64_t b = 0, std::string text = {}) { win().onEvent ({ std::move (n), a, b, std::move (text) }); }
    void drag (juce::Component& c, juce::Point<float> a, juce::Point<float> b)
    {
        c.mouseDown (mouse (c, a, a, false));
        c.mouseDrag (mouse (c, { (a.x + b.x) / 2, a.y }, a, true));
        c.mouseDrag (mouse (c, b, a, true));
        c.mouseUp (mouse (c, b, a, true));
    }
    void snapshot (const char* name)
    {
        const auto img = win().createComponentSnapshot (win().getLocalBounds(), true, 1.0f);
        juce::File file (juce::String::fromUTF8 (pathToUtf8 (fs::absolute (out / name)).c_str()));
        file.deleteFile();
        juce::FileOutputStream f (file);
        if (f.openedOk()) juce::PNGImageFormat().writeImageToStream (img, f);
    }
    void honest()
    {
        if (monoId == 0) { now ([this] { check (false, "the library has a mono sample for the refused-stage checks"); }); return; }
        now ([this] { model->setLoop (true); open (monoId, host); });
        until ("the mono sample's editor", [this] { return host != nullptr; });
        now ([this]
        {
            check (win().standingNotice().empty() && win().content().audition == 0, "honest: with nothing refused there is no notice, and A (Processed) is selected");
            event ("effect-add", 0, 0, "Stereo width");
            const auto& n = win().standingNotice();
            check (n.find ("stereo width") != std::string::npos && n.find ("ORIGINAL") != std::string::npos, "honest: stereo width on a mono sample is named as refused, and the window says the original is heard: " + n);
            check (win().segmented ("A \xc2\xb7 Processed")->getSelected() == 1 && ! win().segmented ("A \xc2\xb7 Processed")->isAvailable (0), "honest: B (Original) is what is selected; A cannot be");
            check (! win().button ("Export")->isAvailable(), "honest: Export is refused, not made without the stage");
            snapshot ("fix-refused-stage.png");
            clickPlay();
        });
        until ("the original to play", [this] { return host->transportPlaying(); });
        now ([this]
        {
            check (host->transportPlaysOriginal() && win().content().audition == 1, "honest: what plays is the original, under B's name");
            clickStop();
            win().playNote (60, 100);
        });
        until ("a key to sound", [this] { return host->soundingNote() == 60; });
        now ([this]
        {
            check (win().content().audition == 1 && ! win().standingNotice().empty(), "honest: the keys play the original under the same notice");
            win().releaseNote (60);
            event ("undo");
            check (win().standingNotice().empty() && win().content().audition == 0 && win().segmented ("A \xc2\xb7 Processed")->getSelected() == 0,
                   "honest: with the stage undone the notice goes, and A is selected again");
            event ("gain", 0, 0, "-6");
            clickPlay();
        });
        until ("the edit to play", [this] { return host->transportPlaying(); });
        now ([this]
        {
            check (! host->transportPlaysOriginal(), "honest: A plays the edit");
            event ("effect-add", 0, 0, "Stereo width");   // refused while the edit plays
        });
        until ("the edit to stop", [this] { return ! host->transportPlaying(); });
        now ([this] { check (! win().standingNotice().empty(), "honest: an edit that becomes unplayable while it plays stops, and is named; it does not turn into the original"); });
    }

    void live()
    {
        now ([this] { model->setLoop (true); open (stereoId, host); });
        until ("the stereo sample's editor", [this] { return host != nullptr; });
        now ([this]
        {
            event ("effect-add", 0, 0, "Stereo width");
            check (win().standingNotice().empty() && ! win().content().effects.empty() && win().content().effects.back().detail.find ("no change") != std::string::npos,
                   "002: stereo width is added at 100 %, and says that it changes nothing yet");
            clickPlay();
        });
        until ("the edit to play", [this] { return host->transportPlaying(); });
        now ([this] { check (! host->transportPlaysOriginal(), "002: A plays the edit"); win().segmented ("A \xc2\xb7 Processed")->setSelected (1, true); });
        until ("B to be heard without pressing Play again", [this] { return host->transportPlaying() && host->transportPlaysOriginal(); });
        now ([this] { check (true, "002: choosing B while playing is heard at once"); win().segmented ("A \xc2\xb7 Processed")->setSelected (0, true); });
        until ("A to be heard again", [this] { return host->transportPlaying() && ! host->transportPlaysOriginal(); });
        now ([this]
        {
            rendersBefore = host->auditionRenders();
            event ("width", 0, (std::int64_t) win().content().effects.size() - 1, "0");
        });
        until ("the new width to be heard without pressing Play again", [this] { return host->auditionRenders() > rendersBefore; });
        now ([this] { check (host->transportPlaying() && ! host->transportPlaysOriginal(), "002: a width set while playing is rendered and heard in place"); clickStop(); });
    }

    // ---- SV-BETA-006 ----------------------------------------------------------------------------------------------
    void slicing()
    {
        now ([this] { model->setLoop (false); open (stereoId, host); });
        until ("the editor for slicing", [this] { return host != nullptr; });
        now ([this]
        {
            auto& method = *win().segmented ("Transients");
            const auto& c = win().content();
            check (c.slices.size() == 1, "006: a newly opened sample has one slice, the whole region");
            method.setSelected (2, true);
            check (c.slices.size() == 16 && win().equalSliceCount() == 16, "006: Equal chosen first, with nothing sliced before, makes 16 slices");
            const auto len = c.regionEnd - c.regionStart;
            bool all = true;
            const int presets[] = { 4, 8, 16, 32, 64 };
            for (int i = 0; i < 5; ++i)
            {
                win().equalPresets().setSelected (i, true);
                bool equal = (int) c.slices.size() == presets[i];
                for (std::size_t k = 0; equal && k < c.slices.size(); ++k) equal = c.slices[k] == c.regionStart + (std::int64_t) std::llround ((double) len * (double) k / presets[i]);
                all = all && equal;
            }
            check (all, "006: the presets 4, 8, 16, 32 and 64 each make that many slices of equal length");
            snapshot ("fix-equal-64.png");
            win().typeEqualCount ("12");
            check (c.slices.size() == 12, "006: a custom count of 12 makes 12");
            win().typeEqualCount ("0");
            check (c.slices.size() == 12 && ! win().refusalShown().empty(), "006: a count that is not one is refused, and says so");
            event ("undo");
            check (win().content().slices.size() == 64, "006: each count is one undo step");
            method.setSelected (0, true);
            const auto at50 = win().content().slices.size();
            std::vector<std::size_t> counts;
            const auto at = [&] (double v) { find<editor::gui::SliderBar> (win())->setValue (v, true); return win().content().slices.size(); };
            for (double v : { 0.05, 0.3, 0.6, 0.95 }) counts.push_back (at (v));
            std::string t;
            for (auto n : counts) t += std::to_string (n) + " ";
            check (std::is_sorted (counts.begin(), counts.end()) && counts.back() > counts.front() && at50 >= 1, "006: more sensitivity never gives fewer slices; at 5, 30, 60 and 95: " + t);
            method.setSelected (2, true);
            check (win().content().slices.size() == 64, "006: back to Equal, its own count (64) is used, not the number of transients");
        });
    }
    template <class T> static T* find (juce::Component& root)
    {
        for (auto* c : root.getChildren()) { if (auto* t = dynamic_cast<T*> (c)) return t; if (auto* t = find<T> (*c)) return t; }
        return nullptr;
    }

    // ---- SV-BETA-003, 020 and 004 -------------------------------------------------------------------------------
    void markers()
    {
        now ([this] { open (stereoId, host); });
        until ("the editor for the markers", [this] { return host != nullptr; });
        now ([this]
        {
            using H = editor::gui::WaveformView::Handle;
            auto& w = win().waveform();
            const auto& c = win().content();
            const auto frames = c.pcm->frames();
            const H start { H::Kind::start, -1 }, end { H::Kind::end, -1 };
            auto inside = [&] (H h) { const auto r = w.handleBounds (h); return ! r.isEmpty() && w.getLocalBounds().toFloat().contains (r); };
            win().button ("Fit")->onClick();
            check (w.viewStart() == 0 && w.viewEnd() == (double) frames && inside (start) && inside (end) && c.regionStart == 0 && c.regionEnd == frames,
                   "020: Fit shows the whole sample with both tabs inside the view, and the region is unchanged");
            snapshot ("fix-fit.png");
            win().toggle ("Snap to zero crossings")->setOn (false, true);
            const auto grab = w.handleBounds (end).getTopLeft() + juce::Point<float> (3, 3);   // a corner of the tab, not its line
            const double perPx = (double) frames / w.getWidth();
            const auto depth = c.history.size();
            drag (w, grab, grab.translated (-100, 0));
            check (std::abs ((double) (frames - c.regionEnd) - 100 * perPx) <= perPx && c.history.size() == depth + 1, "003: the End tab dragged 100 px by its corner moves End by 100 px, as one undo step");
            const auto g2 = w.handleBounds (end).getCentre();
            drag (w, g2, g2.translated (400, 0));
            check (c.regionEnd == frames, "003: End goes back to the very last frame");
            win().toggle ("Snap to zero crossings")->setOn (true, true);
            const auto g3 = w.handleBounds (start).getCentre();
            drag (w, g3, g3.translated (150, 0));
            std::vector<const float*> ptr;
            for (const auto& ch : c.pcm->channels) ptr.push_back (ch.data());
            check (c.regionStart > 0 && dsp::isZeroCrossing ({ ptr.data(), (int) ptr.size(), frames }, c.regionStart, dsp::Slope::any), "003: with Snap on, Start lands on a zero crossing");
            win().toggle ("Snap to zero crossings")->setOn (false, true);
            // at one frame per pixel, sample by sample
            const auto s0 = c.regionStart;
            w.setView ((double) s0 - 200, (double) s0 - 200 + w.getWidth());
            const auto g4 = w.handleBounds (start).getCentre();
            drag (w, g4, g4.translated (7, 0));
            check (c.regionStart == s0 + 7, "003: zoomed in to one frame a pixel, 7 px is 7 frames");
            bool always = true;
            for (double span : { 32.0, 500.0, 20000.0, (double) frames })
                for (double from : { 0.0, frames * 0.3, frames - span })
                {
                    w.setView (juce::jmax (0.0, from), juce::jmax (0.0, from) + span);
                    always = always && inside (start) && inside (end) && w.handleAt (w.handleBounds (start).getCentre()) == start && w.handleAt (w.handleBounds (end).getCentre()) == end;
                }
            check (always, "020: at every zoom and place tried, both tabs are in view and can be taken hold of");
            win().button ("Fit")->onClick();
            w.mouseMove (mouse (w, w.handleBounds (end).getCentre(), {}, false));
            check (w.getMouseCursor() == juce::MouseCursor (juce::MouseCursor::LeftRightResizeCursor), "003: over a tab the pointer is the resize cursor");
            // slices by hand
            const float y = 30;
            auto twice = [&] (float x) { const auto e = mouse (w, { x, y }, { x, y }, false, juce::ModifierKeys::leftButtonModifier, 2); w.mouseDown (e); w.mouseDoubleClick (e); w.mouseUp (e); };
            const float W4 = w.getWidth() / 4.f;
            twice (2 * W4);
            twice (3 * W4);
            check (c.slices.size() == 3 && c.selectedSlice == 2 && std::abs ((double) c.slices[2] - 3 * W4 * perPx) <= perPx, "004: two double-clicks add two markers where they were made; the new one is selected");
            const auto was = c.slices;
            const auto d1 = c.history.size();
            const auto tab = w.handleBounds ({ H::Kind::slice, 1 }).getCentre();
            drag (w, tab, tab.translated (60, 0));
            check (c.slices.size() == 3 && std::abs ((double) (c.slices[1] - was[1]) - 60 * perPx) <= perPx && c.slices[2] == was[2] && c.selectedSlice == 1 && c.history.size() == d1 + 1,
                   "004: a marker dragged by its number moves alone, keeps its number, is selected, in one undo step");
            const float lineX = w.xAtFrame ((double) c.slices[2]);
            drag (w, { lineX, 60.f }, { lineX - 2000, 60.f });
            check (c.slices.size() == 3 && c.slices[2] == c.slices[1] + 1, "004: dragged by its line, it stops at its neighbour");
            event ("undo"); event ("undo");
            check (win().content().slices == was, "004: Undo puts both back");
            event ("redo");
            check (win().content().slices[1] != was[1], "004: Redo moves it again");
            win().removeSliceMarker (1);
            check (win().content().slices.size() == 2 && win().content().slices[1] == was[2], "004: Remove (the right-click menu's action) removes that marker");
            event ("undo");
            check (win().content().slices.size() == 3, "004: and Undo brings it back");
            snapshot ("fix-slices.png");
        });
    }

    int rendersBefore = 0;
    std::function<void (int)> done;
    fs::path out;
    std::unique_ptr<AppModel> model;
    std::unique_ptr<EditorHost> host, second;
    std::int64_t stereoId = 0, monoId = 0;
    std::vector<std::pair<juce::File, juce::MemoryBlock>> sources;
    std::deque<Step> steps;
    int ticks = 0, failures = 0;
    juce::uint32 startedAt = 0;
};

EditorFixesSelfTest::EditorFixesSelfTest (const juce::StringArray& args, std::function<void (int)> finish) : impl (std::make_unique<Impl> (args, std::move (finish))) {}
EditorFixesSelfTest::~EditorFixesSelfTest() = default;

} // namespace sv::gui
