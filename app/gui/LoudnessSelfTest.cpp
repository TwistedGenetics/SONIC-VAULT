#include "LoudnessSelfTest.h"
#include "AppModel.h"
#include "EditorHost.h"
#include "ExportSheets.h"
#include "MainComponent.h"
#include "Organisation.h"
#include "SelfTestWindow.h"
#include "sv/core/Hash.h"
#include "sv/audio_io/PcmReader.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include "sv/engine/Audition.h"
#include "sv/virtual/Organiser.h"
#include "sv/editor/ParameterRanges.h"
#include "sv/editor/RecipeStore.h"
#include "sv/render/PeakReport.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <limits>
#include <map>

namespace sv::gui {

namespace fs = std::filesystem;
using W = editor::gui::EditorWindowA;
using Choice = editor::gui::LoudPanel::Choice;

struct LoudnessSelfTest::Impl final : private juce::Timer
{
    Impl (const juce::StringArray& args, std::function<void (int)> finish) : done (std::move (finish))
    {
        const auto value = [&] (const char* name) { const int i = args.indexOf (name); return i >= 0 && i + 1 < args.size() ? args[i + 1].toStdString() : std::string(); };
        out = fs::absolute (utf8ToPath (value ("--loudness-selftest")));
        fs::create_directories (out);
        AppModel::Options o;
        o.database = value ("--db");
        o.peaks = value ("--peaks");
        o.audio = false;
        o.simulatedAudio = true;
        o.outputTapForTests = [this] (const float* const* x, int channels, int frames)      // what the device gets
        {
            if (tap.on)
            {
                auto at = tap.used.load();
                for (int i = 0; i < frames && at + 1 < tap.data.size(); ++i) { tap.data[at++] = x[0][i]; tap.data[at++] = x[channels > 1 ? 1 : 0][i]; }
                tap.used = at;
            }
            ++tap.blocks;
        };
        o.watchFolders = false;
        o.autoUpdate = false;
        model = std::make_unique<AppModel> (o);
        const std::string name = args.contains ("--select") ? value ("--select") : std::string ("Amen_Break");
        if (! model->selectBySubstring (name) || ! model->selectedId()) { check (false, "a sample matching " + name); end(); return; }
        sample = *model->selectedId();
        file = juce::File (juce::String::fromUTF8 (pathToUtf8 (model->absolutePath (sample)).c_str()));
        file.loadFileAsData (bytes);
        juce::Process::makeForegroundProcess();
        plan();
        startTimer (20);
    }
    ~Impl() override { stopTimer(); host.reset(); sheet.deleteAndZero(); exports.reset(); frame.reset(); main.reset(); model.reset(); }

    // ---- the harness
    struct Step { std::string name; std::function<bool()> run; };
    void now (std::function<void()> f) { steps.push_back ({ "", [f = std::move (f)] { f(); return true; } }); }
    void until (std::string what, std::function<bool()> ready) { steps.push_back ({ std::move (what), std::move (ready) }); }
    void wait (int ms) { auto from = std::make_shared<juce::uint32> (0); until ("time", [from, ms] { if (*from == 0) *from = juce::Time::getMillisecondCounter(); return juce::Time::getMillisecondCounter() - *from >= (juce::uint32) ms; }); }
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
        if (++ticks < 750) return;
        check (false, "waited 15 s for: " + steps.front().name);
        steps.pop_front();
        ticks = 0;
    }
    void end()
    {
        stopTimer();
        juce::MemoryBlock after;
        check (file.loadFileAsData (after) && after == bytes, "the source file is unchanged, byte for byte");
        std::printf ("loudness: %d check(s) failed\n", failures);
        juce::MessageManager::callAsync ([d = done, rc = failures == 0 ? 0 : 1] { d (rc); });
    }
    W& win() { return host->editorWindow(); }
    editor::gui::LoudPanel& panel() { return win().loudPanel(); }
    void event (std::string n, std::int64_t a = 0, std::int64_t b = 0, std::string text = {}) { win().onEvent ({ std::move (n), a, b, std::move (text) }); }
    static juce::MouseEvent mouse (juce::Component& c, juce::Point<float> p, juce::Point<float> down, bool dragged)
    { return { juce::Desktop::getInstance().getMainMouseSource(), p, juce::ModifierKeys::leftButtonModifier, 0.f, 0.f, 0.f, 0.f, 0.f, &c, &c, juce::Time::getCurrentTime(), down, juce::Time::getCurrentTime(), 1, dragged }; }
    static void click (juce::Component& c, juce::Point<float> p) { const auto e = mouse (c, p, p, false); c.mouseDown (e); c.mouseUp (e); }
    void snapshot (const std::string& name) { snapshotOf (win(), name); }
    void snapshotOf (juce::Component& c, const std::string& name)
    {
        const auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
        juce::File f (juce::String::fromUTF8 (pathToUtf8 (out / (name + ".png")).c_str()));
        f.deleteFile();
        juce::FileOutputStream s (f);
        if (s.openedOk()) juce::PNGImageFormat().writeImageToStream (img, s);
    }
    /** A click as a person makes one: the window is brought where the display shows the place, the mouse reaches it, and nothing lies over it. */
    void press (std::string what, std::function<juce::Component*()> component, std::function<juce::Point<float>()> place, bool inRack = false)
    {
        if (inRack) now ([this, what, component, place] { turnWheel (what, *component(), place); });
        auto bring = std::make_shared<selftest::Bring>();
        until ("the mouse to reach " + what, [bring, component, place] { return bring->ask ({ component(), place() }) == selftest::Bring::State::done; });
        now ([this, what, component, place]
        {
            auto* c = component();
            auto* top = c->getTopLevelComponent();
            const auto at = top->getLocalPoint (c, place());
            check (selftest::reached (*top, at) && top->getComponentAt (at) == c, "the mouse reaches " + what);
            click (*c, place());
        });
    }
    /** A low display does not show the lowest part of the rack: a person turns the wheel over the part that can be seen, until the place is in view. Said when it was needed. */
    void turnWheel (const std::string& what, juce::Component& c, const std::function<juce::Point<float>()>& place)
    {
        const auto low = [&] { return c.localPointToGlobal (place()).y > (float) selftest::usableDisplay().getBottom() - 12; };
        int turns = 0;
        for (; turns < 12 && low(); ++turns)
        {
            const juce::Point<float> over (win().effectBounds (0).getCentreX(), 200.f);
            win().mouseWheelMove (mouse (win(), over, over, false), { 0.f, -0.25f, false, false, false });
        }
        if (turns > 0) std::printf ("      %s: %d turn(s) of the wheel over the rack\n", what.c_str(), turns);
    }
    /** The buttons of the two lines: the whole button is on the part of the display that windows can use, the mouse reaches its middle, and Tab gets there too. On
        every display (Review 14, ruling 1). */
    void pressLine (std::string what, std::function<editor::gui::LoudLineView*()> line)
    {
        const auto place = [line] { return line()->buttonBounds().getCentre(); };
        now ([this, what, line]
        {
            auto* c = line();
            const auto stops = juce::KeyboardFocusTraverser().getAllComponents (&win());
            check (c->getWantsKeyboardFocus() && std::find (stops.begin(), stops.end(), c) != stops.end(), "Tab reaches " + what);
        });
        auto bring = std::make_shared<selftest::Bring>();
        until ("the display to show " + what, [bring, line, place] { return bring->ask ({ line(), place() }) == selftest::Bring::State::done; });
        now ([this, what, line]
        {
            const auto b = win().localAreaToGlobal (win().getLocalArea (line(), line()->buttonBounds().toNearestInt()));
            const auto free = selftest::usableDisplay();
            std::printf ("      %s: the button is at %s of the display, %s of it is free; the editor is laid out %d px high\n", what.c_str(), b.toString().toRawUTF8(), free.toString().toRawUTF8(), win().layoutHeight());
            check (b.getHeight() > 20 && free.getY() <= b.getY() && b.getBottom() <= free.getBottom(), "all of " + what + " is above the Dock");
        });
        press (what, [line] { return line(); }, place);
    }
    void pressChoice (Choice c, const std::string& what) { press (what, [this] { return &panel(); }, [this, c] { return panel().buttonBounds (c).toFloat().getCentre(); }); }
    void pressPlay() { press ("Play", [this] { return &win().transportView(); }, [] { return juce::Point<float> (23.f, 21.f); }); }
    void open (std::optional<std::int64_t> edited = {})
    {
        now ([this, edited]
        {
            host.reset();
            EditorHost::openAsync (*model, sample, [this] (std::unique_ptr<EditorHost> h, std::string why) { if (! h) check (false, "the editor opens: " + why); host = std::move (h); }, edited);
        });
        until ("the editor", [this] { return host != nullptr; });
    }
    /** As a click on the A/B switch: it moves, and says so. */
    void side (int i) { win().segmented ("A \xc2\xb7 Processed")->setSelected (i, true); }
    std::string text() { return win().peakLine().line().text; }
    double dB() { const auto* r = host->headroom().report(); return r != nullptr ? render::levelDb (r->peak) : -999; }
    void measured (const std::string& what) { until ("the peak of " + what, [this] { return host->headroom().state() != editor::Headroom::State::measuring; }); }
    void gain (double g) { now ([this, g] { event ("gain", 0, 0, std::to_string (g)); }); }
    bool silent() { return ! model->playing() && ! host->transportPlaying() && model->editorNotesSounding() == 0; }
    void stop() { now ([this] { host->stopPlaying(); }); until ("silence", [this] { return silent(); }); }
    /** A new sound more than 6 dB over, whatever was said yes to before. */
    void loud() { now ([this] { event ("gain", 0, 0, std::to_string (30 + 0.01 * ++louder)); }); }

