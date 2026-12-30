#pragma once
// D-59 section 2: what stereo width does to the two channels the DEVICE receives, in the running app.
//   SonicVault --width-selftest OUT --db FILE --peaks FILE      (a library of tests/dsp/width/make_width_audio.py test)
// The real model, sample editor and audition engine; the device is the simulated one, and what is kept is what it was
// given by AuditionEngine::process, not the clip. Every sound goes to OUT/cap/<name>.f32 (stereo float, 44.1 kHz), with a line in
// OUT/captures.tsv; tests/dsp/width/measure_width_output.py measures them against the signals' own formulas, outside the app.
// Here only what the app itself must know is checked. A fault is FAIL; something the person cannot see, but that no
// approved screen says how to show, is printed as FINDING and does not fail.
#include "AppModel.h"
#include "EditorHost.h"
#include "sv/db/Database.h"
#include <atomic>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <deque>
#include <fstream>
#include "SelfTestWindow.h"

namespace sv::gui {

class WidthSelfTest final : private juce::Timer
{
    using W = editor::gui::EditorWindowA;
    static constexpr int seconds = 20;   // more than any one sound here
    struct Tap { std::vector<float> data = std::vector<float> ((std::size_t) (seconds * 44100 * 2)); std::atomic<std::size_t> used { 0 }; std::atomic<bool> on { false }; std::atomic<int> blocks { 0 }; std::atomic<std::int64_t> frames { 0 }; };
public:
    WidthSelfTest (AppModel::Options o, std::filesystem::path outFolder, std::function<void (int)> finish) : out (std::filesystem::absolute (outFolder)), done (std::move (finish))
    {
        for (const char* f : { "cap", "exp", "drag" }) std::filesystem::create_directories (out / f);
        list.open (out / "captures.tsv");
        o.audio = false; o.simulatedAudio = true; o.watchFolders = false; o.autoUpdate = false;
        o.outputTapForTests = [this] (const float* const* x, int channels, int frames)
        {
            if (tap.on)
            {
                auto at = tap.used.load();
                for (int i = 0; i < frames && at + 1 < tap.data.size(); ++i) { tap.data[at++] = x[0][i]; tap.data[at++] = x[channels > 1 ? 1 : 0][i]; }
                tap.used = at;
            }
            tap.frames += frames;
            ++tap.blocks;
        };
        model = std::make_unique<AppModel> (o);
        model->setVolume (1.0f);
        plan();
        startTimer (10);
    }
    ~WidthSelfTest() override { stopTimer(); host.reset(); model.reset(); }

private:
    // ---- harness
    void step (std::string name, std::function<bool()> f) { steps.push_back ({ std::move (name), std::move (f) }); }
    void now (std::function<void()> f) { step ("", [f = std::move (f)] { f(); return true; }); }
    void wait (int ms) { now ([this] { since = juce::Time::getMillisecondCounter(); }); step ("time", [this, ms] { return juce::Time::getMillisecondCounter() - since > (juce::uint32) ms; }); }
    void check (bool ok, const std::string& what) { std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str()); std::fflush (stdout); if (! ok) ++failures; }
    void finding (const std::string& what) { std::printf ("FINDING  %s\n", what.c_str()); std::fflush (stdout); }
    void timerCallback() override
    {
        const double tick = juce::Time::getMillisecondCounterHiRes();
        if (tickBefore > 0) longestTick = std::max (longestTick, tick - tickBefore);
        tickBefore = tick;
        if (steps.empty()) { stopTimer(); list.close(); std::printf ("width self-test: %d failure(s)\n", failures); done (failures == 0 ? 0 : 1); return; }
        auto s = std::move (steps.front());      // taken out first: a step may put others in front of the rest
        steps.pop_front();
        if (s.run()) { ticks = 0; return; }
        if (++ticks > 2000) { check (false, "waited 20 s for: " + s.name); ticks = 0; return; }
        steps.push_front (std::move (s));
    }
    W& win() { return host->editorWindow(); }
    void event (std::string n, std::int64_t a = 0, std::int64_t b = 0, std::string text = {}) { win().onEvent ({ std::move (n), a, b, std::move (text) }); }
    static juce::MouseEvent mouse (juce::Component& c, juce::Point<float> p, juce::Point<float> down, bool dragged)
    {
        return { juce::Desktop::getInstance().getMainMouseSource(), p, juce::ModifierKeys::leftButtonModifier, 0.f, 0.f, 0.f, 0.f, 0.f, &c, &c, juce::Time::getCurrentTime(), down, juce::Time::getCurrentTime(), 1, dragged };
    }
    void click (juce::Component& c, juce::Point<float> p) { const auto e = mouse (c, p, p, false); c.mouseDown (e); c.mouseUp (e); }
    void clickPlay() { click (win().transportView(), { 23.f, 21.f }); }
    void clickStop() { click (win().transportView(), { 75.f, 21.f }); }
    std::int64_t idOf (const std::string& file)
    {
        auto st = model->database().prepare ("SELECT id FROM sample_files WHERE filename = ?1"); st.bind (1, file);
        return st.step() ? st.int64 (0) : 0;
    }
    void open (const std::string& file, std::optional<std::int64_t> virtualId = {})
    {
        now ([this, file, virtualId] { host.reset(); opened = false; EditorHost::openAsync (*model, idOf (file), [this, file] (std::unique_ptr<EditorHost> h, std::string e) { opened = true; if (! h) check (false, file + " opens: " + e); host = std::move (h); }, virtualId); });
        step (file + " to open", [this] { return opened; });
    }
    std::int64_t storedId = 0;
    void openStored (const std::string& file)
    {
        now ([this, file] { host.reset(); opened = false; EditorHost::openAsync (*model, idOf (file), [this, file] (std::unique_ptr<EditorHost> h, std::string e) { opened = true; if (! h) check (false, file + ", the saved edit, opens: " + e); host = std::move (h); }, storedId); });
        step (file + ", the saved edit, to open", [this] { return opened; });
    }
    /** As a person types a width into the box of effect fx and presses Return. */
    void type (int fx, const std::string& percent)
    {
        now ([this, fx, percent] { win().openParameters ("fx" + std::to_string (fx)); check (win().parameterBody().typeInto ("width", percent), "the width box of effect " + std::to_string (fx + 1) + " takes " + percent + " %"); });
    }
    void start() { tap.used = 0; tap.on = true; }
    void keep (const std::string& name, const std::string& file, const std::string& kind, double width)
    {
        now ([this] { tap.on = false; blocksAt = tap.blocks; });
        step ("the device's next block", [this] { return tap.blocks > blocksAt; });
        now ([this, name, file, kind, width]
        {
            std::ofstream f (out / "cap" / (name + ".f32"), std::ios::binary);
            f.write (reinterpret_cast<const char*> (tap.data.data()), (std::streamsize) (tap.used * sizeof (float)));
            f.close();
            list << name << '\t' << file << '\t' << kind << '\t' << width << '\n';
            judge (name, kind, width);
        });
    }
    /** The same rows as measure_width_output.py, here as well, so that this self-test fails by itself: what the device got against the formula on
        the source's own samples (the middle as it is, the side times the width). */
    void judge (const std::string& name, const std::string& kind, double width)
    {
        const std::size_t n = tap.used / 2;
        auto l = [this] (std::size_t i) { return (double) tap.data[i * 2]; };
        auto r = [this] (std::size_t i) { return (double) tap.data[i * 2 + 1]; };
        if (kind == "sweep") return;             // measured outside: the width moves in it
        if (kind == "identical" || width == 0)
        {
            bool same = n > 0; double most = 0;
            for (std::size_t i = 0; i < n; ++i) { same = same && tap.data[i * 2] == tap.data[i * 2 + 1]; most = std::max (most, std::abs (l (i))); }
            if (kind.rfind ("box-", 0) != 0) check (same && most > 0.01, name + ": at 0 % left and right are the same at the device, sample for sample");
        }
        const auto pcm = win().content().pcm;
        if (pcm == nullptr || pcm->channels.size() != 2) return;
        const auto& a = pcm->channels[0]; const auto& b = pcm->channels[1];
        const double k = width / 100;
        auto want = [&] (std::size_t i, int ch) { const double m = ((double) a[i] + b[i]) / 2, s = ((double) a[i] - b[i]) / 2 * k; return ch == 0 ? m + s : m - s; };
        if (kind == "width" || kind == "original")
        {
            double best = 1e9;                       // a sound starts with a block of the device
            for (std::size_t at = 0; at + a.size() <= n; at += 512)
            {
                double worst = 0;
                for (std::size_t i = 441; i + 441 < a.size() && worst < best; ++i) worst = std::max ({ worst, std::abs (l (at + i) - want (i, 0)), std::abs (r (at + i) - want (i, 1)) });
                best = std::min (best, worst);
            }
            check (best <= (width == 100 && name.rfind ("chain", 0) != 0 ? 0.0 : 1.0e-6), name + ": the device got the formula, largest difference " + std::to_string (best * 1e6) + "e-6" + (width == 100 ? " (100 %: bit for bit)" : ""));
        }
        else if (kind.rfind ("steady", 0) == 0)      // a tone in the middle and one in the side: their levels, in windows of whole periods
        {
            auto level = [] (const std::function<double (std::size_t)>& x, std::size_t from_, std::size_t len) { double e = 0; for (std::size_t i = 0; i < len; ++i) e += x (from_ + i) * x (from_ + i); return std::sqrt (e / (double) len); };
            std::vector<double> m, s;
            for (std::size_t at = 0; at + 2100 <= n; at += 2100)
            {
                const double x = level ([&] (std::size_t i) { return (l (i) + r (i)) / 2; }, at, 2100);
                if (x > 0.1) { m.push_back (x); s.push_back (level ([&] (std::size_t i) { return (l (i) - r (i)) / 2; }, at, 2100)); }
            }
            if (m.empty()) { check (false, name + ": the device got nothing"); return; }
            std::sort (m.begin(), m.end()); std::sort (s.begin(), s.end());
            const double wm = level ([&] (std::size_t i) { return ((double) a[i] + b[i]) / 2; }, 20000, 21000), ws = k * level ([&] (std::size_t i) { return ((double) a[i] - b[i]) / 2; }, 20000, 21000);
            const double gm = m[m.size() / 2], gs = s[s.size() / 2];
            check (std::abs (gm / wm - 1) < 0.02 && (ws == 0 ? gs < 1e-6 : std::abs (gs / ws - 1) < 0.02), name + ": middle " + std::to_string (gm) + " (expected " + std::to_string (wm) + "), side " + std::to_string (gs) + " (expected " + std::to_string (ws) + ")");
        }
    }
    /** Play from the start to the end, once, and keep what the device got. */
    void playAll (const std::string& name, const std::string& file, const std::string& kind, double width)
    {
        now ([this] { model->setLoop (false); renders = host->auditionRenders(); start(); clickPlay(); });
        step (name + " to play to its end", [this] { return host->auditionRenders() > renders && host->clipFinished(); });
        wait (40);
        keep (name, file, kind, width);
    }
    /** `ms` of what the device gets now. */
    void listen (const std::string& name, const std::string& file, const std::string& kind, double width, int ms = 700) { now ([this] { start(); }); wait (ms); keep (name, file, kind, width); }
    void playLooping()
    {
        now ([this] { model->setLoop (true); clickPlay(); });
        step ("the loop to play", [this] { return host->transportPlaying(); });
        wait (100);
    }
    void rendered (const std::string& what) { step (what + " to be heard", [this] { return host->auditionRenders() > renders; }); wait (100); }
    void exported (const std::string& name)
    {
        now ([this, name] { writing = true; host->exportAudio (out / "exp", name, { 32, true }, true, [this, name] (Result<EditorAudioFile> r) { writing = false; check (r.ok(), "export " + name + (r ? "" : ": " + r.error().message)); if (r && r->clippedSamples > 0) finding (name + ": " + std::to_string (r->clippedSamples) + " samples clipped, reported by the export"); }); });
        step ("the export", [this] { return ! writing; });
    }

