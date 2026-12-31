#include "EditorFixesSelfTest.h"
#include "AppModel.h"
#include "EditorHost.h"
#include "Organisation.h"
#include "SelfTestWindow.h"
#include "sv/audio_io/PcmReader.h"
#include "sv/core/Util.h"
#include "sv/dsp/ZeroCrossing.h"
#include "sv/editor/RecipeStore.h"
#include "sv/db/Database.h"
#include "sv/library/Edits.h"
#include "sv/library/Library.h"
#include "sv/virtual/Slices.h"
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
        out = fs::absolute (utf8ToPath (value (args.contains ("--editor-fixes-selftest") ? "--editor-fixes-selftest" : "--editor-selftest")));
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
    int notRun = 0;                                             // what this display cannot show, said and counted
    selftest::HeldWindows system;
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
        std::printf ("editor fixes: %d check(s) failed%s\n", failures, notRun > 0 ? ("; " + std::to_string (notRun) + " not run on this display").c_str() : "");
        juce::MessageManager::callAsync ([d = done, rc = failures == 0 ? 0 : 1] { d (rc); });
    }
    void remember (std::int64_t id)
    {
        juce::File f (juce::String::fromUTF8 (pathToUtf8 (model->absolutePath (id)).c_str()));
        juce::MemoryBlock b;
        f.loadFileAsData (b);
        sources.emplace_back (f, b);
    }
    void open (std::int64_t id, std::unique_ptr<EditorHost>& into, std::optional<std::int64_t> edited = std::nullopt)
    {
        into.reset();
        EditorHost::openAsync (*model, id, [this, &into] (std::unique_ptr<EditorHost> h, std::string error)
        {
            if (! h) check (false, "the editor opens: " + error);
            into = std::move (h);
        }, edited);
    }
    /** The edited version of an original saved last: what opening the original gave until SV-ENG-007 was switched on (D-61). Now that is a new
        edit, so a check about a saved one opens it by its own id, as its row does. */
    std::optional<std::int64_t> lastSaved (std::int64_t original)
    {
        const auto id = number ("SELECT COALESCE((SELECT id FROM virtual_samples WHERE trashed_at IS NULL AND source_sample_id = " + std::to_string (original) + " ORDER BY updated_at DESC, id DESC LIMIT 1), 0)");
        return id != 0 ? std::optional<std::int64_t> (id) : std::nullopt;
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
        wideSample();
        live();
        slicing();
        markers();
        pitchBox();
        stretching();
        saving();
        stored();
        larger();
        closedTwice();
        withoutControls();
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
            clickPlay();   // the whole sample, several seconds
        });
        until ("the first click on Play to be heard", [this] { return host->transportPlaying() && win().transportView().isPlaying(); });
        now ([this]
        {
            check (shown (true, false), "019: the first click on Play plays, and only then is Play lit");
            clickStop();
            check (shown (false, false), "019: Stop puts Play off at once, so that a Play right after it plays");
            win().onEvent ({ "region", 0, juce::jmin<std::int64_t> (win().content().pcm->frames(), win().content().pcm->sampleRate / 5) });   // 0.2 s: it ends soon
            win().onEvent ({ "region-done" });
            rendersBefore = host->auditionRenders();
            clickPlay();
        });
        // a slow build can start and end 0.2 s of sound between two steps, so its start is counted, not looked for
        until ("the 0.2 s sample to play and to end by itself", [this] { return host->auditionRenders() > rendersBefore && host->clipFinished() && ! win().transportView().isPlaying(); });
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
        now ([this] { clickPlay(); });      // D-62: opening the second ended every sound; the first is played again, so that the second can take the engine from it
        until ("the first editor to play again", [this] { return host->transportPlaying() && win().transportView().isPlaying(); });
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
    void snapshot (const char* name) { snapshotOf (win(), name); }
    void snapshotOf (juce::Component& c, const char* name)
    {
        const auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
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
            const std::string n = win().standingNotice();
            check (n.find ("stereo width") != std::string::npos && n.find ("ORIGINAL") != std::string::npos, "honest: stereo width on a mono sample is named as refused, and the window says the original is heard: " + n);
            check (win().segmented ("A \xc2\xb7 Processed")->getSelected() == 1 && ! win().segmented ("A \xc2\xb7 Processed")->isAvailable (0), "honest: B (Original) is what is selected; A cannot be");
            check (! win().button ("Export")->isAvailable(), "honest: Export is refused, not made without the stage");
            snapshot ("fix-refused-stage.png");
            // D-59: saving it keeps the work, and must not look as if all were well: the same notice stands after Save and Save As
            event ("save");
            check (! host->unsaved() && win().standingNotice() == n && win().content().audition == 1, "refused: after Save the notice still names the stage, and B (Original) is what is heard");
            snapshot ("refused-stage-after-save.png");
            const auto saveAsProblem = host->saveAsNow ("With a stage that is refused", false);
            check (! saveAsProblem && win().standingNotice().find ("stereo width") != std::string::npos && ! win().button ("Export")->isAvailable(),
                   "refused: after Save As too; Export stays refused");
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

    /** 48 kick-like hits, 176 ms apart, at 0, -6, -12, -18, -24 and -30 dB in turn, with a click, over noise at -74 dBFS: a signal on which
        the detector's own range of sensitivity finds more hits at the top than at the bottom. */
    static std::vector<double> gradedHits (int rate)
    {
        const int hits = 48, step = (int) (0.1764 * rate);
        std::vector<double> x ((std::size_t) (hits * step + rate / 2));
        std::uint32_t z = 12345;
        const auto noise = [&z] { z = z * 1664525u + 1013904223u; return (double) z / 2147483648.0 - 1.0; };
        for (auto& v : x) v = 0.0002 * noise();
        for (int h = 0; h < hits; ++h)
        {
            const double a = 0.5 * std::pow (10.0, -6.0 * ((h * 5 + h / 6) % 6) / 20.0);
            double phase = 0;
            for (int i = 0; i < step * 5 / 2 && rate / 20 + h * step + i < (int) x.size(); ++i)
            {
                const double t = (double) i / rate;
                phase += 2 * 3.141592653589793 * (45.0 + 80.0 * std::exp (-t / 0.03)) / rate;
                x[(std::size_t) (rate / 20 + h * step + i)] += a * (std::sin (phase) * std::exp (-t / 0.12) + 0.25 * noise() * std::exp (-t / 0.002)) * std::min (1.0, (i + 1) / (0.0008 * rate));
            }
        }
        return x;
    }
    static void writeWav (const juce::File& file, int rate, int channels, const std::vector<std::int16_t>& s)
    {
        juce::FileOutputStream f (file);
        const int bytes = (int) s.size() * 2;
        f.write ("RIFF", 4); f.writeInt (36 + bytes); f.write ("WAVEfmt ", 8); f.writeInt (16); f.writeShort (1); f.writeShort ((short) channels);
        f.writeInt (rate); f.writeInt (rate * 2 * channels); f.writeShort ((short) (2 * channels)); f.writeShort (16); f.write ("data", 4); f.writeInt (bytes);
        for (auto v : s) f.writeShort (v);
    }
    /** A stereo sample of the test's own (the showcase library is mono): 16 hits from 0 to -45 dB, 125 ms apart, a tone in the
        middle and another in the side. Its library is a folder of the test's output. */
    void wideSample()
    {
        now ([this]
        {
            const int rate = 44100, n = 2 * rate;
            std::vector<std::int16_t> s ((std::size_t) n * 2);
            for (int i = 0; i < n; ++i)
            {
                const int hit = i / (rate / 8);
                const double t = (i % (rate / 8)) / (double) rate, a = 0.45 * std::pow (10.0, -3.0 * hit / 20.0) * std::exp (-t / 0.03) * std::min (1.0, t * 2000);
                const double mid = a * std::sin (2 * 3.141592653589793 * 220 * t), side = 0.6 * a * std::sin (2 * 3.141592653589793 * 1500 * t);
                s[(std::size_t) i * 2] = (std::int16_t) std::lround (32767 * (mid + side));
                s[(std::size_t) i * 2 + 1] = (std::int16_t) std::lround (32767 * (mid - side));
            }
            const auto lib = fs::absolute (out / "wide-library");
            fs::remove_all (lib);
            fs::create_directories (lib);
            const auto file = [&] (const char* name) { return juce::File (juce::String::fromUTF8 (pathToUtf8 (lib / name).c_str())); };
            writeWav (file ("Wide Hits.wav"), rate, 2, s);
            std::vector<std::int16_t> graded;
            for (auto v : gradedHits (rate)) graded.push_back ((std::int16_t) std::lround (32767 * v));
            writeWav (file ("Graded Hits.wav"), rate, 1, graded);
            (void) model->addLibrary (lib);
        });
        until ("the stereo sample to be scanned", [this]
        {
            wideId = model->database().scalarInt ("SELECT COALESCE(min(id), 0) FROM sample_files WHERE filename = 'Wide Hits.wav' AND channels = 2 AND frames > 0");
            gradedId = model->database().scalarInt ("SELECT COALESCE(min(id), 0) FROM sample_files WHERE filename = 'Graded Hits.wav' AND frames > 0");
            return wideId != 0 && gradedId != 0 && ! model->scanRunning();
        });
        now ([this] { check (wideId != 0, "the test's stereo sample is in the library"); if (wideId != 0) remember (wideId); });
    }

    void live()
    {
        now ([this] { model->setLoop (true); open (wideId, host); });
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
        now ([this] { model->setLoop (false); open (wideId, host); });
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
            check (win().content().slices.size() < 2 || win().content().slices[1] - win().content().slices[0] >= 1323, "006: a hit on the region start gives no first slice of a frame or two (30 ms at least)");
            snapshot ("fix-transients.png");
            method.setSelected (2, true);
            check (win().equalSliceCount() == 12 && win().content().slices.size() == 12, "006: back to Equal, the count last chosen (12) is used, not the number of transients");
        });
        now ([this] { open (gradedId, host); });
        until ("the editor for the graded hits", [this] { return host != nullptr; });
        now ([this]
        {
            win().segmented ("Transients")->setSelected (0, true);
            const auto at50 = win().content().slices.size();
            std::vector<std::size_t> counts;
            const auto at = [&] (double v) { find<editor::gui::SliderBar> (win())->setValue (v, true); return win().content().slices.size(); };
            for (double v : { 0.05, 0.3, 0.6, 0.95 }) counts.push_back (at (v));
            std::string t;
            for (auto n : counts) t += std::to_string (n) + " ";
            check (std::is_sorted (counts.begin(), counts.end()) && counts.back() > counts.front() && at50 >= counts.front(), "006: on hits from 0 to -30 dB, more sensitivity finds more; slices at 5, 30, 60 and 95: " + t);
        });
        // the range is measured on a worker: by the time of this check it has answered, or the wait below fails
        until ("the graded hits' range to be measured", [this] { return win().sensitivityRangeMeasured(); });
        now ([this] { check (! win().sensitivityChangesNothing(), "006: and there the slicer does not say that every setting is the same"); });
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

    /** D-59, asked by the lead for D-61: the Semitones box dragged on the real window, now that each value of a drag is an edit of its own
        while it lasts: still one undo step; a drag back to where it began changes neither Undo nor Redo; Save's mark as before. */
    void pitchBox()
    {
        now ([this] { open (wideId, host); });
        until ("the editor for the Semitones box", [this] { return host != nullptr; });
        now ([this]
        {
            auto& s = host->document().controller().session();
            auto drag = [this] (std::initializer_list<float> dys)
            {
                const auto p = win().pitchBoxBounds (0).getCentre();
                win().mouseDown (mouse (win(), p, p, false));
                float last = 0;
                for (const float dy : dys) win().mouseDrag (mouse (win(), p.translated (0, last = dy), p, true));
                win().mouseUp (mouse (win(), p.translated (0, last), p, true));
            };
            const auto state = [&] { return std::to_string (win().content().semitones) + " st, undo " + std::to_string (s.undoDepth()) + ", redo " + (s.canRedo() ? "\"" + s.redoLabel() + "\"" : std::string ("none")) + (host->unsaved() ? ", changed" : ", not changed"); };
            const int start = win().content().semitones;
            const auto depth = s.undoDepth();
            check (! host->unsaved(), "pitch: before the drag nothing is changed: " + state());
            drag ({ -8, -16, 0 });
            check (win().content().semitones == start && s.undoDepth() == depth && ! s.canRedo() && ! host->unsaved(), "pitch: a drag that ends where it began is no step, and Save's mark says nothing changed: " + state());
            drag ({ -8, -16, -24 });
            check (win().content().semitones == start + 3 && s.undoDepth() == depth + 1 && host->unsaved(), "pitch: a drag over three values is one undo step, and changed: " + state());
            event ("undo");
            check (win().content().semitones == start && s.undoDepth() == depth && s.canRedo() && ! host->unsaved(), "pitch: one Undo takes the whole drag back, and nothing is changed any more: " + state());
            drag ({ -8, -16, 0 });
            check (win().content().semitones == start && s.undoDepth() == depth && s.canRedo(), "pitch: a drag that ends where it began leaves Redo as it was: " + state());
        });
    }

    /** D-67, package A: the Classic Akai style in the Time stretch module, set as a person sets it; heard, bypassed, compared, undone, exported,
        saved and opened again. */
    void stretching()
    {
        const auto typed = [this] (const char* box, const char* text) { return win().timeBody().typeInto (box, text); };
        const auto shownIn = [this] (const char* box) { const auto* c = win().timeBody().cell (box); return c == nullptr ? std::string() : c->format ? c->format (c->value) : c->text; };
        const auto time = [this] { return host->document().controller().recipe().time; };
        const auto length = [this] { return render::outputFrames (host->document().controller().recipe()); };
        now ([this] { model->setLoop (true); open (wideId, host); });
        until ("the editor for the time stretch", [this] { return host != nullptr; });
        now ([=, this]
        {
            const auto depth = host->document().controller().session().undoDepth();
            check (! win().timeBody().isVisible() && win().timeHeader().unavailableReason().empty() && win().content().timeMode == 5, "akai: the module is off, and can be switched on");
            for (int i : { 0, 1, 2, 4 }) click (win(), win().modeBounds (i).getCentre());
            check (win().content().timeMode == 5 && host->document().controller().session().undoDepth() == depth, "akai: the stretches that are not built do nothing");
            click (win(), win().modeBounds (3).getCentre());
            check (win().timeBody().isVisible() && time().algorithm == recipe::TimeAlgorithm::akaiClassic && length() == 88200 && win().standingNotice().empty(), "akai: Classic Akai is switched on by a click, and changes no length by itself");
            check (typed ("time-from", "120 BPM") && typed ("time-to", "150") && time().mode == recipe::TimeMode::bpmSync && length() == 70560,
                   "akai: 120 to 150 BPM typed into its boxes: 88,200 frames become 70,560");
            check (shownIn ("time-ratio") == "\xc3\x97" "0.800" && shownIn ("time-seconds") == "2.000 s \xe2\x86\x92 1.600 s", "akai: the length and the seconds follow: " + shownIn ("time-ratio") + ", " + shownIn ("time-seconds"));
            check (win().timeBody().press ("time-mode-1") && time().algorithm == recipe::TimeAlgorithm::akaiRevised && win().timeBody().press ("time-mode-2")
                       && time().algorithm == recipe::TimeAlgorithm::akaiHard && win().timeBody().press ("time-mode-0") && time().algorithm == recipe::TimeAlgorithm::akaiClassic,
                   "akai: Classic, Revised and Hard are each chosen by a click");
            check (typed ("time-cycle", "600") && time().akai->cycleLength == 600, "akai: the cycle is typed");
            const auto kept = host->document().controller().session().recipeHash();
            typed ("time-cycle", "5000");
            check (host->document().controller().session().recipeHash() == kept && win().refusalShown() == "a cycle is 20 to 2,000 samples, not 5000", "akai: a cycle outside its range is refused, with the reason: " + win().refusalShown());
            snapshot ("akai.png");
            const auto was = win().getBounds();
            for (const auto& size : { std::make_pair (W::dockedMinimumWidth, W::dockedMinimumHeight), std::make_pair (1512, 900) })
            {
                win().setSize (size.first, size.second);
                bool fits = true;
                std::string which;
                for (const auto& c : win().timeBody().cells())
                    if (! win().timeBody().getLocalBounds().toFloat().contains (c.bounds) || editor::gui::measureText (c.format ? c.format (c.value) : c.text, c.type == editor::gui::ParameterBody::Cell::Type::big ? 21.f : 15.f, editor::gui::Weight::bold) > c.bounds.getWidth() - 8)
                        { fits = false; which += " " + c.id; }
                check (fits, "akai: at " + std::to_string (size.first) + " x " + std::to_string (size.second) + " every box is inside the module and holds its text" + which);
                click (win(), win().modeBounds (5).getCentre());
                click (win(), win().modeBounds (3).getCentre());             // switched on again, the rack shows all of the module
                const auto shown = win().getLocalArea (&win().timeBody(), win().timeBody().getLocalBounds());
                check (host->document().controller().session().recipeHash() == kept && win().getLocalBounds().contains (shown) && win().timeBody().getParentComponent()->getLocalBounds().contains (win().timeBody().getBounds()),
                       "akai: and all of its boxes are in view when it is switched on");
                check (shownIn ("time-note") == "Pitch can change", "akai: the module says in view that the pitch can change");
                snapshot (size.first == 1512 ? "akai-1512.png" : "akai-smallest.png");
            }
            win().setSize (was.getWidth(), was.getHeight());
            // a drag of the Length box: one undo step
            const auto steps = host->document().controller().session().undoDepth();
            auto& b = win().timeBody();
            const auto p = b.cell ("time-ratio")->bounds.getCentre();
            b.mouseDown (mouse (b, p, p, false));
            for (float dy : { -10.f, -40.f, -96.f }) b.mouseDrag (mouse (b, p.translated (0, dy), p, true));
            b.mouseUp (mouse (b, p.translated (0, -96), p, true));
            check (time().mode == recipe::TimeMode::ratio && time().ratio == 1.6 && host->document().controller().session().undoDepth() == steps + 1, "akai: the Length box dragged 96 px doubles the length, in one undo step");
            event ("undo");
            check (host->document().controller().session().recipeHash() == kept && shownIn ("time-to") == "150.0 BPM", "akai: Undo takes the whole drag back, in the boxes too");
            clickPlay();
        });
        until ("the stretched sound to play", [this] { return host->transportPlaying(); });
        now ([this]
        {
            check (! host->transportPlaysOriginal() && win().content().refusals.empty(), "akai: A plays the stretched sound");
            snapshot ("akai-playing.png");
            win().segmented ("A \xc2\xb7 Processed")->setSelected (1, true);
        });
        until ("B to be heard", [this] { return host->transportPlaying() && host->transportPlaysOriginal(); });
        now ([this] { win().segmented ("A \xc2\xb7 Processed")->setSelected (0, true); });
        until ("A to be heard again", [this] { return host->transportPlaying() && ! host->transportPlaysOriginal(); });
        now ([=, this] { rendersBefore = host->auditionRenders(); typed ("time-to", "160"); });
        until ("the new tempo to be heard without pressing Play again", [this] { return host->auditionRenders() > rendersBefore && host->transportPlaying(); });
        now ([=, this]
        {
            check (length() == 66150, "akai: a tempo set while it plays is heard at once");
            clickStop();
            const auto kept = host->document().controller().session().recipeHash();
            auto& h = win().timeHeader();
            click (h, h.powerDotBounds().getCentre());
            check (time() == recipe::Time {} && ! win().timeBody().isVisible() && length() == 88200, "akai: the module's switch bypasses it");
            click (h, h.powerDotBounds().getCentre());
            check (host->document().controller().session().recipeHash() == kept && win().timeBody().isVisible(), "akai: and gives it back as it was");
            exportsTo = fs::absolute (out / "akai-exports");
            fs::remove_all (exportsTo);
            fs::create_directories (exportsTo);
            host->dragFolder = fs::absolute (out / "akai-dragged");
            fs::remove_all (host->dragFolder);
        });
        write ("Export Audio of the stretched sound", [this] { return exportsTo; }, "Akai", { 32, true }, false);
        now ([this]
        {
            check (written->ok() && preview()[0].size() == 66150 && worst (readBack ((*written)->file), preview()) == 0.0, "akai: the exported file is, sample for sample, what A plays");
            event ("save");
            check (! host->unsaved(), "akai: Save keeps it");
            win().wavTile().mouseEnter (mouse (win().wavTile(), { 5, 5 }, { 5, 5 }, false));
        });
        until ("the WAV to drag", [this] { return host->dragFile().has_value(); });
        now ([this]
        {
            check (worst (readBack (*host->dragFile()), preview()) <= 2.0 / 8388608, "akai: the WAV to drag is what A plays, at 24 bits");
            const auto id = host->document().virtualSample()->id;
            check (number ("SELECT out_duration_ms FROM virtual_samples WHERE id = " + std::to_string (id)) == 1500 && number ("SELECT CAST(out_bpm AS INTEGER) FROM virtual_samples WHERE id = " + std::to_string (id)) == 160,
                   "akai: the library knows its new length (1.5 s) and tempo (160)");
            open (wideId, host, id);
        });
        until ("the stretched sample to open again", [this] { return host != nullptr; });
        now ([=, this]
        {
            check (! host->unsaved() && win().timeBody().isVisible() && shownIn ("time-from") == "120.0 BPM" && shownIn ("time-to") == "160.0 BPM" && shownIn ("time-cycle") == "600" && length() == 66150,
                   "akai: opened again, it is as it was saved");
            model->setLoop (false);
        });
    }

    /** 006: the slicer says when Sensitivity changes nothing for this sample; stored markers open as they were stored. */
    void stored()
    {
        now ([this] { open (stereoId, host, lastSaved (stereoId)); });
        until ("the editor for the stored markers", [this] { return host != nullptr; });
        now ([this]
        {
            win().segmented ("Transients")->setSelected (0, true);
        });
        until ("the sensitivity's range to be measured", [this] { return win().sensitivityChangesNothing(); });
        now ([this]
        {
            check (true, "006: on the showcase break, whose transients are the same at 0, 50 and 100, the slicer says \"same at any setting\"");
            snapshot ("fix-same-at-any-setting.png");
            const auto was = win().getBounds();
            win().setSize (W::minimumWidth, W::minimumHeight);
            snapshot ("fix-same-at-any-setting-smallest.png");
            win().setSize (was.getWidth(), was.getHeight());
            const auto id = host->document().virtualSample() ? host->document().virtualSample()->id : 0;
            check (id != 0, "006: the sample opened is a saved one");
            host.reset();
            // as an earlier version could have saved it: a detected marker one frame after the region start
            std::vector<virt::SliceMarker> old (2);
            old[0].startFrame = 1;
            old[0].detector = "tg.onset.flux/1";
            old[0].sensitivity = 0.95;
            old[0].strength = 0.04;
            old[1] = old[0];
            old[1].startFrame = 40000;
            const virt::WriteGuard mayWrite = [] { return std::optional<std::string>(); };
            const auto r = virt::saveSliceMarkers (model->organisation(), mayWrite, id, old);
            check (r.ok(), "006: the markers of an earlier version are stored");
            open (stereoId, host, id);
        });
        until ("the editor with the stored markers", [this] { return host != nullptr; });
        now ([this]
        {
            const auto& c = win().content();
            check (c.regionStart == 0 && c.slices == std::vector<std::int64_t> { 0, 1, 40000 } && ! host->unsaved(), "006: a stored edit opens with exactly its stored markers, the one a frame after the start too");
        });
    }

    /** A sheet that is closed twice before the message that deletes it runs is deleted once. */
    void closedTwice()
    {
        now ([this]
        {
            sheetOwner.setSize (1200, 900);
            sheet = SmartFolderEditor::show (sheetOwner, *model, SmartFolderEditor::forNew (*model, std::nullopt));
            check (sheet != nullptr && sheet->onClose != nullptr, "the smart folder editor opens");
            if (sheet == nullptr) return;
            const auto twice = sheet->onClose;
            twice();
            twice();
        });
        until ("the smart folder editor to be deleted", [this] { return sheet == nullptr; });
        now ([this] { check (sheetOwner.getNumChildComponents() == 0, "closed twice, the smart folder editor is deleted once"); });
    }

    // ---- owner decision 43 b ------------------------------------------------------------------------------------
    static bool allInside (const juce::Component& root, const juce::Component& c, std::string& which)
    {
        for (auto* k : c.getChildren())
            if (k->isVisible() && k->getWidth() > 0 && ! root.getLocalBounds().contains (root.getLocalArea (k, k->getLocalBounds()))) { which = k->getName().toStdString() + " " + k->getBoundsInParent().toString().toStdString(); return false; }
        return true;
    }
    void larger()
    {
        now ([this]
        {
            check (EditorHost::scaleFor (1.0f, 1200, 700) == 1.0f && EditorHost::scaleFor (1.15f, 1920, 1200) == 1.15f, "43 b: at 100 % the editor's scale is 1 on any display; at 115 % it is 1.15 where that fits");
            const float laptop = EditorHost::scaleFor (1.15f, 1512, 944);
            check (laptop > 1.0f && laptop < 1.15f && 1512 / laptop >= W::minimumWidth - 0.01f && (944 - 32) / laptop >= W::minimumHeight - W::titleBarHeight - 0.01f,
                   "43 b: on a 1512 x 944 laptop screen the editor takes the largest size at which its whole layout fits: " + std::to_string (laptop));
            host.reset();
            juce::Desktop::getInstance().setGlobalScaleFactor (1.15f);
            open (stereoId, host);
        });
        until ("the editor at 115 %", [this] { return host != nullptr; });
        now ([this]
        {
            const auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
            std::string out1;
            // The largest scale up to 115 % at which the whole layout fits this display (1.15 on 1920 x 1200; less on a small one). A
            // display too small for the layout even at 100 % cannot hold the window; that is said, not passed as "inside".
            const float global = juce::Desktop::getInstance().getGlobalScaleFactor(), scale = host->getDesktopScaleFactor();
            const float dw = d != nullptr ? (float) d->userBounds.getWidth() * global : 0, dh = d != nullptr ? (float) d->userBounds.getHeight() * global : 0;
            const std::string where = " (display " + std::to_string ((int) dw) + " x " + std::to_string ((int) dh) + ", scale " + std::to_string (scale) + ")";
            check (d != nullptr && std::abs (scale - EditorHost::scaleFor (1.15f, dw, dh)) < 1e-4f, "43 b: the editor opens at the scale its rule gives for this display" + where);
            if (dw >= (float) W::minimumWidth && dh - 32 >= (float) (W::minimumHeight - W::titleBarHeight))
                check (d != nullptr && (d->userBounds.toFloat() * (global / scale)).expanded (1.0f).contains (host->getBounds().toFloat()), "43 b: at 115 % the editor window opens inside the display" + where);
            else
            {
                std::printf ("not run: the display is %d x %d, this needs %d x %d: 43 b: at 115 %% the editor window opens inside the display\n", (int) dw, (int) dh, W::minimumWidth, W::minimumHeight - W::titleBarHeight + 32);
                ++notRun;
            }
            // D-61: the smallest layout is 1220 x 748; the usual one is still due wherever the display holds it
            const bool usual = dw >= (float) W::minimumWidth && dh - 32 >= (float) (W::minimumHeight - W::titleBarHeight);
            // Below that height the system makes the window as tall as the display allows; it must be that tall, and every control still inside.
            const float room = std::min (dh, (float) selftest::usableDisplay().getHeight() * global);
            const bool low = room - 32 < (float) W::dockedMinimumHeight;
            const bool whole = win().getWidth() >= (usual ? W::minimumWidth : W::dockedMinimumWidth) && (float) win().getHeight() * scale >= (low ? room - 32 : (float) W::dockedMinimumHeight * scale);
            const bool inside = allInside (win(), win(), out1);
            check (whole && inside, "43 b: at 115 % every visible control is inside the window (" + std::to_string (win().getWidth()) + " x " + std::to_string (win().getHeight()) + ")" + (out1.empty() ? std::string() : ": not " + out1));
            snapshot ("fix-larger-interface.png");
            host.reset();
            juce::Desktop::getInstance().setGlobalScaleFactor (1.0f);
        });
    }

    // ---- SV-BETA-012 and 016 -----------------------------------------------------------------------------------
    std::vector<std::vector<float>> preview()   // the current edits as Play renders them
    {
        auto a = render::renderAudio (*host->document().pcm(), host->document().controller().recipe());
        std::vector<std::vector<float>> v;
        if (a) for (const auto& c : a->channels) v.emplace_back (c.begin(), c.end());
        return v;
    }
    static std::vector<std::vector<float>> readBack (const fs::path& f)
    {
        auto r = audio::PcmReader::open (f);
        if (! r) return {};
        auto p = render::readAll (**r);
        return p ? p->channels : std::vector<std::vector<float>> {};
    }
    static double worst (const std::vector<std::vector<float>>& a, const std::vector<std::vector<float>>& b)
    {
        if (a.empty() || a.size() != b.size() || a[0].size() != b[0].size()) return 1e9;
        double w = 0;
        for (std::size_t c = 0; c < a.size(); ++c) for (std::size_t n = 0; n < a[c].size(); ++n) w = std::max (w, (double) std::abs (a[c][n] - b[c][n]));
        return w;
    }
    static std::string textOf (const fs::path& f) { const auto b = bytes (f); return std::string ((const char*) b.getData(), b.getSize()); }
    static juce::MemoryBlock bytes (const fs::path& f) { juce::MemoryBlock b; juce::File (juce::String::fromUTF8 (pathToUtf8 (f).c_str())).loadFileAsData (b); return b; }
    std::int64_t number (const std::string& sql) { return model->database().scalarInt (sql); }
    bool refusedWith (const char* code) const { return written && ! written->ok() && written->error().code == code; }
    void write (std::string label, std::function<fs::path()> folder, std::string name, EditorAudioFormat format, bool replace)
    {
        now ([this, folder, name, format, replace] { written.reset(); host->exportAudio (folder(), name, format, replace, [this] (Result<EditorAudioFile> r) { written.emplace (std::move (r)); }); });
        until (std::move (label), [this] { return written.has_value(); });
    }
    void saving()
    {
        now ([this]
        {
            exportsTo = fs::absolute (out / "exports");
            fs::remove_all (exportsTo);
            fs::create_directories (exportsTo);
            open (stereoId, host);
        });
        until ("the editor for saving", [this] { return host != nullptr; });
        now ([this]
        {
            host->dragFolder = fs::absolute (out / "dragged");
            fs::remove_all (host->dragFolder);
            event ("stage", 1, 0, "4");
            event ("gain", 0, 0, "-3");
            versionsBefore = number ("SELECT count(*) FROM virtual_recipe_history");
        });
        const auto here = [this] { return exportsTo; };
        write ("Export Audio, 32-bit float", here, "My edit: v1", { 32, true }, false);
        now ([this]
        {
            const bool ok = written->ok();
            check (ok, "012: Export Audio writes the unsaved edits: " + (ok ? pathToUtf8 ((*written)->file.filename()) : written->error().message));
            if (! ok) return;
            check (worst (readBack ((*written)->file), preview()) == 0.0, "012: the 32-bit float file is, sample for sample, what the editor plays");
            check (pathToUtf8 ((*written)->file.filename()).find (':') == std::string::npos, "012: the name is cleaned by the export name rules");
            check (host->unsaved() && number ("SELECT count(*) FROM virtual_recipe_history") == versionsBefore, "012: exporting saved nothing: the edits are still unsaved");
            firstBytes = bytes ((*written)->file);
        });
        write ("Export Audio over an existing name", here, "My edit: v1", { 16, false }, false);
        now ([this]
        {
            check (refusedWith ("exists") && bytes (exportsTo / utf8ToPath (editorAudioFileName ("My edit: v1"))) == firstBytes, "012: a name that is taken is not overwritten; the file there is untouched");
            check (freeEditorAudioName (exportsTo, "My edit: v1") == "My edit: v1 2", "012: and a free name is offered");
        });
        write ("Export Audio replacing, confirmed", here, "My edit: v1", { 16, false }, true);
        now ([this] { check (written->ok() && (*written)->dither == "tpdf" && worst (readBack ((*written)->file), preview()) <= 2.0 / 32768, "012: replaced only when confirmed; 16-bit, dithered by pack export's policy, within 2 steps of what plays"); });
        write ("Export Audio into a library", [this] { return model->absolutePath (stereoId).parent_path(); }, "intruder", { 24, false }, false);
        now ([this]
        {
            const auto library = model->absolutePath (stereoId).parent_path();
            check (refusedWith ("destination_inside_library") && ! fs::exists (library / "intruder.wav"), "012: a folder inside a library is refused, and nothing is written there");
            std::error_code ec;
            fs::create_directory_symlink (library, exportsTo / "alias", ec);
            linked = ! ec;
            ec.clear();
            fs::create_hard_link (model->absolutePath (stereoId), exportsTo / "source.wav", ec);
            hard = ! ec;
        });
        write ("Export Audio through a link into the library", [this] { return linked ? exportsTo / "alias" : exportsTo; }, "intruder", { 24, false }, false);
        now ([this] { check (! linked || refusedWith ("destination_inside_library"), std::string ("012: a link into a library is refused too") + (linked ? "" : " (no links on this system: NOT TESTED)")); });
        write ("Export Audio onto the source by another name", here, "source", { 24, false }, true);
        now ([this]
        {
            check (! hard || refusedWith ("not_replaceable"), std::string ("012: the original is never replaced, under any name of it") + (hard ? "" : " (no hard links on this system: NOT TESTED)"));
            // Save As and Save as new variation
            event ("slice-add", win().content().regionStart + (win().content().regionEnd - win().content().regionStart) / 2);
            const auto before = number ("SELECT count(*) FROM virtual_samples");
            const auto oldId = host->document().virtualSample() ? host->document().virtualSample()->id : 0;
            const std::string recipeOfOld = "SELECT COALESCE(max(recipe_id), 0) FROM virtual_samples WHERE id = " + std::to_string (oldId);
            const auto oldRecipe = number (recipeOfOld);
            check (host->saveAsNow ("  ", false).has_value(), "012: Save As without a name is refused");
            const auto why = host->saveAsNow ("Separate one", false);
            const auto id = host->document().virtualSample()->id;
            check (! why && number ("SELECT count(*) FROM virtual_samples") == before + 1 && id != oldId && host->document().name() == "Separate one" && ! host->unsaved(),
                   "012: Save As makes one separately named virtual sample, and the window edits it" + (why ? ": " + *why : std::string()));
            check (number ("SELECT variation_of_id IS NULL FROM virtual_samples WHERE id = " + std::to_string (id)) == 1, "012: it stands on its own");
            check (number (recipeOfOld) == oldRecipe, "012: the one it came from is as it was last saved");
            check (number ("SELECT count(*) FROM virtual_slices WHERE virtual_id = " + std::to_string (id)) == 2 && win().content().slices.size() == 2, "012: the slice markers go with it");
            host->clearPlace();                            // Save & Add without a folder (D-61) is what "Save as new variation" was
            win().saveAndAdd().setName ("Varied");
            win().saveAndAdd().saveButton().onClick();
            check (host->document().name() == "Varied" && number ("SELECT variation_of_id FROM virtual_samples WHERE id = " + std::to_string (host->document().virtualSample()->id)) == id,
                   "012: a new edited sample without a folder still records what it was made from");
            snapshot ("fix-save-as.png");
            // the drag
            check (! host->dragFile(), "016: no file is made before the pointer comes to the tile");
            event ("gain", 0, 0, "-9");   // unsaved again
            win().wavTile().mouseEnter (mouse (win().wavTile(), { 5, 5 }, { 5, 5 }, false));
        });
        until ("the WAV to drag", [this] { return host->dragFile().has_value(); });
        now ([this]
        {
            dragged = *host->dragFile();
            check (dragged.filename() == "Varied.wav" && worst (readBack (dragged), preview()) <= 2.0 / 8388608, "016: with unsaved edits, the WAV to drag is what plays, at 24 bits, under the sample's name");
            juce::StringArray files;
            bool canMove = true;
            const juce::DragAndDropTarget::SourceDetails d (host->tileDragDescription(), &win().wavTile(), {});
            check (host->shouldDropFilesWhenDraggedExternally (d, files, canMove) && files.size() == 1 && ! canMove && juce::File (files[0]).existsAsFile(), "016: a drag that leaves the app hands that file over, as a copy");
            draggedBytes = bytes (dragged);
            event ("gain", 0, 0, "-12");
            files.clear();
            check (! host->shouldDropFilesWhenDraggedExternally (d, files, canMove) && files.isEmpty(), "016: after another edit the earlier file is not handed over as the current one");
        });
        until ("the WAV of the newer edit", [this] { return host->dragFile().has_value(); });
        now ([this]
        {
            check (*host->dragFile() != dragged && bytes (dragged) == draggedBytes, "016: the newer edit is another file; the one already dropped is unchanged");
            // D-59: the root note of the source, once it is known, is stated in the file; nothing else of the file changes
            check (! library::establishedRootNote (model->database(), stereoId) && textOf (*host->dragFile()).find ("smpl") == std::string::npos,
                   "016: with no root note known, the file states none, as before");
            withoutRoot = *host->dragFile();
            library::setUserAttribute (model->database(), stereoId, "root_note", 40.0, std::nullopt, false);
            check (! host->dragFile(), "016: with a root note set in the library, the file made before is not handed over as the current one");
            win().wavTile().mouseEnter (mouse (win().wavTile(), { 5, 5 }, { 5, 5 }, false));
        });
        until ("the WAV that states the root note", [this] { return host->dragFile().has_value(); });
        now ([this]
        {
            const auto with = textOf (*host->dragFile()), without = textOf (withoutRoot);
            // the chunk is added at the end: format and audio are the same bytes, and the size field of RIFF differs
            check (host->dragFile()->filename() == withoutRoot.filename() && with.size() > without.size() && with.compare (8, without.size() - 8, without, 8, std::string::npos) == 0,
                   "016: then name, format and audio are the same bytes, with the root note added at the end");
            const auto at = with.rfind ("smpl");
            check (at != std::string::npos && (int) (unsigned char) with[at + 8 + 12] == 40, "016: and it is the library's root note");
            host.reset();
            check (fs::exists (dragged), "016: closing the editor deletes neither");
            open (monoId != 0 ? monoId : stereoId, host);
        });
        until ("the mono sample's editor", [this] { return host != nullptr; });
        now ([this]
        {
            event ("effect-add", 0, 0, "Stereo width");
            check (monoId == 0 || ! win().wavTile().isAvailable(), "D-58: with a refused stage the tile cannot be dragged");
        });
        write ("Export Audio with a refused stage", here, "refused", { 24, false }, false);
        now ([this] { check (monoId == 0 || (! written->ok() && written->error().message.find ("stereo width") != std::string::npos && ! fs::exists (exportsTo / "refused.wav")), "D-58: Export Audio with a refused stage writes nothing and names it"); });
    }

    // ---- D-70 (Review 10, decision 7): the transient shaper renders and has no controls: nothing here makes or switches on one, and a sample that has them keeps them.
    // Until D-74 this was also so of the shaper; its controls are tested by --loudness-selftest. The sample here has two shapers, one on and one off
    void withoutControls()
    {
        now ([this]
        {
            int usable = 0; bool named = false;
            juce::PopupMenu menu = W::addEffectMenu();
            for (juce::PopupMenu::MenuItemIterator i (menu); i.next();)
            {
                const auto& item = i.getItem();
                if (item.itemID == 0) continue;
                const bool gated = item.text.containsIgnoreCase ("transient");
                named = named || gated;
                if (item.isEnabled) { ++usable; check (! gated && (item.itemID == 1 || item.itemID == 2 || item.itemID == 4 || item.itemID == 7), "D-70: + Add offers " + item.text.toStdString()); }
            }
            check (usable == 4 && named, "D-70, D-75: + Add offers four effects; the transient shaper is named and cannot be chosen");
            const auto source = host ? host->document().source().sampleId : stereoId;
            open (source, host);
        });
        until ("an editor for D-70", [this] { return host != nullptr; });
        now ([this]
        {
            auto r = host->document().controller().recipe();
            r.effects = { { "0c6270f9-3f9b-5ced-8d6d-18f970136a4a", false, "tg.transient/1", std::nullopt, recipe::TransientParams { 3, 1, 0.2 } },
                          { "0c6270f9-3f9b-5ced-8d6d-18f970136a4b", true, "tg.transient/1", std::nullopt, recipe::TransientParams { 6, -3, 0.5 } } };
            gatedRecipe = r;
            const auto made = editor::RecipeStore (model->database()).create (host->document().source().sampleId, "With a shaper", r);
            check (made.ok(), "D-70: (a sample with a shaper that is on and one that is off)");
            gatedId = made ? made->id : 0;
            open (host->document().source().sampleId, host, gatedId);
        });
        until ("the sample with a shaper", [this] { return host != nullptr && host->document().virtualSample(); });
        now ([this]
        {
            const auto& fx = win().content().effects;
            check (fx.size() == 2 && fx[0].name == "Transient shaper" && fx[0].unavailable.empty() && ! fx[0].editable && fx[0].withoutControls.find ("no controls") != std::string::npos
                       && fx[1].name == "Transient shaper" && fx[1].state == editor::gui::StageState::bypassed && ! fx[1].editable && ! fx[1].withoutControls.empty(),
                   "D-70: the rack shows both, says that they have no controls, and opens nothing to set");
            check (win().content().refusals.empty() && ! host->unsaved(), "D-70: it renders, and opening it changes nothing");
            snapshot ("fix-filter-without-controls.png");
            for (int i = 0; i < 2; ++i) click (win(), win().effectBounds (i).getCentre());
            check (host->document().controller().recipe() == gatedRecipe, "D-70: a click on either row changes nothing");
            click (win(), { win().effectBounds (1).getRight() - 40, win().effectBounds (1).getCentreY() });
            check (host->document().controller().recipe() == gatedRecipe && ! host->unsaved() && win().content().effects[1].state == editor::gui::StageState::bypassed,
                   "D-70: a click on the switch of the shaper that is off leaves it off, in the edit and in the picture");
            clickSwitch (0);
        });
        // ---- D-71 (Review 11, decision 7): a warning first, then one way off
        until ("the question before the shaper is switched off", [this] { return question() != nullptr; });
        now ([this]
        {
            if (question() == nullptr) return;           // said above
            const auto text = question()->getDescription();
            check (question()->getName() == "Switch off the transient shaper?" && text.contains ("no controls in this version") && text.contains ("Undo") && text.contains ("earlier version"), "D-71: the question: " + question()->getName().toStdString() + " " + text.replace ("\n", " ").toStdString());
            check (question()->getWidth() <= 720 && question()->getHeight() <= 520, "D-71: it fits in 720 x 520: " + std::to_string (question()->getWidth()) + " x " + std::to_string (question()->getHeight()));
            check (host->document().controller().recipe() == gatedRecipe && win().content().effects[0].state == editor::gui::StageState::on, "D-71: while it is asked the shaper is on, in the edit and in the picture");
            snapshotOf (*question(), "fix-one-way-off-question.png");
            press ("Cancel");
        });
        until ("the question to close", [this] { return question() == nullptr; });
        now ([this]
        {
            check (host->document().controller().recipe() == gatedRecipe && ! host->unsaved() && win().content().effects[0].state == editor::gui::StageState::on, "D-71: Cancel leaves the shaper on, and nothing to save");
            clickSwitch (0);
        });
        until ("the question again", [this] { return question() != nullptr; });
        now ([this] { press ("Switch Off"); });
        until ("the shaper to be off", [this] { return question() == nullptr && host->document().controller().recipe().effects[0].bypass; });
        now ([this]
        {
            auto off = gatedRecipe;
            off.effects[0].bypass = true;
            check (host->document().controller().recipe() == off && win().content().effects[0].state == editor::gui::StageState::bypassed, "D-70: the shaper that is on can be switched off, and only that changed");
            const auto tip = win().reasonAt (win().effectBounds (0).getCentre());
            check (tip.find ("switched off") != std::string::npos && tip.find ("Undo") != std::string::npos && tip.find ("earlier version") != std::string::npos, "D-71: the row's tooltip says why and what brings it back: " + tip);
            clickSwitch (0);
            check (question() == nullptr && host->document().controller().recipe() == off && win().content().effects[0].state == editor::gui::StageState::bypassed, "D-70: and not on again by its switch");
            const auto was = host->getBounds();
            host->setSize (W::dockedMinimumWidth, W::dockedMinimumHeight);
            check (win().effectBounds (0).getHeight() > 0 && win().getLocalBounds().toFloat().contains (win().effectBounds (0).withHeight (1)), "D-71: at the smallest size of the editor the row is there");
            snapshot ("fix-one-way-off-smallest.png");
            host->setBounds (was);
            event ("undo");
            check (host->document().controller().recipe() == gatedRecipe, "D-70: Undo brings it back as it was");
            event ("redo");
            check (host->document().controller().recipe() == off, "D-71: Redo is the same step again, and asks nothing");
            check (host->saveNow().has_value() == false, "D-71: saved with the shaper off");
            open (host->document().source().sampleId, host, gatedId);
        });
        until ("the sample with its shaper off, opened again", [this] { return host != nullptr && host->document().virtualSample(); });
        now ([this]
        {
            auto off = gatedRecipe;
            off.effects[0].bypass = true;
            check (host->document().controller().recipe() == off && ! host->unsaved(), "D-71: opened again it is as it was saved, with every setting");
            clickSwitch (0);
            check (question() == nullptr && host->document().controller().recipe() == off, "D-71: and its switch does not bring it back");
            event ("version", 1);
            check (host->document().controller().recipe() == gatedRecipe, "D-71: the earlier version does");
            check (host->saveNow().has_value() == false, "D-71: saved with it on");
            event ("effect-add", 0, 0, "Transient shaper");
            check (host->document().controller().recipe() == gatedRecipe, "D-70: it is not added when the window is asked for it by name");
            event ("gain", 0, 0, "-3");
            check (host->saveNow().has_value() == false, "D-70: another edit of it is saved");
            const auto kept = editor::RecipeStore (model->database()).recipe (number ("SELECT recipe_id FROM virtual_samples WHERE id = " + std::to_string (gatedId)));
            check (kept.ok() && kept->effects == gatedRecipe.effects && kept->level.gainDb == -3 && kept->schemaVersion == gatedRecipe.schemaVersion, "D-70: with both stages as they were, in the same recipe version");
        });
        // ---- D-71: a stage of a later version fails closed, and the window names the original
        now ([this]
        {
            auto r = gatedRecipe;
            r.effects[0].algorithm = "tg.transient/9";
            const auto made = editor::RecipeStore (model->database()).create (host->document().source().sampleId, "From a later version", r);
            check (made.ok(), "D-71: (a sample with a shaper of a later version)");
            gatedRecipe = r;
            gatedId = made ? made->id : 0;
            open (host->document().source().sampleId, host, gatedId);
        });
        until ("the sample of a later version", [this] { return host != nullptr && host->document().virtualSample(); });
        now ([this]
        {
            const auto n = win().standingNotice();
            check (n.find ("tg.transient/9") != std::string::npos && n.find ("ORIGINAL") != std::string::npos && n.find (host->document().source().fileName) != std::string::npos && n.find ("switched off") == std::string::npos,
                   "D-71: the notice names the stage and the original, and does not offer a switch that does nothing: " + n);
            clickSwitch (0);
            check (question() == nullptr && host->document().controller().recipe() == gatedRecipe && ! host->unsaved(), "D-71: its switch does nothing");
            check (win().content().audition != 0, "D-71: B, the original, is what is selected");
            const auto was = host->getBounds();
            host->setSize (W::dockedMinimumWidth, W::dockedMinimumHeight);
            snapshot ("fix-later-version-smallest.png");
            host->setBounds (was);
            clickPlay();
        });
        until ("the original to play", [this] { return host->transportPlaying(); });
        now ([this] { check (host->transportPlaysOriginal(), "D-71: Play gives the original, not the edit without its shaper"); clickStop(); });
    }
    juce::AlertWindow* question()
    {
        auto* a = dynamic_cast<juce::AlertWindow*> (juce::ModalComponentManager::getInstance()->getModalComponent (0));
        return a != nullptr && a->isCurrentlyModal() ? a : nullptr;
    }
    void press (const juce::String& text)
    {
        auto* q = question();
        juce::Button* b = nullptr;
        if (q != nullptr) for (auto* c : q->getChildren()) if (auto* k = dynamic_cast<juce::Button*> (c); k != nullptr && k->getButtonText() == text) b = k;
        check (b != nullptr, "(the button " + text.toStdString() + ")");
        if (b != nullptr) b->triggerClick();
    }
    void clickSwitch (int i) { click (win(), { win().effectBounds (i).getRight() - 40, win().effectBounds (i).getCentreY() }); }
    recipe::Recipe gatedRecipe;
    std::int64_t gatedId = 0;

    fs::path exportsTo, dragged;
    std::optional<Result<EditorAudioFile>> written;
    juce::MemoryBlock firstBytes, draggedBytes;
    std::int64_t versionsBefore = 0;
    bool linked = false, hard = false;
    fs::path withoutRoot;
    int rendersBefore = 0;
    juce::Component sheetOwner;
    juce::Component::SafePointer<SmartFolderEditor> sheet;
    std::function<void (int)> done;
    fs::path out;
    std::unique_ptr<AppModel> model;
    std::unique_ptr<EditorHost> host, second;
    std::int64_t wideId = 0, gradedId = 0, stereoId = 0, monoId = 0;
    std::vector<std::pair<juce::File, juce::MemoryBlock>> sources;
    std::deque<Step> steps;
    int ticks = 0, failures = 0;
    juce::uint32 startedAt = 0;
};

EditorFixesSelfTest::EditorFixesSelfTest (const juce::StringArray& args, std::function<void (int)> finish) : impl (std::make_unique<Impl> (args, std::move (finish))) {}
EditorFixesSelfTest::~EditorFixesSelfTest() = default;

} // namespace sv::gui