    void plan()
    {
        open();
        lines();
        question();
        everyWay();
        dragging();
        fit();
        filter();
        shaper();
        lists();
        originals();
        previews();
        now ([this] { host.reset(); });
    }

    // ---- the two lines
    void lines()
    {
        now ([this]
        {
            model->clearOutputReport();
            check (win().peakLine().getHeight() == 36 && win().outputLine().getHeight() == 36 && win().peakLine().getBottom() <= win().getHeight() - 10, "the lines are there, 36 px high, inside the window");
        });
        measured ("a new edit");
        wait (150);
        now ([this]
        {
            check (host->headroom().state() == editor::Headroom::State::fits && text().rfind ("Peak ", 0) == 0 && text().find (" dBFS") != std::string::npos, "before anything is played the Peak line has the edit's peak: " + text());
            check (win().outputLine().line().text == "Output: nothing played yet", "and the Output line says that nothing was played");
            check (host->auditionRenders() == 0 && silent(), "nothing was played to find out");
            event ("gain", 0, 0, "3");
            check (text() == "Peak: measuring\xe2\x80\xa6", "an edit takes the old number away at once");
            snapshot ("pending");
        });
        measured ("+3 dB");
        now ([this] { before = dB(); side (1); });
        measured ("the original");
        now ([this]
        {
            check (win().peakLine().line().note == "Original" && std::abs (before - dB() - 3) < 1e-6, "under B the line has the original's own peak, 3 dB lower, and says Original");
            snapshot ("original");
            side (0);
            check (win().peakLine().line().note.empty() && std::abs (dB() - before) < 1e-12, "and A's own again");
        });
    }

    // ---- the question, its three answers, by mouse and by keys
    void question()
    {
        loud();
        measured ("a very loud edit");
        now ([this]
        {
            started = model->clipsStarted();
            check (host->headroom().state() == editor::Headroom::State::over && text().rfind ("Over by ", 0) == 0 && win().peakLine().line().button == "Details", "the line says so before it is played: " + text());
        });
        pressLine ("Details", [this] { return &win().peakLine(); });
        now ([this]
        {
            check (panel().showsDetails() && panel().wording().contains ("sample peak") && panel().wording().contains ("would clip") && panel().wording().contains ("keeps every value"), "Details: " + panel().wording().replace ("\n", " | ").toStdString());
            snapshot ("over");
            (void) panel().keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
            check (! panel().isVisible(), "Escape closes the details");
        });
        pressPlay();
        until ("the question", [this] { return panel().showsQuestion(); });
        wait (200);
        now ([this]
        {
            check (silent() && model->clipsStarted() == started, "Play: until the answer nothing sounds, neither the edit nor the original");
            check (panel().wording().contains ("over full scale") && panel().wording().contains ("Turn your volume down") && panel().wording().contains ("one step"), "it says: " + panel().wording().replace ("\n", " | ").toStdString());
            check (panel().isCurrentlyModal(), "everything behind it waits");
            for (const auto c : { Choice::cancel, Choice::playAnyway, Choice::fit }) check (win().getLocalBounds().contains (panel().buttonBounds (c)) && ! panel().buttonBounds (c).isEmpty(), "its button is inside the window");
            snapshot ("question");
        });
        pressChoice (Choice::cancel, "Cancel");
        wait (150);
        now ([this] { check (! panel().isVisible() && ! panel().isCurrentlyModal() && silent() && model->clipsStarted() == started, "Cancel: it closes and nothing plays"); });
        // by keys: Space and Return answer with what has the focus, which is Cancel at first; a letter plays no note behind it
        for (const int key : { juce::KeyPress::escapeKey, juce::KeyPress::spaceKey, juce::KeyPress::returnKey })
        {
            now ([this] { win().transportView().onPlay (true); });
            until ("the question again", [this] { return panel().showsQuestion(); });
            now ([this, key]
            {
                (void) panel().keyPressed (juce::KeyPress ('a'));
                check (panel().showsQuestion() && win().content().keysOn.empty(), "a letter key plays no note behind the question");
                (void) panel().keyPressed (juce::KeyPress (key));
                check (! panel().isVisible() && silent(), "Escape, Space and Return, pressed at once, are Cancel");
            });
        }
        pressPlay();
        until ("the question again", [this] { return panel().showsQuestion(); });
        pressChoice (Choice::playAnyway, "Play Anyway");
        until ("the edit to play", [this] { return host->transportPlaying() && model->clipsStarted() > started; });
        now ([this] { check (! host->transportPlaysOriginal() && host->document().controller().recipe().level.gainDb > 30, "Play Anyway plays the edit, as loud as it is: nothing turned it down"); });
        until ("the Output line", [this] { return win().outputLine().line().button == "Clear"; });
        now ([this] { check (win().outputLine().line().text == "Output over 0 dBFS", "the Output line says what really went out"); snapshot ("output-over"); });
        stop();
        wait (300);
        now ([this] { check (win().outputLine().line().text == "Output over 0 dBFS", "it stays when the sound has ended"); });
        pressLine ("Clear", [this] { return &win().outputLine(); });
        now ([this] { check (win().outputLine().line().text == "Output: nothing played yet", "until Clear"); started = model->clipsStarted(); });
        pressPlay();
        until ("the same sound, without a second question", [this] { return host->transportPlaying(); });
        now ([this] { check (! panel().isVisible(), "the same sound is not asked about twice"); });
        stop();
    }