    // ---- what is done
    void plan()
    {
        const char* files[] = { "W1 Tones.wav", "W2 Wide Pad.wav", "W3 Narrow Break.wav", "W4 Twin Channels.wav", "W5 Loud Side.wav" };
        for (const std::string file : files)
        {
            const auto id = file.substr (0, 2);
            open (file);
            playAll (id + "-original", file, "original", 100);
            now ([this] { event ("effect-add", 0, 0, "Stereo width"); check (win().standingNotice().empty(), "width is accepted on a file of two channels"); });
            for (const int p : { 0, 25, 50, 100, 150, 200 })
            {
                type (0, std::to_string (p));
                const auto name = id + "-" + std::to_string (p);
                playAll (name, file, "width", p);
                exported (name);
            }
            now ([this, id] { if (id == "W4" && win().standingNotice().empty() && win().content().effects.back().detail == "200 %") finding ("a file whose two channels are the same takes width 200 % and nothing says that it changes nothing"); });
            now ([this, id] { if (id == "W3") finding ("a file with almost no side takes width 200 % and nothing says how little there is to widen"); });
            if (id == "W1")
            {
                step ("the file to drag", [this] { host->prepareDragFile(); return host->dragFile().has_value(); });
                now ([this] { std::filesystem::copy_file (*host->dragFile(), out / "drag" / "W1-200.wav", std::filesystem::copy_options::overwrite_existing); });
            }
        }
        controls();
        boxes();
        sweep ("sweep-short-loop", "W1 Tones.wav", true);
        sweep ("sweep-break", "W3 Narrow Break.wav", true);
        sweep ("sweep-tone", "W8 Long Tone.wav", true);
        sweep ("sweep-5min", "W9 Five Minutes.wav", false);
        sweep ("jump-tone", "W8 Long Tone.wav", false, true);
        sweep ("jump-break", "W3 Narrow Break.wav", false, true);
        longFile();
        markers();
        chain();
        keys();
        stored();
        mono();
        places();
    }

