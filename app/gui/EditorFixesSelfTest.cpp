#include "EditorFixesSelfTest.h"
#include "AppModel.h"
#include "EditorHost.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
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