    // ---- every way of starting a sound (each with a new very loud sound)
    void way (const std::string& name, std::function<void()> start, std::function<bool()> heard)
    {
        loud();
        now ([this, start] { started = model->clipsStarted(); start(); });
        until (name + ": the question", [this] { return panel().showsQuestion(); });
        wait (150);
        now ([this, name] { check (silent() && model->clipsStarted() == started, name + ": asked about, and nothing sounds until the answer"); (void) panel().keyPressed (juce::KeyPress (juce::KeyPress::rightKey)); (void) panel().keyPressed (juce::KeyPress (juce::KeyPress::returnKey)); });
        until (name + ": Play Anyway is heard", heard);
        now ([this, name] { check (! panel().isVisible(), name + ": after Play Anyway it sounds"); midi = 0; win().releaseNote (62); });
        stop();
    }
    void everyWay()
    {
        const auto playing = [this] { return host->transportPlaying() && ! host->transportPlaysOriginal(); };
        const auto sounds = [this] { return model->playing() || model->editorNotesSounding() > 0; };
        now ([this] { host->midiSource = [this] (int n) { return n == 62 ? midi : 0; }; event ("slice-add", win().content().pcm->frames() / 2); });
        way ("the space bar", [this] { host->spacePressed(); host->keysChanged(); }, playing);
        way ("the main window's Play", [this] { host->togglePlay(); }, playing);
        way ("Play with Repeat on", [this] { event ("loop", 1); event ("play", 1); }, playing);
        now ([this] { event ("loop", 0); });
        way ("Play slice", [this] { event ("play-slice", 1); }, playing);
        way ("a key on the screen", [this] { win().playNote (62, 100); }, sounds);
        way ("the computer keyboard", [this] { (void) win().keyPressed (juce::KeyPress ('a', juce::ModifierKeys(), 'a')); }, sounds);
        now ([this] { (void) win().keyStateChanged (false); });
        way ("a MIDI note", [this] { midi = 90; }, sounds);
        way ("a key for a slice", [this] { win().setKeysPlaySlices (true); win().playNote (win().content().keys.root + 1, 100); }, sounds);
        now ([this] { win().releaseNote (win().content().keys.root + 1); win().setKeysPlaySlices (false); });
        // A/B: B plays; A is very loud. B does not go on under A's name
        loud();
        now ([this] { side (1); event ("play", 1); });
        until ("B to play", [this] { return host->transportPlaying() && host->transportPlaysOriginal(); });
        now ([this] { side (0); });
        until ("A/B: the question", [this] { return panel().showsQuestion(); });
        until ("A/B: silence", [this] { return silent(); });
        now ([this] { check (win().content().audition == 0 && silent() && panel().showsQuestion(), "A/B: to a very loud A: the question, and the original does not play on under A's name"); (void) panel().keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)); });
        // an edit while it plays (an exchange that is no drag), Undo and Redo among them
        gain (0);
        now ([this] { event ("loop", 1); model->clearOutputReport(); event ("play", 1); });
        until ("the safe edit to play", playing);
        now ([this] { started = model->clipsStarted(); event ("loop", 0); event ("loop", 1); });
        wait (200);
        now ([this] { check (host->transportPlaying() && model->clipsStarted() == started && ! panel().isVisible(), "Repeat switched while it plays: the same sound goes on, no new one starts, nothing is asked"); });
        loud();
        until ("an edit while it plays: the question", [this] { return panel().showsQuestion(); });
        wait (300);
        now ([this] { check (host->transportPlaying() && model->outputReport().over == 0, "an edit while it plays: the last safe sound goes on, and nothing over 0 dBFS went out"); (void) panel().keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)); event ("undo"); });
        wait (600);
        now ([this] { check (host->transportPlaying() && ! panel().isVisible(), "Undo: the safe sound again, no question"); event ("redo"); });
        until ("Redo: the question", [this] { return panel().showsQuestion(); });
        now ([this] { check (model->outputReport().over == 0, "Redo to the very loud edit is asked about"); (void) panel().keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)); event ("undo"); event ("loop", 0); });
        stop();
        // files are written as they are, and never asked about: no sound starts
        loud();
        now ([this] { written.reset(); host->exportAudio (out, "very-loud", { 32, true }, true, [this] (Result<EditorAudioFile> r) { written = std::move (r); }); });
        until ("Export Audio", [this] { return written.has_value(); });
        now ([this] { check (written->ok() && ! panel().isVisible() && silent(), "Export Audio writes the edit as it is, asks nothing and plays nothing"); host->dragFolder = out / "dragged"; host->prepareDragFile(); });
        until ("the file for the drag", [this] { return host->dragFile().has_value(); });
        now ([this] { check (! panel().isVisible() && silent(), "the file dragged out: the same"); });
    }

    // ---- a control dragged while it plays
    void dragging()
    {
        gain (0);
        now ([this] { model->clearOutputReport(); event ("loop", 1); event ("play", 1); });
        until ("the safe edit to play", [this] { return host->transportPlaying(); });
        now ([this] { depth = host->document().controller().session().undoDepth(); event ("value-drag", 1); });
        for (int i = 1; i <= 12; ++i) { now ([this, i] { event ("gain", 0, 0, std::to_string (i * 3.01)); }); wait (60); }
        wait (400);
        now ([this]
        {
            check (host->soundGate().holding() && ! panel().isVisible() && host->transportPlaying(), "dragged far up: no question on the way, and the sound goes on");
            event ("value-drag", 0);
        });
        until ("let go: the question", [this] { return panel().showsQuestion(); });
        now ([this]
        {
            check (host->transportPlaying() && host->document().controller().session().undoDepth() == depth + 1, "let go: asked once, the last safe sound still plays, and the drag is one step");
            (void) panel().keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
            // up and down again: nothing to ask
            event ("undo");
            event ("value-drag", 1);
        });
        for (const double g : { 5.0, 25.0, 36.0, 20.0, 2.0, -1.0 }) { now ([this, g] { event ("gain", 0, 0, std::to_string (g)); }); wait (150); }
        wait (400);
        now ([this] { event ("value-drag", 0); });
        wait (500);
        now ([this] { check (! panel().isVisible() && ! host->soundGate().holding() && host->transportPlaying(), "dragged up and down again: no question"); event ("loop", 0); });
        stop();
    }

    // ---- Turn Down to Fit
    void fit()
    {
        loud();
        measured ("a very loud edit");
        now ([this] { depth = host->document().controller().session().undoDepth(); was = host->document().controller().recipe(); });
        pressPlay();
        until ("the question", [this] { return panel().showsQuestion(); });
        pressChoice (Choice::fit, "Turn Down to Fit");
        measured ("the edit turned down");
        now ([this]
        {
            auto& s = host->document().controller().session();
            check (std::abs (dB() + 0.1) < 1e-9 && text() == "Peak \xe2\x88\x92" "0.1 dBFS", "Turn Down to Fit: " + text());
            check (s.undoDepth() == depth + 1 && win().content().history.back().title == "Turn down to fit" && silent(), "one step in the history; it starts nothing by itself");
            snapshot ("turned-down");
            event ("undo");
            check (host->document().controller().recipe() == was && s.undoDepth() == depth, "one Undo takes it back");
            event ("gain", 0, 0, "0");
        });
        measured ("the edit at 0 dB");
        now ([this]
        {
            // Normalise and the lowest Gain are refused in the library's tests: with this renderer's stages neither can be over full scale at the same time
            const auto r = host->document().controller().recipe();
            win().onTurnDown();
            check (host->document().controller().recipe() == r && win().shownRefusal().find ("Not turned down") == 0 && win().shownRefusal().find ("Nothing was changed") != std::string::npos, "asked for when nothing is over: refused with the reason: " + win().shownRefusal());
            snapshot ("refused");
        });
    }

    // ---- the filter's controls
    void filter()
    {
        measured ("the edit at 0 dB");
        now ([this]
        {
            int filters = 0, shapers = 0;
            juce::PopupMenu menu = W::addEffectMenu();
            for (juce::PopupMenu::MenuItemIterator i (menu); i.next();)
            {
                filters += i.getItem().text.startsWith ("Filter") && i.getItem().isEnabled;
                shapers += i.getItem().text.containsIgnoreCase ("shaper") && i.getItem().isEnabled;
            }
            check (filters == 1 && shapers == (editor::shaperHasControls ? 1 : 0), "+ Add offers the filter, and the transient shaper when it has its controls");
            before = dB();
            event ("effect-add", 0, 0, "Filter");
            const auto& fx = win().content().effects;
            check (fx.size() == 1 && fx[0].name == "Filter" && fx[0].state == editor::gui::StageState::bypassed && fx[0].editable, "a new filter is added switched off");
            win().openParameters ("fx0");
        });
        measured ("the edit with a filter that is off");
        now ([this]
        {
            check (std::abs (dB() - before) < 1e-12, "and changes nothing");
            auto& b = win().parameterBody();
            for (const auto* id : { "filter-shape", "filter-12", "filter-24", "filter-cutoff", "filter-resonance" })
                check (b.cell (id) != nullptr && b.getLocalBounds().toFloat().contains (b.cell (id)->bounds), std::string ("the control ") + id + " is there, inside its body");
            snapshot ("filter-new");
        });
        press ("the filter's switch", [this] { return &win(); }, [this] { return win().effectBounds (0).getCentre().withX (win().effectBounds (0).getRight() - 40); });
        now ([this] { check (win().content().effects[0].state == editor::gui::StageState::on && juce::ModalComponentManager::getInstance()->getNumModalComponents() == 0, "its switch turns it on, without a question"); });
        press ("24 dB", [this] { return &win().parameterBody(); }, [this] { return win().parameterBody().cell ("filter-24")->bounds.getCentre(); });
        now ([this]
        {
            auto& b = win().parameterBody();
            check (now12() == 24, "24 dB is set");
            check (b.typeInto ("filter-cutoff", "1.5 kHz") && value().cutoffHz == 1500, "a cut-off is typed");
            const bool typed = b.typeInto ("filter-cutoff", "40 kHz");
            check (typed && value().cutoffHz == 1500 && win().shownRefusal().find ("20 Hz to") != std::string::npos, "one outside the range is refused with the range: " + win().shownRefusal());
            check (b.typeInto ("filter-shape", "Notch") && b.cell ("filter-24")->text == "4-pole", "for a notch the two steps are called 2-pole and 4-pole");
            check (b.typeInto ("filter-shape", "Low-pass") && b.typeInto ("filter-cutoff", "420"), "low-pass at 420 Hz");
            depth = host->document().controller().session().undoDepth();
            // the resonance dragged: every value is set, and it is one step
            const auto from = b.cell ("filter-resonance")->bounds.getCentre();
            b.mouseDown (mouse (b, from, from, false));
            for (int i = 1; i <= 13; ++i) b.mouseDrag (mouse (b, from.translated (0, (float) -5 * i), from, true));
            b.mouseUp (mouse (b, from.translated (0, -65), from, true));
            check (std::abs (value().resonance - 0.65) < 1e-9 && host->document().controller().session().undoDepth() == depth + 1, "the resonance dragged to 65 %, one Undo step");
            // by keys
            b.focusGained (juce::Component::focusChangedByTabKey);
            int steps10 = 0;
            for (; steps10 < 10 && b.keyCellForTests() != "filter-cutoff"; ++steps10) (void) b.keyPressed (juce::KeyPress (juce::KeyPress::tabKey));
            check (b.keyCellForTests() == "filter-cutoff", "Tab goes to the cut-off");
            const double cut = value().cutoffHz;
            (void) b.keyPressed (juce::KeyPress (juce::KeyPress::upKey));
            check (value().cutoffHz > cut, "the up arrow raises it");
            event ("undo");
            check (value().cutoffHz == cut, "as one step");
            check (! b.keyPressed (juce::KeyPress ('a')), "letters stay notes");
        });
        measured ("the filtered edit");
        now ([this] { snapshot ("normal"); sizes ("normal"); });
        // resonance can make it very loud: the same question
        now ([this] { event ("gain", 0, 0, "0"); event ("filter", 0, 0, "lowpass 60 1 24"); event ("gain", 0, 0, "14"); started = model->clipsStarted(); });
        measured ("full resonance");
        now ([this] { resonant = dB() > 6; std::printf ("      full resonance at 60 Hz, +14 dB: %.1f dBFS\n", dB()); event ("play", 1); });
        until ("the filter's own loudness: the question", [this] { return ! resonant || panel().showsQuestion(); });
        now ([this] { check (resonant && silent(), "a filter that makes the edit very loud is asked about like any other"); if (panel().showsQuestion()) (void) panel().keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)); });
        stop();
    }
    recipe::FilterParams value() { return std::get<recipe::FilterParams> (host->document().controller().recipe().effects[0].params); }
    int now12() { return (int) value().slopeDbOct; }
    /** Every line and button inside the window, no text cut, at the three sizes of the drawings. */
    void sizes (const std::string& state, const std::string& body = "fx0", bool lines = true)
    {
        const auto kept = host->getBounds();
        for (const auto& [w, h, scale, name] : { std::tuple { W::dockedMinimumWidth, W::dockedMinimumHeight, 1.0f, "smallest-1220x748" }, std::tuple { 1680, 1014, 1.0f, "full-1680x1014" }, std::tuple { 1460, 882, 1.15f, "115-percent" } })
        {
            win().setSize (w, h);
            win().openParameters (body);
            bool ok = win().waveform().getHeight() >= 60 && win().getLocalBounds().contains (win().peakLine().getBounds()) && win().getLocalBounds().contains (win().outputLine().getBounds())
                      && ! win().peakLine().getBounds().intersects (win().transportView().getBounds()) && ! win().outputLine().getBounds().intersects (win().keyboardView().getBounds());
            const auto peak = win().peakLine().line(), output = win().outputLine().line();
            using L = editor::LoudLine;
            if (lines) for (const auto& l : { L { L::Look::warning, "Over by 28.9 dB", "Details" }, L { L::Look::warning, "Over by under 0.1 dB" }, L { L::Look::quiet, "Peak: measuring\xe2\x80\xa6" }, L { L::Look::plain, "Peak \xe2\x88\x92" "120.4 dBFS", {}, "Original" } })
            { win().peakLine().setLine (l); ok = ok && win().peakLine().fits(); }
            if (lines) for (const auto& l : { L { L::Look::warning, "Output over 0 dBFS", "Clear" }, L { L::Look::quiet, "Output: nothing played yet" }, L { L::Look::quiet, "Output not known", "Clear" } })
            { win().outputLine().setLine (l); ok = ok && win().outputLine().fits(); }
            win().peakLine().setLine (peak);
            win().outputLine().setLine (output);
            for (const auto& c : win().parameterBody().cells())
                if (c.id.rfind ("shaper-", 0) == 0 && c.format)      // the longest values too, not cut
                    for (const double v : { c.id == "shaper-speed" ? 100.0 : 12.0, c.id == "shaper-speed" ? 50.0 : -12.0, c.id == "shaper-speed" ? 88.0 : -10.8 })
                    {
                        const float has = c.bounds.getWidth() - editor::gui::ParameterBody::bigValueSides, needs = editor::gui::measureText (c.format (v), 21, editor::gui::Weight::bold);
                        ok = ok && needs <= has;
                        if (needs > has) std::printf ("      cut at %s: %s needs %.1f px and has %.1f\n", name, c.format (v).c_str(), needs, has);
                    }
            for (const auto& c : win().parameterBody().cells()) ok = ok && win().parameterBody().getLocalBounds().toFloat().contains (c.bounds);
            check (ok, (lines ? "every state of both lines fits, and covers nothing: " : state + ": the lines and the open effect fit, and cover nothing: ") + name + ", waveform " + std::to_string (win().waveform().getHeight()) + " px high");
            const auto img = win().createComponentSnapshot (win().getLocalBounds(), true, scale);
            juce::File f (juce::String::fromUTF8 (pathToUtf8 (out / (state + "--" + name + ".png")).c_str()));
            f.deleteFile();
            juce::FileOutputStream s (f);
            if (s.openedOk()) juce::PNGImageFormat().writeImageToStream (img, s);
        }
        host->setBounds (kept);
        host->resized();
    }

    // ---- D-77 (Review 14, ruling 2): the transient shaper's controls, in the app as a person uses them
    using Shape = recipe::TransientParams;
    const recipe::Recipe& edit() { return host->document().controller().recipe(); }
    std::size_t undoDepth() { return host->document().controller().session().undoDepth(); }
    Shape shape (std::size_t i = 0) { return std::get<Shape> (edit().effects[i].params); }
    /** The edit as it is now, rendered here, as the 32-bit floats a file and the device get. */
    std::vector<std::vector<float>> made()
    {
        std::vector<std::vector<float>> x;
        const auto a = render::renderAudio (*host->document().pcm(), edit());
        check (a.ok(), "(the edit renders)");
        if (a) for (const auto& c : a->channels) x.emplace_back (c.begin(), c.end());
        return x;
    }
    static bool sameBits (const std::vector<float>& a, const std::vector<float>& b) { return a.size() == b.size() && std::memcmp (a.data(), b.data(), a.size() * sizeof (float)) == 0; }
    static bool sameBits (const std::vector<std::vector<float>>& a, const std::vector<std::vector<float>>& b)
    { bool ok = ! a.empty() && a.size() == b.size(); for (std::size_t c = 0; ok && c < a.size(); ++c) ok = sameBits (a[c], b[c]); return ok; }
    /** Play once from the start to the end, and keep what the device got. */
    void playOnce (const std::string& what)
    {
        now ([this] { event ("loop", 0); renders = host->auditionRenders(); tap.used = 0; tap.on = true; });
        pressPlay();
        until (what + " to play to its end", [this] { return host->auditionRenders() > renders && host->clipFinished(); });
        now ([this] { blocksAt = tap.blocks; });
        until ("the device's next blocks", [this] { return tap.blocks > blocksAt + 2; });
        now ([this] { tap.on = false; blocksAt = tap.blocks; });
        until ("the device's next block", [this] { return tap.blocks > blocksAt; });
    }
    /** The device got these samples, one after the other, bit for bit. The engine's own short fades at the first and last 10 ms are left out, as in the width self-test. */
    bool deviceGot (const std::vector<std::vector<float>>& x)
    {
        const std::size_t n = tap.used / 2, frames = x.empty() ? 0 : x[0].size();
        if (frames < 2000) return false;
        for (std::size_t at = 0; at + frames <= n; ++at)
        {
            std::size_t i = 441;
            while (i + 441 < frames && tap.data[(at + i) * 2] == x[0][i] && tap.data[(at + i) * 2 + 1] == x[x.size() > 1 ? 1 : 0][i]) ++i;
            if (i + 441 >= frames) return true;
        }
        return false;
    }
    void reaches (const std::string& id)
    {
        press ("the box " + id, [this] { return &win().parameterBody(); }, [this, id] { return win().parameterBody().cell (id)->bounds.getCentre(); }, true);
        now ([this, id] { check (win().parameterBody().typing() == id, "a click on " + id + " opens it for typing"); (void) win().parameterBody().typeInto (id, text (id)); });
    }
    std::string text (const std::string& id) { const auto* c = win().parameterBody().cell (id); return c != nullptr ? c->format (c->value) : std::string(); }
    juce::Point<float> switchOf (int i) { return win().effectBounds (i).getCentre().withX (win().effectBounds (i).getRight() - 40); }
    void shaper()
    {
        if (! editor::shaperHasControls) { now ([] { std::printf ("      the transient shaper has no controls in this build: its part is not run\n"); }); return; }
        open();
        measured ("a new edit");
        now ([this]
        {
            model->setVolume (1.0f);
            model->clearOutputReport();
            before = dB();
            plain = made();
            event ("effect-add", 0, 0, "Transient shaper");
            const auto& fx = win().content().effects;
            check (fx.size() == 1 && fx[0].name == "Transient shaper" && fx[0].state == editor::gui::StageState::on && fx[0].editable && fx[0].withoutControls.empty() && fx[0].detail == "Attack 0.0 \xc2\xb7 sustain 0.0 dB", "a new shaper is on, at 0 and 0 dB: " + (fx.empty() ? "" : fx[0].detail));
            check (shape() == Shape { 0, 0, 0.5 } && sameBits (made(), plain), "it changes no bit of the sound");
            win().openParameters ("fx0");
        });
        measured ("the edit with a shaper at 0 dB");
        now ([this]
        {
            check (dB() == before, "nor its peak");
            auto& b = win().parameterBody();
            for (const auto* id : { "shaper-attack", "shaper-sustain", "shaper-speed", "shaper-neutral" })
                check (b.cell (id) != nullptr && b.getLocalBounds().toFloat().contains (b.cell (id)->bounds), std::string ("the control ") + id + " is there, inside its body");
            check (text ("shaper-attack") == "0.0 dB" && text ("shaper-sustain") == "0.0 dB" && text ("shaper-speed") == "50 %", "they say 0.0 dB, 0.0 dB, 50 %");
            check (win().content().history.back().title == "Add shaper", "the history says Add shaper, as drawn");
            check (b.cell ("shaper-speed")->tooltip.find ("below 30 Hz") != std::string::npos, "the limit for very low notes is in the tooltip: " + b.cell ("shaper-speed")->tooltip);
            snapshot ("shaper-new");
            sizes ("shaper-new", "fx0", false);
        });
        playOnce ("the edit with a shaper at 0 dB");
        now ([this] { check (deviceGot (plain), "at 0 dB the device gets the sound without a shaper, bit for bit"); });
        for (const auto* id : { "shaper-attack", "shaper-sustain", "shaper-speed" }) reaches (id);

        // typed, and refused outside the range
        gain (-16);
        now ([this]
        {
            auto& b = win().parameterBody();
            check (b.typeInto ("shaper-attack", "6.5") && b.typeInto ("shaper-sustain", "-3 dB") && b.typeInto ("shaper-speed", "35 %") && shape() == Shape { 6.5, -3, 0.35 }, "typed: attack 6.5 dB, sustain -3 dB, speed 35 %");
            check (b.cell ("shaper-neutral") == nullptr, "\"unchanged\" is gone");
            const auto r = edit();
            for (const auto& [id, bad] : { std::pair { "shaper-attack", "12.1" }, std::pair { "shaper-sustain", "-13" }, std::pair { "shaper-speed", "101" }, std::pair { "shaper-attack", "loud" } })
            {
                (void) b.typeInto (id, bad);
                check (edit() == r && ! win().shownRefusal().empty(), std::string (id) + " " + bad + " is refused and changes nothing: " + win().shownRefusal());
            }
        });

        // what is played is what is exported
        playOnce ("the shaped edit");
        now ([this] { shaped = made(); check (deviceGot (shaped) && ! deviceGot (plain) && ! sameBits (shaped, plain), "the device gets the shaped edit, bit for bit"); written.reset(); fs::create_directories (out / "shaper"); host->exportAudio (out / "shaper", "shaped", { 32, true }, true, [this] (Result<EditorAudioFile> r) { written = std::move (r); }); });
        until ("Export Audio", [this] { return written.has_value(); });
        now ([this]
        {
            check (written->ok(), "Export Audio" + (written->ok() ? std::string() : ": " + written->error().message));
            auto reader = audio::PcmReader::open (out / "shaper" / "shaped.wav");
            const auto file = reader ? render::readAll (**reader) : Result<render::SourcePcm> (reader.error());
            check (file.ok() && sameBits (file->channels, shaped) && deviceGot (file->channels), "the exported 32-bit file has the very samples that were played");
            host->dragFolder = out / "shaper" / "dragged";
            host->prepareDragFile();
        });
        until ("the file for the drag", [this] { return host->dragFile().has_value(); });
        now ([this] { check (host->dragFile().has_value() && fs::exists (*host->dragFile()), "and there is a file to drag out"); });

        // heard while it changes: each box dragged with the mouse, one step each
        now ([this] { event ("loop", 1); model->clearOutputReport(); });
        pressPlay();
        until ("the shaped edit to play", [this] { return host->transportPlaying() && ! host->transportPlaysOriginal(); });
        for (const auto* name : { "shaper-attack", "shaper-sustain", "shaper-speed" })
        {
            const std::string id = name;
            now ([this, id] { depth = undoDepth(); was = edit(); renders = host->auditionRenders(); auto& b = win().parameterBody(); from = b.cell (id)->bounds.getCentre(); b.mouseDown (mouse (b, from, from, false)); });
            for (int i = 1; i <= 10; ++i) { now ([this, i] { auto& b = win().parameterBody(); b.mouseDrag (mouse (b, from.translated (0, (float) -3 * i), from, true)); }); wait (40); }
            until (id + " to be heard while the mouse is down", [this] { return host->auditionRenders() > renders; });
            now ([this, id]
            {
                check (host->transportPlaying() && ! panel().isVisible(), id + ": heard while the mouse is still down, without a stop");
                auto& b = win().parameterBody();
                b.mouseUp (mouse (b, from.translated (0, -30), from, true));
                check (! (edit() == was) && undoDepth() == depth + 1, id + ": the whole drag is one step, now " + text (id));
                const auto after = edit();
                event ("undo");
                check (edit() == was && undoDepth() == depth, id + ": one Undo takes it back");
                event ("redo");
                check (edit() == after && ! panel().isVisible(), id + ": Redo sets it again, without a question");
                event ("undo");
            });
        }
        now ([this] { check (shape() == Shape { 6.5, -3, 0.35 }, "after three drags and three Undos it is as it was"); side (1); });
        until ("B to play", [this] { return host->transportPlaying() && host->transportPlaysOriginal(); });
        now ([this] { side (0); });
        until ("A to play again", [this] { return host->transportPlaying() && ! host->transportPlaysOriginal(); });
        now ([this] { check (! panel().isVisible() && model->outputReport().over == 0, "A/B while it plays: B is the original, A the shaped edit, and nothing went over 0 dBFS"); renders = host->auditionRenders(); });
        press ("the shaper's switch", [this] { return &win(); }, [this] { return switchOf (0); }, true);
        until ("the edit without the shaper", [this] { return host->auditionRenders() > renders; });
        now ([this]
        {
            auto bare = edit();
            bare.effects.clear();
            const auto a = render::renderAudio (*host->document().pcm(), bare);
            std::vector<std::vector<float>> x;
            if (a) for (const auto& c : a->channels) x.emplace_back (c.begin(), c.end());
            check (edit().effects[0].bypass && host->transportPlaying() && juce::ModalComponentManager::getInstance()->getNumModalComponents() == 0 && sameBits (made(), x), "switched off while it plays: no question, and the sound without a shaper, bit for bit");
            renders = host->auditionRenders();
        });
        press ("the shaper's switch again", [this] { return &win(); }, [this] { return switchOf (0); }, true);
        until ("the edit with the shaper", [this] { return host->auditionRenders() > renders; });
        now ([this] { check (edit() == was && sameBits (made(), shaped), "and on again: the same edit and the same sound"); event ("loop", 0); });
        stop();

        // by keys
        now ([this]
        {
            auto& b = win().parameterBody();
            using K = juce::KeyPress;
            win().openParameters ("fx0");
            b.focusGained (juce::Component::focusChangedByTabKey);
            for (int i = 0; i < 6 && b.keyCellForTests() != "shaper-attack"; ++i) (void) b.keyPressed (K (K::tabKey));
            std::string order = b.keyCellForTests();
            for (int i = 0; i < 2; ++i) { (void) b.keyPressed (K (K::tabKey)); order += " " + b.keyCellForTests(); }
            check (order == "shaper-attack shaper-sustain shaper-speed", "Tab goes through " + order);
            const K up (K::upKey), down (K::downKey), far (K::upKey, juce::ModifierKeys::shiftModifier, 0);
            depth = undoDepth();
            (void) b.keyPressed (down);
            check (std::abs (*shape().speed - 0.34) < 1e-9 && undoDepth() == depth + 1, "the down arrow: speed 1 % less, one step");
            (void) b.keyPressed (K (K::tabKey, juce::ModifierKeys::shiftModifier, 0));
            (void) b.keyPressed (up);
            check (std::abs (shape().sustainDb + 2.9) < 1e-9, "Shift Tab back; the up arrow: sustain 0.1 dB more");
            (void) b.keyPressed (far);
            check (std::abs (shape().sustainDb + 1.9) < 1e-9, "with Shift 1 dB more");
            (void) b.keyPressed (K (K::returnKey));
            check (b.typing() == "shaper-sustain", "Return types into it");
            (void) b.typeInto ("shaper-sustain", "-3");
            check (shape().sustainDb == -3 && ! b.keyPressed (K ('a')), "and letters stay notes");
        });

        // very loud by the shaper alone: the question, on Play and when a drag is let go; Turn Down to Fit
        now ([this] { auto& b = win().parameterBody(); (void) b.typeInto ("shaper-attack", "0"); (void) b.typeInto ("shaper-sustain", "0"); (void) b.typeInto ("shaper-speed", "50"); event ("gain", 0, 0, "0"); });
        measured ("the edit at 0 dB");
        now ([this] { event ("gain", 0, 0, std::to_string (std::round ((3 - dB()) * 10) / 10)); });
        measured ("the edit at +3 dBFS");
        now ([this] { check (std::abs (dB() - 3) < 0.1, "(the edit is 3 dB over)"); event ("loop", 1); });
        pressPlay();
        until ("it to play, without a question", [this] { return host->transportPlaying(); });
        now ([this] { started = model->clipsStarted(); depth = undoDepth(); auto& b = win().parameterBody(); from = b.cell ("shaper-attack")->bounds.getCentre(); b.mouseDown (mouse (b, from, from, false)); });
        for (int i = 1; i <= 12; ++i) { now ([this, i] { auto& b = win().parameterBody(); b.mouseDrag (mouse (b, from.translated (0, (float) -10 * i), from, true)); }); wait (60); }
        wait (500);
        now ([this] { check (shape().attackDb == 12 && host->soundGate().holding() && ! panel().isVisible() && host->transportPlaying(), "attack dragged to +12 dB, far over: no question on the way, and the last safe sound goes on"); auto& b = win().parameterBody(); b.mouseUp (mouse (b, from.translated (0, -120), from, true)); });
        until ("let go: the question", [this] { return panel().showsQuestion(); });
        now ([this] { check (host->transportPlaying() && undoDepth() == depth + 1, "let go: the question, the safe sound goes on, one step"); (void) panel().keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)); event ("loop", 0); });
        stop();
        measured ("attack +12 dB");
        now ([this] { started = model->clipsStarted(); std::printf ("      +3 dBFS, then attack +12 dB: %.1f dBFS\n", dB()); });
        pressPlay();
        until ("the shaper's own loudness: the question", [this] { return panel().showsQuestion(); });
        wait (150);
        now ([this] { check (dB() > 6 && silent() && model->clipsStarted() == started, "a shaper that makes the edit very loud is asked about like any other, and nothing sounds until the answer"); depth = undoDepth(); was = edit(); });
        pressChoice (Choice::fit, "Turn Down to Fit");
        measured ("the edit turned down");
        now ([this]
        {
            auto same = edit();
            same.level = was.level;
            check (std::abs (dB() + 0.1) < 1e-9 && undoDepth() == depth + 1 && same == was && silent(), "Turn Down to Fit: " + this->text() + ", by Gain alone, one step");
            event ("undo");
            check (edit() == was, "one Undo takes it back");
        });

        // every state of the drawings, with the filter and the shaper of the drawings
        states();

        // saved, opened again
        now ([this]
        {
            auto r = host->document().controller().recipe();
            r.effects.resize (1);
            r.effects[0] = { "0c6270f9-3f9b-5ced-8d6d-18f970136a4b", false, "tg.transient/1", std::nullopt, Shape { 0, 0, 0.5 } };
            r.level.gainDb = -16;
            const auto made_ = editor::RecipeStore (model->database()).create (sample, "Shaped", r);
            check (made_.ok(), "(an edited sample with a shaper)");
            shapedId = made_ ? made_->id : 0;
        });
        now ([this] { host.reset(); EditorHost::openAsync (*model, sample, [this] (std::unique_ptr<EditorHost> h, std::string why) { if (! h) check (false, "the edited sample opens: " + why); host = std::move (h); }, shapedId); });
        until ("the edited sample", [this] { return host != nullptr && host->document().virtualSample(); });
        now ([this]
        {
            win().openParameters ("fx0");
            auto& b = win().parameterBody();
            check (b.typeInto ("shaper-attack", "6.5") && b.typeInto ("shaper-sustain", "-3") && b.typeInto ("shaper-speed", "35") && host->unsaved(), "changed, and unsaved");
            check (sameBits (made(), shaped), "the same settings, the same sound as before");
            const auto why = host->saveNow();
            check (! why.has_value() && ! host->unsaved(), "saved" + (why ? ": " + *why : std::string()));
            was = edit();
            host.reset();
            EditorHost::openAsync (*model, sample, [this] (std::unique_ptr<EditorHost> h, std::string e) { if (! h) check (false, "it opens again: " + e); host = std::move (h); }, shapedId);
        });
        until ("the edited sample, opened again", [this] { return host != nullptr && host->document().virtualSample(); });
        now ([this]
        {
            check (edit() == was && shape() == Shape { 6.5, -3, 0.35 } && ! host->unsaved() && sameBits (made(), shaped), "opened again: the same settings and the same sound, bit for bit");
            win().openParameters ("fx0");
            check (text ("shaper-attack") == "+6.5 dB" && text ("shaper-speed") == "35 %", "and its boxes say so: " + text ("shaper-attack") + ", " + text ("shaper-speed"));
        });
        playOnce ("the saved edit");
        now ([this] { check (deviceGot (shaped), "and played it is the same at the device"); });
    }
    /** A picture of each state of docs/design/d73-processing, at the three sizes of the drawings. */
    void states()
    {
        const auto set = [this] (double gainDb, double attack)
        {
            now ([this, gainDb, attack] { event ("transient", 0, 1, std::to_string (attack) + " -3 0.5"); event ("gain", 0, 0, std::to_string (gainDb)); });
        };
        now ([this]
        {
            while (! edit().effects.empty() && host->document().controller().session().canUndo()) event ("undo");
            event ("gain", 0, 0, "0");
            event ("effect-add", 0, 0, "Filter");
            event ("filter", 0, 0, "lowpass 420 0.65 24");
            event ("effect", 1, 0);
            event ("effect-add", 0, 0, "Transient shaper");
            const auto& fx = win().content().effects;
            check (fx.size() == 2 && fx[0].name == "Filter" && fx[1].name == "Transient shaper", "a filter and a shaper, as in the drawings");
        });
        set (0, 2);
        measured ("the normal state");
        now ([this] { check (win().content().effects[1].detail == "Attack +2.0 \xc2\xb7 sustain \xe2\x88\x92" "3.0 dB", "the row says " + win().content().effects[1].detail); sizes ("both-normal", "fx0", false); side (1); });
        measured ("the original");
        now ([this] { sizes ("both-original", "fx1", false); side (0); event ("gain", 0, 0, "0.1"); check (text() == "Peak: measuring\xe2\x80\xa6", "measuring"); sizes ("both-pending", "fx1", false); event ("undo"); });
        measured ("the normal state again");
        now ([this] { peakBefore = dB(); });
        now ([this] { event ("gain", 0, 0, std::to_string (3 - peakBefore)); });
        measured ("a little over");
        pressLine ("Details", [this] { return &win().peakLine(); });
        now ([this] { check (panel().showsDetails(), "Details"); sizes ("both-over", "fx1", false); (void) panel().keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)); });
        set (0, 2);
        measured ("a safe edit");
        now ([this] { win().onTurnDown(); check (! win().shownRefusal().empty(), "refused: " + win().shownRefusal()); sizes ("both-refused", "fx1", false); });
        now ([this] { event ("gain", 0, 0, std::to_string (14.2 - peakBefore)); started = model->clipsStarted(); });
        measured ("a very loud edit");
        pressPlay();
        until ("the question", [this] { return panel().showsQuestion(); });
        now ([this]
        {
            sizes ("both-question", "fx1", false);
            for (const auto c : { Choice::cancel, Choice::playAnyway, Choice::fit }) check (win().getLocalBounds().contains (panel().buttonBounds (c)), "its button is inside the window");
        });
        pressChoice (Choice::fit, "Turn Down to Fit");
        measured ("the edit turned down");
        now ([this] { check (std::abs (dB() + 0.1) < 1e-9, "turned down: " + text()); sizes ("both-turned-down", "fx1", false); model->clearOutputReport(); event ("gain", 0, 0, std::to_string (5 - peakBefore)); });
        measured ("5 dB over");
        pressPlay();
        until ("the Output line", [this] { return win().outputLine().line().button == "Clear"; });
        now ([this] { check (! panel().isVisible(), "5 dB over: played without a question, and the Output line says it"); });
        stop();
        now ([this] { sizes ("both-output-over", "fx0", false); model->clearOutputReport(); });
    }

    // ---- the lists: an edited sample that is very loud, played from a collection
    void lists()
    {
        now ([this]
        {
            auto r = host->document().controller().recipe();
            r.effects.clear();
            auto loudOne = r, safeOne = r;
            loudOne.level.gainDb = 40;
            safeOne.level.gainDb = -3;
            host.reset();
            editor::RecipeStore store (model->database());
            const auto a = store.create (sample, "Very loud edit", loudOne), b = store.create (sample, "Safe edit", safeOne);
            const auto node = model->createNode (std::nullopt, virt::NodeKind::collection);
            check (a.ok() && b.ok() && node.has_value(), "(a collection with two edited samples)");
            if (! a || ! b || ! node) return;
            loudId = a->id;
            safeId = b->id;
            check (model->addVirtualSamples (*node, { loudId, safeId }), "(both are in it)");
            main = std::make_unique<MainComponent> (*model);
            frame = std::make_unique<juce::DocumentWindow> ("SONIC-VAULT", juce::LookAndFeel::getDefaultLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId), juce::DocumentWindow::allButtons);
            frame->setUsingNativeTitleBar (true);
            frame->setContentNonOwned (main.get(), false);
            const auto d = selftest::usableDisplay();
            frame->setBounds (d.withTrimmedTop (selftest::titleBar + 1).withSizeKeepingCentre (std::min (1500, d.getWidth()), std::min (900, d.getHeight() - selftest::titleBar - 1)));
            frame->setVisible (true);
            Source s;
            s.kind = SourceKind::collection;
            s.nodeId = *node;
            s.label = "Loudness";
            model->setSource (s);
            model->select (rowOf (safeId), true);
        });
        until ("the safe edit to play from the list", [this] { return model->playing() && model->playingClipId() == -safeId; });
        now ([this] { started = model->clipsStarted(); model->select (rowOf (loudId), true); });
        until ("the lists' question", [this] { return main->loudPanel().showsQuestion(); });
        until ("silence", [this] { return ! model->playing(); });
        now ([this]
        {
            auto& p = main->loudPanel();
            check (model->clipsStarted() == started, "from a list: asked about, and nothing sounds until the answer");
            check (p.buttonBounds (Choice::fit).isEmpty() && main->getLocalBounds().contains (p.buttonBounds (Choice::playAnyway)), "there is no edit open to turn down, so that button is not offered");
            snapshotOf (*main, "question-lists");
        });
        press ("Cancel in the lists' question", [this] { return &main->loudPanel(); }, [this] { return main->loudPanel().buttonBounds (Choice::cancel).toFloat().getCentre(); });
        wait (200);
        now ([this] { check (! model->playing() && ! main->loudPanel().isVisible(), "Cancel: nothing plays"); model->togglePlay(); });
        until ("the question again", [this] { return main->loudPanel().showsQuestion(); });
        press ("Play Anyway in the lists' question", [this] { return &main->loudPanel(); }, [this] { return main->loudPanel().buttonBounds (Choice::playAnyway).toFloat().getCentre(); });
        until ("it to play", [this] { return model->playing() && model->playingClipId() == -loudId; });
        // Play in order goes on after a Cancel
        now ([this] { check (true, "Play Anyway plays it"); model->stop(); order = std::make_unique<OrderPlayer> (*model); editor::RecipeStore store (model->database());
                      auto v = store.virtualSample (loudId); auto r = store.recipe (v ? v->recipeId : 0); if (r) { r->level.gainDb = 41; (void) store.save (loudId, *r, "louder"); } model->select (rowOf (loudId), false); order->start(); });
        until ("Play in order: the question", [this] { return main->loudPanel().showsQuestion(); });
        now ([this] { (void) main->loudPanel().keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)); });
        until ("Play in order: the next one, or its end", [this] { return (model->playing() && model->playingClipId() == -safeId) || ! order->active(); });
        now ([this] { check (rowOf (safeId) < rowOf (loudId) || model->playingClipId() == -safeId, "Play in order: after Cancel it goes on with the next row"); order->stop(); order.reset(); model->stop(); });
    }

    // ---- original files that are very loud (D-77; Review 14, ruling 1): every list, every way of starting, before anything is heard
    static void writeWave (const fs::path& f, const std::vector<float>& mono, bool isFloat)
    {
        juce::MemoryOutputStream d;
        const int bytes = isFloat ? 4 : 2, rate = 44100;
        const int data = (int) mono.size() * bytes;
        d.write ("RIFF", 4); d.writeInt (36 + data); d.write ("WAVEfmt ", 8); d.writeInt (16); d.writeShort ((short) (isFloat ? 3 : 1)); d.writeShort (1); d.writeInt (rate); d.writeInt (rate * bytes);
        d.writeShort ((short) bytes); d.writeShort ((short) (8 * bytes)); d.write ("data", 4); d.writeInt (data);
        for (const float v : mono) if (isFloat) d.writeFloat (v); else d.writeShort ((short) std::lround (32767.0f * juce::jlimit (-1.0f, 1.0f, v)));
        juce::File file (juce::String::fromUTF8 (pathToUtf8 (f).c_str()));
        (void) file.replaceWithData (d.getData(), d.getDataSize());
    }
    static std::vector<float> wave (double seconds, float level, float last)      // level from the start, `last` in the last tenth of a second
    {
        std::vector<float> v ((std::size_t) (seconds * 44100));
        for (std::size_t i = 0; i < v.size(); ++i) v[i] = (i + 4410 > v.size() ? last : level) * (float) std::sin (2 * 3.141592653589793 * 220 * (double) i / 44100);
        return v;
    }
    int rowNamed (const std::string& name) { for (int i = 0; i < (int) model->resultCount(); ++i) if (const auto* r = model->row (i); r != nullptr && r->filename == name) return i; return -1; }
    std::int64_t idOf (const std::string& name) { auto st = model->database().prepare ("SELECT id FROM sample_files WHERE filename = ?1"); st.bind (1, name); return st.step() ? st.int64 (0) : 0; }
    editor::gui::LoudPanel& asked() { return main->loudPanel(); }
    void answer (int key) { (void) asked().keyPressed (juce::KeyPress (key)); }
    void playAnyway() { answer (juce::KeyPress::rightKey); answer (juce::KeyPress::returnKey); }
    void pick (const std::string& name) { model->stop(); if (const int i = rowNamed (name); i >= 0) model->select (i, false); }
    /** One way of starting a very loud original: asked about, nothing heard, not a sample over full scale; then Cancel. */
    void originalWay (const std::string& what, std::function<void()> before, std::function<void()> start)
    {
        now ([this, before] { model->stop(); if (before) before(); });
        until ("silence", [this] { return ! model->playing(); });
        now ([this, start] { model->clearOutputReport(); started = model->clipsStarted(); start(); });
        until (what + ": the question", [this] { return asked().showsQuestion(); });
        wait (150);
        now ([this, what]
        {
            check (asked().showsQuestion() && ! model->playing() && model->clipsStarted() == started && model->outputReport().over == 0, what + ": asked about, and nothing sounds until the answer");
            check (asked().wording().contains ("This is the original") && asked().buttonBounds (Choice::fit).isEmpty(), what + ": it says that it is the original, and offers no change of it");
            if (asked().showsQuestion()) answer (juce::KeyPress::escapeKey);
            model->stop();
        });
        until ("silence", [this] { return ! model->playing(); });
    }
    void originals()
    {
        now ([this]
        {
            floats = fs::absolute (out / "float-library");
            fs::remove_all (floats);
            fs::create_directories (floats);
            writeWave (floats / "A Plain.wav", wave (1, 0.5f, 0.5f), false);
            writeWave (floats / "B Loud.wav", wave (2, 0.3f, 4.0f), true);
            writeWave (floats / "C Louder.wav", wave (2, 5.0f, 5.0f), true);
            writeWave (floats / "D Fits.wav", wave (1, 0.5f, 1.5f), true);
            auto bad = wave (2, 0.3f, 0.3f);
            bad.back() = std::numeric_limits<float>::quiet_NaN();
            writeWave (floats / "E Broken.wav", bad, true);
            bad.back() = std::numeric_limits<float>::infinity();
            writeWave (floats / "F Infinite.wav", bad, true);
            writeWave (floats / "G Long.wav", wave (60, 0.3f, 4.0f), true);
            for (const auto& e : fs::directory_iterator (floats)) hashes[e.path().filename().string()] = hashOf (e.path());
            floatLibrary = model->addLibrary (floats);
        });
        until ("the float files to be scanned", [this] { return ! model->scanRunning() && model->database().scalarInt ("SELECT count(*) FROM sample_files WHERE filename IN ('A Plain.wav','G Long.wav') AND frames > 0") == 2; });
        now ([this]
        {
            Source s;
            s.kind = SourceKind::folder;
            s.libraryId = floatLibrary;
            s.label = "Floats";
            const AppModel::ListScope here (*model, ListId::library);
            model->setSource (s);
        });
        until ("their list", [this] { return rowNamed ("G Long.wav") >= 0; });
        now ([this] { check (rowNamed ("A Plain.wav") + 1 == rowNamed ("B Loud.wav") && rowNamed ("B Loud.wav") + 1 == rowNamed ("C Louder.wav"), "(the files stand in the order of their names)"); });
        // by mouse
        now ([this]
        {
            model->stop();
            const AppModel::ListScope here (*model, ListId::library);
            model->setView (View::list);
            model->select (rowNamed ("B Loud.wav"), false);
            main->browser().updateFromModel();
            main->browser().ensureSelectionVisible();
            model->clearOutputReport();
            started = model->clipsStarted();
        });
        press ("the row of a very loud original", [this] { return &main->browser(); }, [this] { return main->browser().boundsOfRow (rowNamed ("B Loud.wav")).getIntersection (main->browser().getLocalBounds().toFloat()).getCentre(); });
        until ("a click: the question", [this] { return asked().showsQuestion(); });
        wait (150);
        now ([this] { check (! model->playing() && model->clipsStarted() == started && model->outputReport().over == 0, "a click on a very loud original: asked about, and nothing sounds until the answer"); snapshotOf (*main, "question-original"); });
        press ("Cancel in that question", [this] { return &asked(); }, [this] { return asked().buttonBounds (Choice::cancel).toFloat().getCentre(); });
        wait (200);
        now ([this] { check (! model->playing() && model->clipsStarted() == started && ! asked().isVisible(), "Cancel: it never starts"); });
        // by keys: the arrows are next and previous, and play what they reach
        const auto key = [this] (int k) { return [this, k] { (void) main->browser().keyPressed (juce::KeyPress (k)); }; };
        originalWay ("Down (next, played by itself)", [this] { pick ("A Plain.wav"); }, key (juce::KeyPress::downKey));
        originalWay ("Up (previous, played by itself)", [this] { pick ("D Fits.wav"); }, key (juce::KeyPress::upKey));
        originalWay ("Space", [this] { pick ("B Loud.wav"); }, key (juce::KeyPress::spaceKey));
        originalWay ("Return", [this] { pick ("B Loud.wav"); }, key (juce::KeyPress::returnKey));
        originalWay ("the strip's Play", [this] { pick ("B Loud.wav"); }, [this] { model->togglePlay(); });
        originalWay ("Play with Repeat", [this] { pick ("C Louder.wav"); model->setLoop (true); }, [this] { model->togglePlay(); });
        now ([this] { model->setLoop (false); });
        originalWay ("a match in the Similar tab, and Listen in the duplicate review", [this] { pick ("A Plain.wav"); }, [this] { model->auditionSample (idOf ("C Louder.wav")); });
        // Groups, and Play in order
        now ([this]
        {
            const auto node = model->createNode (std::nullopt, virt::NodeKind::collection);
            check (node.has_value(), "(a collection)");
            if (! node) return;
            floatNode = *node;
            check (model->organise ("floats", [&]() -> sv::Result<void> { auto r = model->organisation().addItems (virt::NodeId { floatNode }, { { virt::ItemRef::Kind::sample, idOf ("B Loud.wav") }, { virt::ItemRef::Kind::sample, idOf ("A Plain.wav") } }); if (! r) return r.error(); return {}; }), "(two of them are in it)");
            main->showInGroups (floatNode);
        });
        until ("the Groups list", [this] { const AppModel::ListScope here (*model, ListId::groups); return model->resultCount() == 2; });
        originalWay ("a row in Groups", {}, [this] { const AppModel::ListScope here (*model, ListId::groups); model->select (rowNamed ("B Loud.wav"), true); });
        now ([this] { model->stop(); order = std::make_unique<OrderPlayer> (*model); model->select (rowNamed ("B Loud.wav"), false); started = model->clipsStarted(); order->start(); });
        until ("Play in order: the question", [this] { return asked().showsQuestion(); });
        now ([this] { check (asked().showsQuestion() && model->clipsStarted() == started, "Play in order: a very loud original is asked about"); if (asked().showsQuestion()) answer (juce::KeyPress::escapeKey); });
        until ("Play in order: the next one", [this] { return model->playing() && model->playingClipId() == idOf ("A Plain.wav"); });
        now ([this] { check (model->playingClipId() == idOf ("A Plain.wav"), "Play in order: after Cancel it goes on with the next original"); order->stop(); order.reset(); model->stop(); });
        // Play Anyway, once; the same file is then known here
        now ([this] { const AppModel::ListScope here (*model, ListId::library); main->browser().grabKeyboardFocus(); model->select (rowNamed ("B Loud.wav"), true); });
        until ("the question", [this] { return asked().showsQuestion(); });
        now ([this] { model->clearOutputReport(); if (asked().showsQuestion()) playAnyway(); });
        until ("Play Anyway: it is heard as loud as it is", [this] { return model->outputReport().peak > 3.9f; });
        now ([this] { check (std::abs (model->outputReport().peak - 4.0f) < 0.05f, "Play Anyway plays it as it is: nothing turned it down"); model->stop(); });
        until ("silence", [this] { return ! model->playing(); });
        now ([this] { started = model->clipsStarted(); model->auditionSelected(); });
        until ("it again, without a second question", [this] { return model->clipsStarted() > started; });
        now ([this] { check (! asked().isVisible(), "the same file is not asked about twice"); model->stop(); });
        // what fits plays, and says nothing
        for (const char* name : { "A Plain.wav", "D Fits.wav" })
        {
            now ([this, name] { started = model->clipsStarted(); const AppModel::ListScope here (*model, ListId::library); model->select (rowNamed (name), true); });
            until (std::string (name) + " to play", [this] { return model->clipsStarted() > started; });
            now ([this, name] { check (! asked().isVisible() && model->auditionProblem().empty(), std::string (name) + ": plays at once, without a question"); model->stop(); });
        }
        // not a number
        for (const char* name : { "E Broken.wav", "F Infinite.wav" })
        {
            now ([this, name] { started = model->clipsStarted(); const AppModel::ListScope here (*model, ListId::library); model->select (rowNamed (name), true); });
            until (std::string (name) + ": the reason", [this] { return model->statusText().find ("not numbers") != std::string::npos; });
            now ([this, name] { check (model->clipsStarted() == started && model->statusText().find (name) != std::string::npos && ! asked().isVisible(), std::string (name) + ": does not start, and the status says why: " + model->statusText()); });
        }
        // while it is measured: said, stopped by Stop and by Space, and a newer choice wins
        const auto slowly = [this] (int us) { now ([us] { engine::ClipLoader::readDelayMicrosForTests = us; }); };
        slowly (8000);                                                          // a slow drive: about 1.3 s for the long one
        for (const char* how : { "Stop", "Space", "another row" })
        {
            now ([this] { started = model->clipsStarted(); model->clearOutputReport(); const AppModel::ListScope here (*model, ListId::library); touch ("G Long.wav"); model->select (rowNamed ("G Long.wav"), true); });
            until ("the status to say that it is measured", [this] { return model->statusText().find ("Measuring") != std::string::npos; });
            now ([this, how]
            {
                check (model->statusText().find ("G Long.wav") != std::string::npos && ! asked().isVisible() && ! model->playing() && model->clipsStarted() == started, "while it is measured the status says so, and nothing sounds: " + model->statusText());
                const std::string h = how;
                if (h == "Stop") model->stopPressed();
                else if (h == "Space") (void) main->browser().keyPressed (juce::KeyPress (juce::KeyPress::spaceKey));
                else { const AppModel::ListScope here (*model, ListId::library); model->select (rowNamed ("A Plain.wav"), true); }
                check (model->statusText().find ("Measuring") == std::string::npos, h + " takes it back at once");
            });
            wait (2500);
            now ([this, how]
            {
                const bool other = std::string (how) == "another row";
                check (! asked().isVisible() && model->clipsStarted() == started + (other ? 1u : 0u) && model->outputReport().over == 0, std::string (how) + " while it is measured: " + (other ? "the newer choice plays, the old one never" : "nothing starts and nothing is asked"));
                model->stop();
            });
        }
        slowly (0);
        // the file is another one now
        now ([this] { writeWave (floats / "D Fits.wav", wave (1, 0.5f, 6.0f), true); hashes["D Fits.wav"] = hashOf (floats / "D Fits.wav"); });
        originalWay ("a file that was changed after it had been measured and played", {}, [this] { const AppModel::ListScope here (*model, ListId::library); model->select (rowNamed ("D Fits.wav"), true); });
        // the drive goes away
        now ([this] { touch ("G Long.wav"); fs::rename (floats, floats.string() + "-away"); started = model->clipsStarted(); const AppModel::ListScope here (*model, ListId::library); model->select (rowNamed ("G Long.wav"), true); });
        wait (700);
        now ([this] { check (model->clipsStarted() == started && ! asked().isVisible() && model->statusText().find ("Measuring") == std::string::npos, "with the drive away nothing starts, and nothing goes on being measured"); fs::rename (floats.string() + "-away", floats); });
        originalWay ("and when it is back", {}, [this] { const AppModel::ListScope here (*model, ListId::library); model->select (rowNamed ("G Long.wav"), true); });
        now ([this] { bool same = true; for (const auto& [n, h] : hashes) same = same && hashOf (floats / n) == h; check (same && hashes.size() == 7, "the original files are unchanged, byte for byte"); });
        // the export sheet's side of the original
        now ([this]
        {
            exports = std::make_unique<ExportHost> (*model);
            exp::ExportScope scope;
            scope.items = { { exp::ItemRef::Kind::sample, idOf ("C Louder.wav") } };
            scope.label = "Floats";
            sheet = ExportSheet::show (*main, *exports, scope);
            sheet->setDestination (out / "export");
            fs::create_directories (out / "export");
        });
        until ("the export's plan", [this] { return sheet != nullptr && ! sheet->planning() && sheet->prepared() != nullptr; });
        now ([this] { started = model->clipsStarted(); sheet->showPage (ExportSheet::Page::previews); sheet->previewItem (0, true); });
        until ("the original in the export sheet: the question", [this] { return sheet->loudPanel().showsQuestion(); });
        wait (150);
        now ([this] { check (sheet->loudPanel().showsQuestion() && model->clipsStarted() == started, "an original in the export sheet: asked about, and nothing sounds"); if (sheet->loudPanel().showsQuestion()) (void) sheet->loudPanel().keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)); sheet->playSide (false); });
        until ("its other side: the question", [this] { return sheet->loudPanel().showsQuestion(); });
        now ([this] { check (sheet->loudPanel().showsQuestion() && model->clipsStarted() == started, "and its source side too"); if (sheet->loudPanel().showsQuestion()) (void) sheet->loudPanel().keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)); sheet->close(); });
        wait (100);
    }
    static std::string hashOf (const fs::path& f) { juce::MemoryBlock b; juce::File (juce::String::fromUTF8 (pathToUtf8 (f).c_str())).loadFileAsData (b); Xxh3Stream h; h.update (b.getData(), b.getSize()); return h.digest().hex(); }
    /** Another time, the same bytes: the file has to be measured again. */
    void touch (const std::string& name) { std::error_code ec; fs::last_write_time (floats / name, fs::last_write_time (floats / name, ec) + std::chrono::seconds (2), ec); }

    // ---- the export sheet: its previews are matched in level, and a sound with few loud moments is raised far over full scale by that
    void previews()
    {
        now ([this]
        {
            const auto source = editor::EditorDocument::sourceInfo (model->database(), sample, model->absolutePath (sample));
            const auto pcm = source ? editor::EditorDocument::decode (*source) : Result<editor::DecodedSource> (source.error());
            check (pcm.ok(), "(the source is read)");
            if (! pcm) return;
            auto best = recipe::makeNeutral ({ source->sampleUuid, pcm->pcmHash, pcm->pcm->sampleRate, (std::int64_t) pcm->pcm->channels.size(), pcm->pcm->frames() });
            const auto plain = best;
            double least = 1e9;
            for (const auto curve : { recipe::Curve::exponential, recipe::Curve::logarithmic })
                for (const double shape : { -1.0, 1.0 })
                {
                    auto r = plain;
                    r.envelope.fadeOut = { pcm->pcm->frames(), curve, shape };       // only the first hits are left
                    if (const auto a = render::renderAudio (*pcm->pcm, r)) { double e = 0; for (const auto& c : a->channels) for (double v : c) e += v * v; if (e < least) { least = e; best = r; } }
                }
            const auto made = editor::RecipeStore (model->database()).create (sample, "Mostly silence", best);
            check (made.ok(), "(an edit with little left of it)");
            if (! made) return;
            exports = std::make_unique<ExportHost> (*model);
            exp::ExportScope scope;
            scope.items = { { exp::ItemRef::Kind::virtualSample, made->id } };
            scope.label = "Loudness";
            sheet = ExportSheet::show (*main, *exports, scope);
            sheet->setDestination (out / "export");
            fs::create_directories (out / "export");
        });
        until ("the export's plan", [this] { return sheet != nullptr && ! sheet->planning() && sheet->prepared() != nullptr; });
        now ([this] { started = model->clipsStarted(); sheet->showPage (ExportSheet::Page::previews); sheet->previewItem (0, true); });
        until ("the preview: the question", [this] { return sheet->loudPanel().showsQuestion(); });
        wait (200);
        now ([this]
        {
            const auto* p = sheet->selectedPreview();
            std::printf ("      raised by %.1f dB to match: %s\n", p != nullptr ? p->levelMatchDb : 0.0, sheet->loudPanel().wording().upToFirstOccurrenceOf ("\n", false, false).toRawUTF8());
            check (! model->playing() && model->clipsStarted() == started, "a preview in the export sheet that its level matching makes very loud: asked about, and nothing sounds");
            snapshotOf (*sheet, "question-export");
        });
        press ("Cancel in the export sheet's question", [this] { return &sheet->loudPanel(); }, [this] { return sheet->loudPanel().buttonBounds (Choice::cancel).toFloat().getCentre(); });
        now ([this] { check (! model->playing() && ! sheet->loudPanel().isVisible(), "Cancel: nothing plays"); sheet->playSide (false); });
        until ("the source side to play", [this] { return model->playing(); });
        now ([this] { check (! sheet->loudPanel().isVisible(), "the source side fits and plays without a question"); sheet->playSide (true); });
        until ("to the exported side: the question", [this] { return sheet->loudPanel().showsQuestion(); });
        until ("the source side to stop", [this] { return ! model->playing(); });
        now ([this] { check (true, "the source side does not play on under the other side's name"); (void) sheet->loudPanel().keyPressed (juce::KeyPress (juce::KeyPress::rightKey)); (void) sheet->loudPanel().keyPressed (juce::KeyPress (juce::KeyPress::returnKey)); });
        until ("Play Anyway in the export sheet", [this] { return model->playing(); });
        now ([this] { check (model->clipsStarted() > started, "Play Anyway plays it"); model->stop(); sheet->close(); });
        wait (100);
    }
    int rowOf (std::int64_t id) { for (int i = 0; i < (int) model->resultCount(); ++i) if (const auto* r = model->row (i); r != nullptr && r->id == -id) return i; return -1; }

    std::function<void (int)> done;
    fs::path out;
    juce::File file;
    juce::MemoryBlock bytes;
    selftest::HeldWindows system;
    struct Tap { std::vector<float> data = std::vector<float> ((std::size_t) (40 * 48000 * 2)); std::atomic<std::size_t> used { 0 }; std::atomic<bool> on { false }; std::atomic<int> blocks { 0 }; };
    Tap tap;                                      // before the model, whose device thread writes it
    std::unique_ptr<AppModel> model;
    std::unique_ptr<EditorHost> host;
    std::unique_ptr<MainComponent> main;
    std::unique_ptr<juce::DocumentWindow> frame;
    std::unique_ptr<ExportHost> exports;
    juce::Component::SafePointer<ExportSheet> sheet;
    std::unique_ptr<OrderPlayer> order;
    std::deque<Step> steps;
    std::int64_t sample = 0, loudId = 0, safeId = 0, floatLibrary = 0, floatNode = 0;
    fs::path floats;
    std::map<std::string, std::string> hashes;
    std::uint64_t started = 0;
    std::int64_t shapedId = 0;
    int renders = 0, blocksAt = 0;
    double peakBefore = 0;
    juce::Point<float> from;
    std::vector<std::vector<float>> plain, shaped;
    std::size_t depth = 0;
    int ticks = 0, failures = 0, louder = 0, midi = 0;
    double before = 0;
    bool resonant = false;
    recipe::Recipe was;
    std::optional<Result<EditorAudioFile>> written;
};

LoudnessSelfTest::LoudnessSelfTest (const juce::StringArray& args, std::function<void (int)> finish) : impl (std::make_unique<Impl> (args, std::move (finish))) {}
LoudnessSelfTest::~LoudnessSelfTest() = default;

} // namespace sv::gui