    /** The box dragged with the mouse, A/B and the stage's switch, all while the sound plays. */
    void controls()
    {
        const std::string file = "W1 Tones.wav";
        open (file);
        now ([this] { event ("effect-add", 0, 0, "Stereo width"); });
        type (0, "200");
        playLooping();
        listen ("live-200", file, "steady", 200);
        now ([this]
        {
            win().openParameters ("fx0"); renders = host->auditionRenders();
            auto& b = win().parameterBody(); from = b.cell ("width")->bounds.getCentre();
            b.mouseDown (mouse (b, from, from, false));
            for (int y = 20; y <= 200; y += 20) b.mouseDrag (mouse (b, from.translated (0, (float) y), from, true));
        });
        wait (800);
        now ([this] { check (host->auditionRenders() > renders, "while the mouse still holds the width at 0 %, the sound follows (the box shows " + shown() + ")"); });
        listen ("live-held-0", file, "steady", 0);
        now ([this] { auto& b = win().parameterBody(); b.mouseUp (mouse (b, from.translated (0, 200), from, true)); });
        wait (800);
        now ([this] { check (*win().content().effects[0].width == 0.0, "the drag sets the width to 0 %"); });
        listen ("live-released-0", file, "steady", 0);
        now ([this] { event ("undo"); });
        wait (800);
        now ([this] { check (*win().content().effects[0].width == 2.0, "one undo takes the whole drag back"); renders = host->auditionRenders(); swaps = host->exchanges(); win().segmented ("A \xc2\xb7 Processed")->setSelected (1, true); });
        rendered ("B");
        listen ("live-B", file, "steady", 100);
        now ([this] { renders = host->auditionRenders(); win().segmented ("A \xc2\xb7 Processed")->setSelected (0, true); });
        rendered ("A");
        now ([this] { check (host->exchanges() == swaps, "A to B and B to A are exchanged with equal power, as before"); });
        listen ("live-A-200", file, "steady", 200);
        now ([this] { renders = host->auditionRenders(); event ("effect", 0, 0, "Stereo width"); });
        rendered ("the stage switched off");
        listen ("live-off", file, "steady", 100);
        now ([this] { renders = host->auditionRenders(); event ("effect", 1, 0, "Stereo width"); });
        rendered ("the stage switched on");
        listen ("live-on-200", file, "steady", 200);
        now ([this] { clickStop(); });
    }
    std::string shown() { const auto* c = win().parameterBody().cell ("width"); return c != nullptr && c->format ? c->format (c->value) : std::string ("no box"); }

    // ---- every box a person can drag, with the mouse, while the sound plays (a finished command proves nothing about a drag)
    struct Box { std::string name; std::function<juce::Component&()> where; std::function<juce::Rectangle<float>()> bounds; std::function<double()> value; std::function<double (double, float)> dragged; };
    /** Puts the steps `make` adds before those that are waiting. */
    void first (const std::function<void()>& make) { auto rest = std::move (steps); steps.clear(); make(); for (auto& x : rest) steps.push_back (std::move (x)); }
    void press (juce::Component& c, juce::Point<float> p) { from = p; c.mouseDown (mouse (c, p, p, false)); }
    void moveTo (juce::Component& c, juce::Point<float> to) { c.mouseDrag (mouse (c, to, from, true)); }
    void letGo (juce::Component& c, juce::Point<float> at) { c.mouseUp (mouse (c, at, from, true)); }
    int steps_() { return win().content().historyCurrent; }
    void dragged (const Box& b, const std::string& file)
    {
        now ([this, b]
        {
            depth = steps_(); value0 = b.value(); dy = 0;
            for (const float d : { 120.f, -120.f }) if (std::abs (b.dragged (value0, d) - value0) > std::abs (b.dragged (value0, dy) - value0)) dy = d;
            check (dy != 0, b.name + ": the box can be dragged");
        });
        listen (b.name + "-before", file, "box-before", 0, 1500);
        now ([this, b] { renders = host->auditionRenders(); swaps = host->exchanges(); auto& c = b.where(); press (c, b.bounds().getCentre()); for (int i = 1; i <= 12; ++i) moveTo (c, from.translated (0, dy * (float) i / 12)); });
        wait (700);
        now ([this, b] { check (host->auditionRenders() > renders, b.name + ": heard while the mouse is still down"); const bool moves = b.name.rfind ("pitch", 0) == 0; check ((host->exchanges() > swaps) != moves, b.name + (moves ? ": another signal, exchanged with equal power as before" : ": exchanged as the same sound, with equal gain (ADR-0038)")); });
        listen (b.name + "-held", file, "box-held", 0, 1500);
        now ([this, b] { letGo (b.where(), from.translated (0, dy)); });
        wait (700);
        listen (b.name + "-after", file, "box-after", 0, 1500);
        now ([this, b]
        {
            check (std::abs (b.value() - b.dragged (value0, dy)) < 0.011 * std::max (1.0, std::abs (b.value())) && steps_() == depth + 1, b.name + ": the drag sets its last value, as one undo step");
            auto& c = b.where(); const auto v = b.value();
            press (c, b.bounds().getCentre()); moveTo (c, from.translated (0, -dy / 2)); moveTo (c, from.translated (0, -dy / 4)); moveTo (c, from); letGo (c, from);
            check (steps_() == depth + 1 && std::abs (b.value() - v) < 1e-6, b.name + ": a drag that ends where it began is no step and changes nothing");
            event ("undo");
            check (steps_() == depth && std::abs (b.value() - value0) < 1e-6, b.name + ": one undo takes the whole drag back");
            press (c, b.bounds().getCentre()); moveTo (c, from.translated (0, -dy / 2)); moveTo (c, from); letGo (c, from);
            check (host->document().controller().session().canRedo() && steps_() == depth, b.name + ": a drag that ends where it began leaves Redo as it was");
        });
        wait (500);
    }
    /** Every draggable cell of a body, whatever it is called: a box added later is tested without being named here. */
    void body (const std::string& key, const std::string& title, const std::string& file)
    {
        now ([this, key, title, file] { win().openParameters (key); first ([this, key, title, file]
        {
            int n = 0;
            for (const auto& cell : win().parameterBody().cells())
            {
                if (! cell.drag || ! cell.unavailable.empty()) continue;
                ++n;
                const auto id = cell.id;
                now ([this, key] { if (win().parametersOpen() != key) win().openParameters (key); });
                dragged ({ title + "-" + id, [this]() -> juce::Component& { return win().parameterBody(); }, [this, id] { return win().parameterBody().cell (id)->bounds; },
                           [this, id] { return win().parameterBody().cell (id)->value; }, cell.drag }, file);
            }
            check (n > 0, title + ": " + std::to_string (n) + " boxes to drag");
        }); });
    }
    void boxes()
    {
        const std::string file = "W1 Tones.wav";
        open (file);
        now ([this]
        {
            event ("region", 0, 22050); event ("region-done");
            event ("fade-in", 6000, 0, "exponential"); event ("fade-out", 6000, 0, "exponential");
            event ("effect-add", 0, 0, "Equaliser"); event ("eq-band", 0, 0, "peak 800 12 1");   // beside the tone at 1050 Hz, so that its Q is heard too
            event ("effect-add", 0, 0, "Stereo width"); event ("effect-add", 0, 0, "Vintage sampler"); event ("vintage", 0, 2, "sp1200 0.3 80");
            check (win().content().effects.size() == 3 && win().standingNotice().empty(), "the boxes' edit: fades, equaliser, width, vintage");
        });
        playLooping();
        body ("fx1", "width", file); body ("9", "gain", file); body ("8", "fades", file); body ("fx0", "eq", file); body ("fx2", "vintage", file);
        for (const int k : { 0, 1 })
            dragged ({ k == 0 ? "pitch-semitones" : "pitch-cents", [this]() -> juce::Component& { return win(); }, [this, k] { return win().pitchBoxBounds (k); },
                       [this, k] { return k == 0 ? (double) win().content().semitones : win().content().cents; },
                       [k] (double v, float d) { return k == 0 ? (double) juce::jlimit (-48, 48, (int) std::lround (v - d / 8.0)) : juce::jlimit (-100.0, 100.0, std::round (v - d / 2.0)); } }, file);
        now ([this] { clickStop(); });
    }
    /** The movement of the owner's report: from 200 % to 0 % in 2 s with the mouse, without a stop. What the device got is measured outside
        (measure_sweep.py: the steps, the longest gap, clicks); here the steps, the renders, the processor time and the interface's longest wait. */
    void sweep (const std::string& name, const std::string& file, bool isShort, bool jump = false)   // jump: 200 to 0 % in one movement
    {
        open (file);
        now ([this] { event ("effect-add", 0, 0, "Stereo width"); });
        type (0, "200");
        playLooping();
        wait (300);
        now ([this] { longestTick = 0; cpu = std::clock(); at = juce::Time::getMillisecondCounterHiRes(); });
        wait (2000);
        now ([this, name] { load ("playing, before " + name); });
        now ([this] { win().openParameters ("fx0"); start(); });
        wait (300);
        now ([this] { asked = host->playRenders(); renders = host->auditionRenders(); auto& b = win().parameterBody(); press (b, b.cell ("width")->bounds.getCentre()); longestTick = 0; cpu = std::clock(); at = juce::Time::getMillisecondCounterHiRes(); });
        step (name, [this, jump]
        {
            const double d = jump ? 200.0 : std::min (200.0, (juce::Time::getMillisecondCounterHiRes() - at) / 10.0);   // 1 % for each point: 200 points in 2 s
            moveTo (win().parameterBody(), from.translated (0, (float) std::floor (d)));
            return d >= 200.0;
        });
        now ([this, name, isShort, jump]
        {
            const double interface = longestTick;
            if (! jump) load (name);
            check (*win().content().effects[0].width == 0.0, name + ": the box is at 0 %, the mouse still down");
            const int heard = host->auditionRenders() - renders;
            std::printf ("ok    %s: %d renders asked for, %d heard before the mouse stopped, at most %d at once\n", name.c_str(), host->playRenders() - asked, heard, host->mostRendersAtOnce());
            check (host->mostRendersAtOnce() <= 1, name + ": never more than one render at once");
            if (isShort) check (heard >= 10, name + ": at least 10 steps are heard on the way");
            check (interface < 250, name + ": the interface never waits 250 ms");
            at = juce::Time::getMillisecondCounterHiRes();
        });
        step (name + ", its last value to be heard", [this] { return ! host->auditionPending(); });
        now ([this, name] { std::printf ("ok    %s: the last value is heard %.0f ms after the mouse stopped\n", name.c_str(), juce::Time::getMillisecondCounterHiRes() - at); });
        wait (400);
        keep (name, file, "sweep", 0);
        now ([this] { auto& b = win().parameterBody(); letGo (b, from.translated (0, 200)); clickStop(); });
        wait (200);
    }
    void load (const std::string& what)
    {
        const double wall = juce::Time::getMillisecondCounterHiRes() - at;
        std::printf ("ok    %s: %.0f %% of one processor core, the interface's longest wait %.0f ms\n", what.c_str(), 100.0 * (1000.0 * (double) (std::clock() - cpu) / CLOCKS_PER_SEC) / wall, longestTick);
    }

    /** A long file: a drag asks for a sound in a rhythm, one at a time, the last value is what is heard, and the spectrogram waits for the end. */
    void longFile()
    {
        const std::string file = "W7 Long Pad.wav";
        open (file);
        now ([this] { event ("effect-add", 0, 0, "Stereo width"); });
        type (0, "200");
        now ([this] { win().segmented ("Waveform")->setSelected (1, true); check (win().showsSpectrogram(), "the spectrogram is shown"); });
        playLooping();
        wait (4000);
        now ([this] { at = juce::Time::getMillisecondCounterHiRes(); asked = host->playRenders(); drawn = host->spectrogramRenders(); win().openParameters ("fx0"); auto& b = win().parameterBody(); press (b, b.cell ("width")->bounds.getCentre()); });
        for (int i = 1; i <= 60; ++i)      // 60 values in about 1.5 s, with one pause of 0.3 s in the middle
        {
            now ([this, i] { moveTo (win().parameterBody(), from.translated (0, (float) i * 2)); });
            wait (i == 30 ? 300 : 15);
        }
        now ([this]
        {
            const int n = host->playRenders() - asked;
            const double ms = juce::Time::getMillisecondCounterHiRes() - at;
            check (n >= 2 && n <= (int) (ms / EditorHost::replayRhythmMs) + 1 && host->mostRendersAtOnce() <= 1, "a long file, 60 values in one drag of " + std::to_string ((int) ms) + " ms: " + std::to_string (n) + " renders asked for, one at a time");
            check (host->spectrogramRenders() == drawn, "the spectrogram is not rendered while the box is dragged");
            letGo (win().parameterBody(), from.translated (0, 120));
            check (*win().content().effects[0].width == 0.8, "the last value of the drag is set");
        });
        step ("the last value to be heard", [this] { return ! host->auditionPending(); });
        wait (300);
        listen ("long-80", file, "ratio", 80, 1000);
        now ([this] { check (host->spectrogramRenders() == drawn + 1, "the spectrogram is rendered once, when the box is let go (" + std::to_string (host->spectrogramRenders() - drawn) + ")"); clickStop(); });
    }
    /** The other things a person drags: Start, End, a slice's marker and the sensitivity slider. */
    void markers()
    {
        using H = editor::gui::WaveformView::Handle;
        const std::string file = "W3 Narrow Break.wav";
        open (file);
        now ([this] { win().toggle ("Snap to zero crossings")->setOn (false, true); win().button ("Fit")->onClick(); });
        playLooping();
        for (const bool start : { true, false })
        {
            const std::string name = start ? "marker-start" : "marker-end";
            now ([this] { depth = steps_(); });
            listen (name + "-before", file, "box-before", 0, 4000);
            now ([this, start] { renders = host->auditionRenders(); auto& w = win().waveform(); press (w, w.handleBounds ({ start ? H::Kind::start : H::Kind::end, -1 }).getCentre()); for (int i = 1; i <= 12; ++i) moveTo (w, from.translated ((start ? 1.f : -1.f) * (float) w.getWidth() * 0.35f * (float) i / 12, 0)); });
            wait (700);
            now ([this, name] { check (host->auditionRenders() > renders, name + ": heard while the mouse is still down"); });
            listen (name + "-held", file, "box-held", 0, 4000);
            now ([this, start] { auto& w = win().waveform(); letGo (w, from.translated ((start ? 1.f : -1.f) * (float) w.getWidth() * 0.35f, 0)); });
            wait (700);
            listen (name + "-after", file, "box-after", 0, 4000);
            now ([this, name] { check (steps_() == depth + 1, name + ": the drag is one undo step"); event ("undo"); check (steps_() == depth, name + ": one undo takes it back"); });
            wait (500);
        }
        now ([this]
        {
            clickStop();
            event ("slice-add", win().content().pcm->frames() / 2);
            auto& w = win().waveform(); depth = steps_(); const auto was = win().content().slices;
            press (w, w.handleBounds ({ H::Kind::slice, 1 }).getCentre()); for (int i = 1; i <= 6; ++i) moveTo (w, from.translated (10.f * (float) i, 0)); letGo (w, from.translated (60, 0));
            const auto& is = win().content().slices;
            check (is.size() == was.size() && is.back() > was.back() && steps_() == depth + 1, "marker-slice: dragged with the mouse, it moves, as one undo step");
            juce::Component* slider = nullptr;
            for (auto* c : win().getChildren()) if (dynamic_cast<editor::gui::SliderBar*> (c) != nullptr && c->isVisible()) slider = c;
            check (slider != nullptr, "sensitivity: there is a slider");
            if (slider == nullptr) return;
            depth = steps_(); const int asked = win().content().sensitivity; const float y = (float) slider->getHeight() / 2;
            // its width as it is at every step: with the number of slices the words beside it change, and the slider takes their room
            const auto part = [&] (float share) { return juce::Point<float> ((float) slider->getWidth() * share, y); };
            press (*slider, part (0.2f)); for (int i = 1; i <= 7; ++i) moveTo (*slider, part (0.2f + 0.1f * (float) i)); letGo (*slider, part (0.9f));
            check (win().content().sensitivity > 80 && win().content().sensitivity != asked && steps_() <= depth + 1, "sensitivity: dragged with the mouse it follows (" + std::to_string (win().content().sensitivity) + "), as one undo step at most");
        });
    }

    /** Several stages: the box of each changes its own; width before and after another stage. */
    void chain()
    {
        const std::string file = "W1 Tones.wav";
        open (file);
        now ([this] { event ("effect-add", 0, 0, "Stereo width"); event ("effect-add", 0, 0, "Stereo width"); });
        type (0, "200"); type (1, "50");
        now ([this] { const auto& e = win().content().effects; check (e.size() == 2 && e[0].width == 2.0 && e[1].width == 0.5, "two width stages: each box sets its own"); });
        playAll ("chain-200-then-50", file, "width", 100);
        type (1, "0");
        playAll ("chain-200-then-0", file, "width", 0);
        for (const bool widthFirst : { true, false })
        {
            open (file);
            now ([this, widthFirst] { for (int i = 0; i < 2; ++i) event ("effect-add", 0, 0, (i == 0) == widthFirst ? "Stereo width" : "Vintage sampler"); });
            type (widthFirst ? 0 : 1, "0");
            playAll (widthFirst ? "chain-0-vintage" : "chain-vintage-0", file, "identical", 0);
        }
        open (file);
        now ([this] { event ("effect-add", 0, 0, "Equaliser"); event ("eq-band", 0, 0, "peak 1050 6 1"); event ("effect-add", 0, 0, "Stereo width"); });
        type (1, "0");
        playAll ("chain-eq-0", file, "identical", 0);
    }

    /** The keys: a note pressed, one held while the width changes, and a slice under B. */
    void keys()
    {
        const std::string file = "W1 Tones.wav";
        open (file);
        now ([this] { model->setLoop (true); event ("effect-add", 0, 0, "Stereo width"); });
        type (0, "0");
        now ([this] { root = win().content().keys.root; win().playNote (root, 127); });
        step ("the key", [this] { return host->soundingNote() == root; });
        wait (100);
        listen ("key-0", file, "steady", 0);
        type (0, "200");
        wait (800);
        listen ("key-held-keeps-0", file, "steady", 0);   // the lead, 23 December: a held note keeps the width it was pressed with
        now ([this] { win().releaseNote (root); });
        wait (100);
        now ([this] { win().playNote (root, 127); });
        step ("the key again", [this] { return host->soundingNote() == root; });
        wait (100);
        listen ("key-again-200", file, "steady", 200);
        now ([this] { win().releaseNote (root); });
        type (0, "0");
        now ([this] { win().setKeysPlaySlices (true); win().segmented ("A \xc2\xb7 Processed")->setSelected (1, true); });
        wait (100);
        now ([this] { start(); win().playNote (root, 127); });
        wait (1700);
        keep ("slice-key-B", file, "steady-slice", 100);
        now ([this] { win().releaseNote (root); });
    }

    /** Saved, closed, opened again, and played from the main window. */
    void stored()
    {
        const std::string file = "W2 Wide Pad.wav";
        open (file);
        now ([this] { event ("effect-add", 0, 0, "Stereo width"); });
        type (0, "0");
        now ([this] { const auto why = host->saveNow(); check (! why, "the width is saved" + (why ? ": " + *why : std::string())); storedId = (std::int64_t) (juce::int64) host->tileDragDescription()["virtualId"]; check (storedId > 0, "the saved edit has an id"); });
        openStored (file);      // an original opens as a new edit (the owner's rule, D-61): the saved one is opened by its id
        now ([this] { const auto& e = win().content().effects; check (e.size() == 1 && e[0].width == 0.0, "opened again, the width is what was saved"); });
        playAll ("stored-0", file, "width", 0);
    }

    /** SV-ENG-018, ADR-0042: crop and A/B while a long sound plays. Both sides move at one speed, so the frames the device got and the frames the place moved
        on by in the source are one number at every moment, however late an exchange was. A repeated block would show as its length. */
    std::int64_t cropStart = 0, lead = 0;
    bool sideB = false;
    std::optional<std::int64_t> leadNow()
    {
        for (int tries = 0; tries < 50; ++tries)          // the position and the frames given to the device, read when no block is on its way
        {
            const auto f = tap.frames.load(); const double p = model->positionSeconds();
            juce::Thread::sleep (2);
            if (f == tap.frames.load() && p == model->positionSeconds()) return (std::int64_t) std::llround (p * 44100) + (sideB ? 0 : cropStart) - f;
        }
        return {};
    }
    void places()
    {
        open ("W7 Long Pad.wav");
        now ([this]
        {
            win().toggle ("Snap to zero crossings")->setOn (false, true);
            model->setLoop (false); renders = host->auditionRenders(); clickPlay();
        });
        step ("the long pad to play", [this] { return host->auditionRenders() > renders && host->transportPlaying(); });
        wait (1200);
        now ([this] { const auto x = leadNow(); check (x.has_value(), "places: the position can be read between two blocks"); lead = x.value_or (0); swaps = host->placedExchanges(); wrongPlaces = 0; });
        for (int k = 0; k < 40; ++k)
        {
            now ([this, k]
            {
                renders = host->auditionRenders();
                if (k % 2 == 0) { sideB = ! sideB; win().segmented ("A \xc2\xb7 Processed")->setSelected (sideB ? 1 : 0, true); }
                else if (! sideB) { cropStart = 1000 * (1 + k % 7); event ("region", cropStart, win().content().pcm->frames() - 1000 * k); event ("region-done"); }
            });
            step ("the other side or crop", [this, k] { return host->auditionRenders() > renders || (k % 2 == 1 && sideB); });
            wait (60 + 7 * k % 40);
            now ([this, k] { const auto x = leadNow(); if (! x || *x != lead) { ++wrongPlaces; std::printf ("      place %d: %s frames off\n", k, x ? std::to_string (*x - lead).c_str() : "?"); if (x) lead = *x; } });
        }
        now ([this]
        {
            check (host->placedExchanges() - swaps >= 30, "places: " + std::to_string (host->placedExchanges() - swaps) + " exchanges of crop and A/B while the sound plays");
            check (wrongPlaces == 0, "places: " + std::to_string (wrongPlaces) + " of them repeated or left out a frame");
            clickStop();
        });
        now ([this] { host.reset(); });
    }

    void mono()
    {
        open ("W6 One Channel.wav");
        now ([this]
        {
            event ("effect-add", 0, 0, "Stereo width");
            const auto n = win().standingNotice();
            check (n.find ("stereo width") != std::string::npos && n.find ("ORIGINAL") != std::string::npos, "one channel: width is refused by name: " + n);
            check (! win().button ("Export")->isAvailable(), "one channel: nothing is exported as if it were widened");
        });
        now ([this] { host.reset(); });
    }

    struct Step { std::string name; std::function<bool()> run; };
    std::filesystem::path out;
    std::function<void (int)> done;
    std::ofstream list;
    selftest::HeldWindows system;
    Tap tap;                               // outlives the model, whose device thread writes it
    std::unique_ptr<AppModel> model;
    std::unique_ptr<EditorHost> host;
    std::deque<Step> steps;
    juce::Point<float> from;
    juce::uint32 since = 0;
    int ticks = 0, failures = 0, renders = 0, blocksAt = 0, root = 60, depth = 0, asked = 0, drawn = 0, swaps = 0, wrongPlaces = 0;
    double value0 = 0, tickBefore = 0, longestTick = 0, at = 0;
    std::clock_t cpu = 0;
    float dy = 0;
    bool opened = false, writing = false;
};

} // namespace sv::gui
