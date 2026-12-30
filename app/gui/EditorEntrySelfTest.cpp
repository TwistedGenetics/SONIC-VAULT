#include "EditorEntrySelfTest.h"
#include "GroupsPanel.h"
#include "Organisation.h"
#include "Panels.h"
#include "SelfTestWindow.h"
#include "StorageInfo.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include <atomic>
#include <cmath>
#include <complex>
#include <cstdio>
#include <fstream>
#include <map>
#include <thread>
#include <typeinfo>

namespace sv::gui {
namespace fs = std::filesystem;
using W = editor::gui::EditorWindowA;

namespace {
constexpr double pi = 3.14159265358979323846;
/** A sound with a strong side: one tone in the middle, another as loud in the side. Nothing clips at 200 %. */
struct Tones { const char* file; double middle, side; };
constexpr Tones wide { "Wide Tones.wav", 441, 1050 }, other { "Other Tones.wav", 315, 1575 };
constexpr double level = 0.2;

/** D-63: left and right share nothing. Made by tests/dsp/width/make_retest_sound.py into OUTDIR/fixture before this test runs; the owner's retest has the same file. */
constexpr const char* apart = "SONIC-VAULT Width Test.wav";
constexpr const char* noise = "Wide Noise.wav";                  // left and right independent: middle and side equally strong

void writeTones (const fs::path& file, const Tones& t)            // middle 0: the noise
{
    std::uint32_t seed = 62;
    auto random = [&] { seed = seed * 1664525u + 1013904223u; return level * ((double) (seed >> 8) / 8388608.0 - 1.0); };
    constexpr std::uint32_t frames = 84000;                       // whole periods of all four tones
    std::string data;
    auto put = [&] (std::uint32_t v, int n) { for (int i = 0; i < n; ++i) data += (char) (v >> (8 * i) & 255); };
    data += "RIFF"; put (36 + frames * 6, 4); data += "WAVEfmt "; put (16, 4); put (1, 2); put (2, 2); put (44100, 4); put (44100 * 6, 4); put (6, 2); put (24, 2);
    data += "data"; put (frames * 6, 4);
    for (std::uint32_t i = 0; i < frames; ++i)
    {
        const double m = t.middle == 0 ? random() : level * std::sin (2 * pi * t.middle * i / 44100), s = t.middle == 0 ? random() : level * std::sin (2 * pi * t.side * i / 44100);
        for (const double v : { m + s, m - s }) put ((std::uint32_t) (std::int32_t) std::lround (v * 8388607), 3);
    }
    fs::create_directories (file.parent_path());
    std::ofstream (file, std::ios::binary) << data;
}
/** 24 bit, two channels, 2 s at 44.1 kHz: for the notice at the width. */
void writePair (const fs::path& file, const std::function<double (int)>& l, const std::function<double (int)>& r, bool one = false)
{
    constexpr std::uint32_t frames = 88200;
    const std::uint32_t ch = one ? 1 : 2;
    std::string d;
    auto put = [&] (std::uint32_t v, int n) { for (int i = 0; i < n; ++i) d += (char) (v >> (8 * i) & 255); };
    d += "RIFF"; put (36 + frames * 3 * ch, 4); d += "WAVEfmt "; put (16, 4); put (1, 2); put (ch, 2); put (44100, 4); put (44100 * 3 * ch, 4); put (3 * ch, 2); put (24, 2);
    d += "data"; put (frames * 3 * ch, 4);
    for (int i = 0; i < (int) frames; ++i) for (std::uint32_t c = 0; c < ch; ++c) put ((std::uint32_t) (std::int32_t) std::lround ((c == 0 ? l (i) : r (i)) * 8388607), 3);
    std::ofstream (file, std::ios::binary) << d;
}
/** What the notice must say of each file: the words it must have; empty: no notice. */
struct Kind { const char* file; const char* words; };
constexpr Kind kinds[] = { { "Twin Channels.wav", "The source region is mono" }, { "Nearly Mono.wav", "Very little stereo in the source region: the side is 40 dB below the middle" }, { "Above the Limit.wav", "" },
                           { "Independent Pair.wav", "" }, { "Left Only.wav", "" }, { "Opposite Pair.wav", "" }, { "Nothing at All.wav", "" }, { "Very Quiet Wide.wav", "" }, { "Very Quiet Narrow.wav", "Very little stereo" } };
constexpr const char* halves = "Mono Then Wide.wav";
constexpr const char* single = "Single Channel.wav";
void writeKinds (const fs::path& lib)
{
    auto a = [] (int i) { return 0.3 * std::sin (2 * pi * 441 * i / 44100); };
    auto b = [] (int i) { return 0.3 * std::sin (2 * pi * 1050 * i / 44100); };
    auto pair = [&] (const char* f, double loud, double side) { writePair (lib / f, [=] (int i) { return loud * (a (i) + side * b (i)); }, [=] (int i) { return loud * (a (i) - side * b (i)); }); };
    auto none = [] (int) { return 0.0; };
    writePair (lib / "Twin Channels.wav", a, a);
    pair ("Nearly Mono.wav", 1, 0.01);
    pair ("Above the Limit.wav", 1, 0.0316228);                                   // -30 dB: one above the limit
    writePair (lib / "Independent Pair.wav", a, b);
    writePair (lib / "Left Only.wav", a, none);
    writePair (lib / "Opposite Pair.wav", a, [=] (int i) { return -a (i); });
    writePair (lib / "Nothing at All.wav", none, none);
    pair ("Very Quiet Wide.wav", 0.001, 0.7);
    pair ("Very Quiet Narrow.wav", 0.01, 0.01);
    writePair (lib / halves, [=] (int i) { return a (i) + (i < 44100 ? 0 : 0.7 * b (i)); }, [=] (int i) { return a (i) - (i < 44100 ? 0 : 0.7 * b (i)); });
    writePair (lib / single, a, a, true);
}
std::string bytesOf (const fs::path& p) { std::ifstream f (p, std::ios::binary); return { std::istreambuf_iterator<char> (f), std::istreambuf_iterator<char>() }; }
} // namespace

struct EditorEntrySelfTest::Impl
{
    struct Tap { std::vector<float> data = std::vector<float> (48000 * 2 * 10); std::atomic<std::size_t> used { 0 }; std::atomic<bool> on { false }; std::atomic<int> blocks { 0 }, channels { 2 }; std::atomic<std::size_t> changedAt { 0 }; int before = 0; };
    /** What the device got, from the two tones of a file: the side as a share of the original's, in percent. */
    struct Heard { bool silent = true; double middle = 0, width = 0; std::string text; };

    fs::path out;
    MakeWindow make;
    std::function<void (int)> done;
    Tap tap;                                     // outlives the model, whose device thread writes it
    std::unique_ptr<AppModel> m;
    SaveAndAddSelfTest::Window w;
    std::ofstream list, wideList;
    int checks = 0, failures = 0, notRun = 0;
    double rate = 44100;
    std::atomic<bool> stopping { false };
    std::thread worker;
    selftest::HeldWindows system;
    selftest::Hand mouse;
    bool stepRunning = false;
    juce::int64 clock = 0;
    std::string where;

    // ---- the worker's side, as in SaveAndAddSelfTest -----------------------------------------------------------------------
    void on (std::function<void()> f)
    {
        if (stopping) return;
        auto ready = std::make_shared<juce::WaitableEvent>();
        auto changed = std::make_shared<bool> (false);               // the order of the windows: the display is waited for before the next step (run 286)
        juce::MessageManager::callAsync ([this, f = std::move (f), ready, changed] { { const selftest::OneStep one (stepRunning); if (one.alone()) f(); else check (false, one.fault); } *changed = selftest::LateOrder::orderChanged(); ready->signal(); });
        while (! ready->wait (50)) if (stopping) return;
        if (*changed) selftest::displayFollows ([this] (std::function<void()> g) { on (std::move (g)); }, stopping);
    }
    bool until (const std::function<bool()>& f, const std::string& what, int ms = 20000)
    {
        for (int waited = 0; waited < ms && ! stopping; waited += 15)
        {
            auto r = std::make_shared<bool> (false);
            on ([f, r] { *r = f(); });
            if (*r) return true;
            juce::Thread::sleep (15);
        }
        check (false, where + "waited " + std::to_string (ms / 1000) + " s for " + what);
        return false;
    }
    void check (bool ok, const std::string& what)
    {
        std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
        std::fflush (stdout);
        ++checks;
        if (! ok) ++failures;
    }
    void pause (int ms) { juce::Thread::sleep (ms); }
    void bring (std::function<selftest::Target()> t)
    {
        const auto leftover = selftest::bringThere ([this] (std::function<void()> f) { on (std::move (f)); }, t, stopping);
        if (! leftover.empty()) on ([&] { check (false, leftover); });
    }
    void keyboard (std::function<juce::Component*()> window) { selftest::needKeyboard ([this] (std::function<void()> f) { on (std::move (f)); }, window, stopping); }
    void keyboardMain() { keyboard ([this]() -> juce::Component* { return w.window.get(); }); }
    void keyboardEditor() { keyboard ([this]() -> juce::Component* { return ew().getTopLevelComponent(); }); }

    // ---- hands
    void event (juce::Component& c, juce::Point<float> p, int mods)
    {
        clock = std::max (clock + 12, juce::Time::currentTimeMillis());
        auto* top = c.getTopLevelComponent();
        const bool goes = mouse.goes (*top, top->getLocalPoint (&c, p), juce::ModifierKeys (mods).isAnyMouseButtonDown());
        if (auto* peer = top->getPeer(); peer != nullptr && goes)
            peer->handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, top->getLocalPoint (&c, p), juce::ModifierKeys (mods),
                                    juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation, clock);
    }
    static constexpr int left = juce::ModifierKeys::leftButtonModifier;
    void click (juce::Component& c, juce::Point<float> p, int times = 1)
    {
        clock = std::max (clock, juce::Time::currentTimeMillis()) + 1000;
        juce::Component::SafePointer<juce::Component> safe (&c);
        for (int i = 0; i < times && safe != nullptr; ++i) { event (c, p, 0); event (c, p, left); if (safe != nullptr) event (c, p, 0); }
    }
    void click (juce::Component& c) { click (c, selftest::placeOn (c).value_or (c.getLocalBounds().toFloat().getCentre())); }
    void key (juce::Component& in, juce::KeyPress k) { if (auto* p = in.getTopLevelComponent()->getPeer()) (void) p->handleKeyPress (k); }
    void picture (const std::string& name)
    {
        auto& c = editor() != nullptr && ! editor()->docked() ? (juce::Component&) ew() : (juce::Component&) *w.main;
        const auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
        juce::File file (juce::String::fromUTF8 (pathToUtf8 (out / name).c_str()));
        file.deleteFile();
        juce::FileOutputStream f (file);
        std::printf ("%s %s\n", f.openedOk() && juce::PNGImageFormat().writeImageToStream (img, f) ? "rendered" : "COULD NOT RENDER", name.c_str());
    }

    // ---- ears: what the device is given for `ms` from now
    Heard listen (const std::string& name, const Tones& t, const std::string& expected, int ms = 1100)
    {
        tap.used = 0; tap.on = true;
        pause (ms);
        tap.on = false;
        const int seen = tap.blocks;
        while (tap.blocks <= seen && ! stopping) pause (2);
        const std::size_t n = tap.used / 2;
        {
            std::ofstream f (out / "cap" / (name + ".f32"), std::ios::binary);
            f.write (reinterpret_cast<const char*> (tap.data.data()), (std::streamsize) (n * 2 * sizeof (float)));
            list << name << '\t' << rate << '\t' << tap.channels << '\t' << t.middle << '\t' << t.side << '\t' << expected << '\n' << std::flush;
        }
        auto tone = [&] (std::size_t at, double hz, double a, double b)
        {
            constexpr std::size_t len = 8192;
            std::complex<double> sum; double norm = 0;
            for (std::size_t i = 0; i < len; ++i)
            {
                const double h = 0.5 - 0.5 * std::cos (2 * pi * (double) i / len), x = a * tap.data[2 * (at + i)] + b * tap.data[2 * (at + i) + 1];
                sum += h * x * std::polar (1.0, -2 * pi * hz * (double) i / rate); norm += h;
            }
            return 2 * std::abs (sum) / norm;
        };
        std::vector<double> mid, side;
        const bool one = tap.channels == 1;       // what one channel gets: both tones would show in it
        for (std::size_t at = 0; at + 8192 <= n; at += 4096)
        {
            mid.push_back (one ? tone (at, t.middle, 1, 0) : tone (at, t.middle, 0.5, 0.5));
            side.push_back (one ? tone (at, t.side, 1, 0) : tone (at, t.side, 0.5, -0.5));
        }
        std::sort (mid.begin(), mid.end()); std::sort (side.begin(), side.end());
        Heard h;
        if (mid.empty()) { h.text = "no capture"; return h; }
        h.middle = mid[mid.size() / 2] / level;
        h.width = 100 * side[side.size() / 2] / level;
        h.silent = mid.back() < 1e-4 && side.back() < 1e-4;
        char s[160];
        if (h.silent) std::snprintf (s, sizeof s, "the device got silence");
        else std::snprintf (s, sizeof s, "the device got the middle at %.3f of the original's and the side at %.1f %%", h.middle, h.width);
        h.text = s;
        std::printf ("HEARD %s: %s (volume %.2f)\n", (where + name).c_str(), s, (double) m->getVolume());
        return h;
    }
    static bool isWidth (const Heard& h, double percent) { return ! h.silent && std::abs (h.middle - 1) < 0.02 && std::abs (h.width - percent) < 2; }

    /** The truly wide sound: kept for tests/dsp/width/measure_independent.py, which judges every sample. Here: heard at all, and at 0 % the same left and right. */
    void keep (const std::string& name, const std::string& want, int ms, std::function<void()> meanwhile = {})
    {
        tap.used = 0; tap.changedAt = 0; tap.on = true;
        const int before = tap.channels;
        if (meanwhile) meanwhile(); else pause (ms);
        tap.on = false;
        const int seen = tap.blocks;
        while (tap.blocks <= seen && ! stopping) pause (2);
        const std::size_t n = tap.used / 2;
        std::ofstream f (out / "cap" / (name + ".f32"), std::ios::binary);
        f.write (reinterpret_cast<const char*> (tap.data.data()), (std::streamsize) (n * 2 * sizeof (float)));
        wideList << name << '\t' << (before != tap.channels ? std::to_string (before) + "-" + std::to_string (tap.channels) + "@" + std::to_string (tap.changedAt) : std::to_string (before)) << '\t' << want << '\n' << std::flush;
        float most = 0, apartMost = 0;
        for (std::size_t i = 0; i < n; ++i) { most = std::max (most, std::abs (tap.data[2 * i])); apartMost = std::max (apartMost, std::abs (tap.data[2 * i] - tap.data[2 * i + 1])); }
        if (want == "silence") { check (most < 1e-4f, where + name + ": the device got silence"); return; }
        check (most > 0.01f, where + name + ": the device got the sound");
        if (before == 2 && tap.channels == 2) check (want == "width 0" ? apartMost == 0.0f : apartMost > 0.05f, where + name + ": left and right " + (want == "width 0" ? "are the same, sample for sample" : "differ") + " (by " + std::to_string (apartMost) + " at most)");
    }

    // ---- the app
    EditorHost* editor() { auto v = w.editors(); return v.empty() ? nullptr : v.back(); }
    W& ew() { return editor()->editorWindow(); }
    Browser& browser (ListId l) { return l == ListId::groups ? w.main->groupsBrowser() : w.main->browser(); }
    AuditionBar& bar()
    {
        for (auto* c : w.main->getChildren()) if (auto* b = dynamic_cast<AuditionBar*> (c)) return *b;
        std::abort();
    }
    int rowNamed (ListId l, const std::string& part)
    {
        const AppModel::ListScope here (*m, l);
        for (int i = 0; i < (int) m->resultCount(); ++i) if (const auto* r = m->row (i); r != nullptr && r->filename.find (part) != std::string::npos) return i;
        return -1;
    }
    juce::Point<float> rowPlace (ListId l, const std::string& part) { auto& b = browser (l); return b.boundsOfRow (rowNamed (l, part)).toFloat().getIntersection (b.getLocalBounds().toFloat()).getCentre(); }
    void clickRow (ListId l, const std::string& part, int times)
    {
        if (! until ([&] { return rowNamed (l, part) >= 0; }, "the row " + part)) return;
        on ([&] { w.window->toFront (true); });
        // D-63: the list has more rows than fit: the row is brought into view with the wheel over the list, as a person does
        on ([&]
        {
            auto& c = browser (l);
            auto* top = c.getTopLevelComponent();
            for (int i = 0; i < 200; ++i)
            {
                const auto r = c.boundsOfRow (rowNamed (l, part));
                const bool above = r.getY() < 90, below = r.getBottom() > (float) c.getHeight() - 14;
                if (! above && ! below) return;
                const double was = c.scrollPosition();
                juce::MouseWheelDetails d {};
                d.deltaY = above ? 0.1f : -0.1f;
                clock = std::max (clock + 12, juce::Time::currentTimeMillis());
                if (auto* peer = top->getPeer()) peer->handleMouseWheel (juce::MouseInputSource::InputSourceType::mouse, top->getLocalPoint (&c, c.getLocalBounds().getCentre().toFloat()), clock, d);
                if (c.scrollPosition() == was) return;             // at an end
            }
        });
        bring ([&] { return selftest::Target { &browser (l), rowPlace (l, part) }; });
        on ([&] { click (browser (l), rowPlace (l, part), times); });
    }
    void openByDoubleClick (ListId l, const std::string& part)
    {
        clickRow (l, part, 2);
        (void) until ([&] { return editor() != nullptr; }, "the editor");
    }
    void addWidth() { on ([&] { ew().onEvent ({ "effect-add", 0, 0, "Stereo width" }); check (ew().content().effects.size() == 1 && ew().standingNotice().empty(), where + "the edit has a stereo width"); }); }
    void typeWidth (const std::string& percent)
    {
        on ([&] { ew().openParameters ("fx0"); check (ew().parameterBody().typeInto ("width", percent), where + "the width box takes " + percent + " %"); });
        pause (700);
    }
    /** On a small display the open width box may lie below the display's edge: the rack is scrolled with the wheel, as a person does. */
    void scrollToWidthBox()
    {
        for (int i = 0; i < 20; ++i)
        {
            auto there = std::make_shared<bool> (true);
            on ([&, there]
            {
                auto& b = ew().parameterBody();
                auto* top = b.getTopLevelComponent();
                if (selftest::reached (*top, top->getLocalPoint (&b, widthBox()))) return;
                *there = false;
                juce::MouseWheelDetails d { 0, -0.1f, false, false, false };
                clock = std::max (clock + 12, juce::Time::currentTimeMillis());
                const auto over = juce::Point<float> ((float) ew().getWidth() - 60, 300);          // a place on the rack
                if (auto* peer = top->getPeer()) peer->handleMouseWheel (juce::MouseInputSource::InputSourceType::mouse, top->getLocalPoint (&ew(), over), clock, d);
            });
            if (*there) return;
            pause (30);
        }
    }
    juce::Point<float> widthBox() { return ew().parameterBody().cell ("width")->bounds.getCentre(); }
    void reach (juce::Component& c, juce::Point<float> at) { keyboardEditor(); bring ([&c, at] { return selftest::Target { &c, at }; }); }
    void playInEditor() { reach (ew().transportView(), { 23.f, 21.f }); on ([&] { click (ew().transportView(), { 23.f, 21.f }); }); (void) until ([&] { return editor()->transportPlaying(); }, "the editor's Play"); pause (150); }
    void stopInEditor() { reach (ew().transportView(), { 75.f, 21.f }); on ([&] { click (ew().transportView(), { 75.f, 21.f }); }); pause (150); }
    void quiet() { on ([&] { m->stop(); }); pause (150); }
    void closeEditor()
    {
        std::size_t left = 0;
        on ([&] { auto* e = editor(); if (e == nullptr) return; left = w.editors().size() - 1; e->giveUpDock(); e->onClosed (e); });
        (void) until ([&] { return w.editors().size() == left; }, "the editor to close");
        quiet();
    }
    void start (double deviceRate = 44100, int channels = 2)
    {
        AppModel::Options o;
        o.database = out / "data" / "library.sqlite"; o.peaks = out / "data" / "peaks.sqlite";
        o.audio = false; o.simulatedAudio = true; o.watchFolders = false; o.autoUpdate = false;
        o.simulatedRate = rate = deviceRate; o.simulatedChannels = channels; tap.channels = channels;
        o.outputTapForTests = [this] (const float* const* x, int n, int frames)
        {
            if (tap.on)
            {
                auto at = tap.used.load();
                if (at > 0 && n != tap.before) tap.changedAt = at / 2;          // the first frame of another number of channels
                tap.before = n;
                for (int i = 0; i < frames && at + 1 < tap.data.size(); ++i) { tap.data[at++] = x[0][i]; tap.data[at++] = n > 1 ? x[1][i] : 0.0f; }
                tap.used = at;
            }
            ++tap.blocks;
        };
        m = std::make_unique<AppModel> (o);
        m->setOrganisationSidebar (true);
        w = make (*m, juce::File (juce::String::fromUTF8 (pathToUtf8 (out / "data" / "settings.xml").c_str())));
        m->setVolume (1.0f);
        w.window->setTopLeftPosition (selftest::usableDisplay().getPosition()); w.window->setSize (1720, 1040); selftest::HeldWindows::hold (*w.window);
    }
    void stop() { w = {}; m.reset(); }

    // ---- what is done
    void entering (bool docked);
    void barAndKeys();
    void otherWindow();
    void lateSound (bool docked);
    void fromGroups (bool docked);
    void inOrder();
    void devices();
    void independent (bool docked);
    void notices (bool docked);
    void sourceState (bool docked);
    std::string noticeText() { std::string t; for (const auto& n : ew().widthNotice()) t += (t.empty() ? "" : " | ") + n; return t; }
    void rightNotice (const std::string& what, const std::string& words);
    void files();
    void originals (bool docked);
    void twoEditors (bool docked);
    void storage();
    void smallest();
    void steps();
};

/** The owner's way: Repeat on, a double-click on a sample (the first click plays it), then the width. */
void EditorEntrySelfTest::Impl::entering (bool docked)
{
    const std::string n = docked ? "docked-" : "window-";
    on ([&] { m->setLoop (true); });
    clickRow (ListId::library, wide.file, 1);
    (void) until ([&] { return m->playing(); }, "the sample to play from the list");
    check (isWidth (listen (n + "list", wide, "width 100"), 100), where + "a click in the list plays the original");
    openByDoubleClick (ListId::library, wide.file);
    if (editor() == nullptr) return;
    on ([&] { check (editor()->docked() == docked, where + "the editor is where this part of the test wants it"); });
    pause (500);
    auto h = listen (n + "opened", wide, "silence");
    check (h.silent, where + "the editor opens stopped, with the list's sound ended: " + h.text);
    addWidth();
    for (const char* p : { "0", "200" })
    {
        typeWidth (p);
        h = listen (n + "typed-" + p, wide, std::string ("silence or width ") + p);
        check (h.silent || isWidth (h, std::atof (p)), where + "width " + p + " % typed, nothing pressed: never the original: " + h.text);
    }
    scrollToWidthBox();
    reach (ew().parameterBody(), widthBox());
    on ([&] { auto& b = ew().parameterBody(); const auto at = widthBox(); event (b, at, 0); event (b, at, left); for (int y = 20; y <= 200; y += 20) event (b, at.translated (0, (float) y), left); });
    pause (700);
    h = listen (n + "held-0", wide, "silence or width 0");
    check (h.silent || isWidth (h, 0), where + "the width box held at 0 % with the mouse: never the original: " + h.text);
    on ([&] { event (ew().parameterBody(), widthBox().translated (0, 200), 0); check (*ew().content().effects[0].width == 0.0, where + "the drag sets 0 %"); });
    pause (300);
    playInEditor();
    h = listen (n + "play-0", wide, "width 0");
    check (isWidth (h, 0), where + "Play in the editor, 0 %: " + h.text);
    on ([&] { check (m->soundText().find ("Played last: the sample editor: A, processed") != std::string::npos, where + "the report says what played last"); });
    for (const char* p : { "200", "100", "0" })
    {
        typeWidth (p);
        h = listen (n + "play-" + p + "-live", wide, std::string ("width ") + p);
        check (isWidth (h, std::atof (p)), where + p + " % while it plays: " + h.text);
    }
    stopInEditor();
    h = listen (n + "stopped", wide, "silence", 500);
    check (h.silent, where + "Stop: " + h.text);
}

/** Docked: the audition strip below the editor and the keys that the hidden list would take. The edit is at 0 % throughout. */
void EditorEntrySelfTest::Impl::barAndKeys()
{
    quiet();
    typeWidth ("0");
    on ([&] { click (bar(), bar().transportButton (0).getCentre()); });
    pause (700);
    auto h = listen ("docked-strip-play", wide, "width 0");
    check (isWidth (h, 0), where + "Play in the strip below the editor, the edit at 0 %: " + h.text);
    on ([&] { picture ("strip-play.png"); });
    typeWidth ("200");
    h = listen ("docked-strip-live-200", wide, "width 200");
    check (isWidth (h, 200), where + "and 200 % while that sounds: " + h.text);
    typeWidth ("0");
    on ([&] { click (bar(), bar().transportButton (1).getCentre()); });
    pause (200);
    h = listen ("docked-strip-stop", wide, "silence", 500);
    check (h.silent, where + "Stop in the strip: " + h.text);
    const std::pair<const char*, juce::KeyPress> keys[] = { { "Space", juce::KeyPress (juce::KeyPress::spaceKey) }, { "Return", juce::KeyPress (juce::KeyPress::returnKey) },
                                                            { "Down", juce::KeyPress (juce::KeyPress::downKey) } };
    for (const bool inEditor : { true, false })
        for (const auto& [name, k] : keys)
        {
            quiet();
            keyboardMain();
            int row = 0;
            on ([&, press = k]
            {
                if (inEditor) ew().grabKeyboardFocus(); else w.main->sidebarView().grabKeyboardFocus();
                row = m->selectedIndex();
                key (*w.main, press);
            });
            pause (700);
            h = listen (std::string ("docked-") + (inEditor ? "editor-" : "folders-") + name, wide, "silence or width 0");
            check (h.silent || isWidth (h, 0), where + name + " with the keyboard in " + (inEditor ? "the editor" : "the folder list") + ": never the original: " + h.text);
            on ([&] { check (m->selectedIndex() == row, where + name + " chooses nothing in the list that lies behind the editor"); });
        }
    quiet();
}

/** A window of its own beside the main window: a sound started in the list, then back to the editor. */
void EditorEntrySelfTest::Impl::otherWindow()
{
    quiet();
    typeWidth ("0");
    // SV-ENG-045, twice on a Mac at this step (runs 285, 286), the chosen sample unchanged: who gets the press, and what is chosen after it
    struct Watch final : juce::MouseListener
    {
        void mouseDown (const juce::MouseEvent& e) override { add ("down", e); }
        void mouseUp (const juce::MouseEvent& e) override { add ("up", e); }
        void add (const char* what, const juce::MouseEvent& e)
        {
            auto* c = e.eventComponent;
            text += std::string ("      ") + what + " at " + std::to_string (juce::Time::getMillisecondCounter() % 1000000) + " ms on " + typeid (*c).name() + " " + e.getPosition().toString().toStdString()
                    + " in \"" + c->getTopLevelComponent()->getName().toStdString() + "\"" + (c->isCurrentlyBlockedByAnotherModalComponent() ? ", BLOCKED by a question" : "") + "; chosen " + std::to_string (model->selectedId().value_or (0)) + "\n";
        }
        AppModel* model = nullptr;
        std::string text;
    } watch;
    on ([&] { watch.model = m.get(); juce::Desktop::getInstance().addGlobalMouseListener (&watch); });
    clickRow (ListId::library, other.file, 1);
    on ([&]
    {
        juce::Desktop::getInstance().removeGlobalMouseListener (&watch);
        const auto r = browser (ListId::library).boundsOfRow (rowNamed (ListId::library, other.file));
        watch.text += "      after it: row " + std::to_string (rowNamed (ListId::library, other.file)) + " at " + r.toString().toStdString() + ", chosen " + std::to_string (m->selectedId().value_or (0))
                      + ", questions open " + std::to_string (juce::ModalComponentManager::getInstance()->getNumModalComponents()) + "\n";
    });
    const auto clickedAt = juce::Time::getMillisecondCounter();
    if (! until ([&] { return m->playing(); }, "the other sample to play"))
        on ([&]        // SV-ENG-045, seen once on a Mac (run 285): what the app itself says about it
        {
            auto* f = juce::Component::getCurrentlyFocusedComponent();
            std::printf ("%s", watch.text.c_str());
            std::printf ("SV-ENG-045: %u ms since the click; app %s; main window %s, editor %s; keyboard in %s; chosen %lld\n%s\n", juce::Time::getMillisecondCounter() - clickedAt,
                         juce::Process::isForegroundProcess() ? "active" : "not active", w.window->isActiveWindow() ? "active" : "not active", editor()->isActiveWindow() ? "active" : "not active",
                         f != nullptr ? typeid (*f).name() : "nothing", (long long) m->selectedId().value_or (0), m->soundText().c_str());
        });
    auto h = listen ("window-other", other, "width 100");
    check (isWidth (h, 100), where + "with the editor open, a click in the list still plays that sample: " + h.text);
    on ([&] { editor()->toFront (true); });
    keyboardEditor();
    bring ([&] { return selftest::Target { &ew().parameterBody() }; });
    pause (300);
    h = listen ("window-back", other, "silence");
    check (h.silent, where + "back in the editor, the list's sound has ended: " + h.text);
    clickRow (ListId::library, wide.file, 1);
    (void) until ([&] { return m->playing(); }, "the sample to play from the list");
    keyboardMain();
    on ([&]
    {
        auto* f = juce::Component::getCurrentlyFocusedComponent();
        std::printf ("the keyboard is in %s, %s the main window; chosen: %lld\n", f != nullptr ? typeid (*f).name() : "nothing", f != nullptr && f->getTopLevelComponent() == w.window.get() ? "in" : "not in", (long long) m->selectedId().value_or (0));
        w.main->browser().grabKeyboardFocus();      // under Xvfb at 1024 x 768 a window that comes back has the keyboard itself, not its list (d62/editor.md, open point 1)
        key (*w.main, juce::KeyPress ('e', juce::ModifierKeys::commandModifier, 0));
    });
    pause (500);
    h = listen ("window-forward", wide, "silence");
    on ([&] { check (w.editors().size() == 1, where + "Command-E on a sample whose new edit is open opens no second editor"); });
    check (h.silent, where + "an editor that is open and is brought forward: the list's sound has ended: " + h.text);
}

/** The list's sound is still being loaded when the editor opens: held in the loader until then. */
void EditorEntrySelfTest::Impl::lateSound (bool docked)
{
    auto gate = std::make_shared<juce::WaitableEvent> (true);
    auto begun = std::make_shared<std::atomic<bool>> (false);
    on ([&]
    {
        stop();
        auto seams = std::make_shared<engine::ClipLoader::TestSeams>();
        seams->loadBegun = [gate, begun] (std::int64_t) { *begun = true; gate->wait (20000); };
        engine::ClipLoader::seamsForTests = seams;
        start();
        EditorHost::prefersWindow = ! docked;
        m->setLoop (true);
    });
    keyboardMain();
    openByDoubleClick (ListId::library, wide.file);
    if (editor() == nullptr) { gate->signal(); return; }
    check (*begun && ! m->playing(), where + "(the list's sound is still being loaded when the editor opens)");
    addWidth();
    typeWidth ("0");
    gate->signal();
    pause (900);
    auto h = listen (docked ? "docked-late" : "window-late", wide, "silence");
    check (h.silent, where + "a sound of the list that was still being loaded does not start under the editor: " + h.text);
    // and it takes nothing from the editor's own
    closeEditor();
    on ([&] { stop(); engine::ClipLoader::seamsForTests.reset(); start(); EditorHost::prefersWindow = ! docked; m->setLoop (true); });
    keyboardMain();
}

/** An edited sample, opened from its folder in Groups: the first click renders and plays it. */
void EditorEntrySelfTest::Impl::fromGroups (bool docked)
{
    const std::string n = docked ? "docked-" : "window-", folder = docked ? "Docked" : "Window";
    openByDoubleClick (ListId::library, wide.file);
    if (editor() == nullptr) return;
    addWidth();
    typeWidth ("0");
    std::int64_t node = 0;
    on ([&]
    {
        editor()->chooseNewFolder (std::nullopt, { folder + " divider", folder });
        const auto why = editor()->saveAndAddNow();
        check (! why, where + "the edit at 0 % is saved into a new folder" + (why ? ": " + *why : std::string()));
        node = m->database().scalarInt (("SELECT COALESCE(max(id), 0) FROM collection_nodes WHERE name = '" + folder + "' AND trashed_at IS NULL").c_str());
    });
    closeEditor();
    on ([&] { w.main->showInGroups (node); });
    const std::string name = "Wide Tones_edit";
    if (! until ([&] { return rowNamed (ListId::groups, name) >= 0; }, "the edited sample in its folder")) return;
    openByDoubleClick (ListId::groups, name);
    if (editor() == nullptr) return;
    on ([&] { check (editor()->openedVirtualId().has_value(), where + "a double-click in Groups opens the edited sample"); });
    pause (900);
    auto h = listen (n + "groups-opened", wide, "silence");
    check (h.silent, where + "opened from Groups, stopped: " + h.text);
    playInEditor();
    h = listen (n + "groups-0", wide, "width 0");
    check (isWidth (h, 0), where + "its saved width is what plays: " + h.text);
    typeWidth ("200");
    h = listen (n + "groups-200", wide, "width 200");
    check (isWidth (h, 200), where + "and another one while it plays: " + h.text);
    stopInEditor();
    closeEditor();
}

/** Screen 07's Play in order goes on by itself from sample to sample. */
void EditorEntrySelfTest::Impl::inOrder()
{
    quiet();
    std::int64_t node = 0;
    on ([&]
    {
        m->setLoop (false);
        node = m->database().scalarInt ("SELECT COALESCE(max(id), 0) FROM collection_nodes WHERE name = 'Docked' AND trashed_at IS NULL");
        if (node == 0) node = m->database().scalarInt ("SELECT COALESCE(max(id), 0) FROM collection_nodes WHERE name = 'Window' AND trashed_at IS NULL");
        const auto a = m->database().scalarInt ("SELECT id FROM sample_files WHERE filename = 'Wide Tones.wav'"), b = m->database().scalarInt ("SELECT id FROM sample_files WHERE filename = 'Other Tones.wav'");
        const bool ok = m->organise ("add", [&]() -> Result<void> { auto r = m->organisation().addItems (virt::NodeId { node }, { { virt::ItemRef::Kind::sample, a }, { virt::ItemRef::Kind::sample, b } }); if (! r) return r.error(); return {}; });
        check (ok, where + "(two originals in the folder)");
        w.main->showInGroups (node);
    });
    if (! until ([&] { return rowNamed (ListId::groups, other.file) >= 0; }, "the folder's rows")) return;
    std::unique_ptr<OrderPlayer> player;
    on ([&]
    {
        const AppModel::ListScope here (*m, ListId::groups);
        m->select (0, false);
        player = std::make_unique<OrderPlayer> (*m);
        player->start();
        check (player->active(), where + "(Play in order runs)");
    });
    (void) until ([&] { return m->playing(); }, "the first of the order");
    keyboardMain();
    on ([&]
    {
        std::printf ("the active list: %s, row %d, original %lld, edited %lld\n", m->activeList() == ListId::groups ? "Groups" : "the library", m->selectedIndex(), (long long) m->selectedId().value_or (0), (long long) m->selectedVirtualId().value_or (0));
        w.main->groupsBrowser().grabKeyboardFocus();
        key (*w.main, juce::KeyPress ('e', juce::ModifierKeys::commandModifier, 0));
    });
    (void) until ([&] { return editor() != nullptr; }, "the editor");
    pause (400);
    bool silent = true;
    for (int i = 0; i < 5; ++i) { const auto h = listen ("in-order-" + std::to_string (i), i % 2 ? other : wide, "silence", 1000); silent = silent && h.silent; }
    check (silent, where + "Play in order ends when the editor opens: nothing starts by itself for 5 s");
    on ([&] { check (! player->active(), where + "and it says so"); player.reset(); m->setLoop (true); });
    closeEditor();
}

/** The line about the original together with the one that names the edited versions, in the smallest window with every control. */
void EditorEntrySelfTest::Impl::smallest()
{
    where = "smallest window: ";
    openByDoubleClick (ListId::library, wide.file);
    if (editor() == nullptr) return;
    on ([&] { if (editor()->docked()) editor()->setDocked (false); editor()->setSize (W::dockedMinimumWidth, W::dockedMinimumHeight); });
    pause (300);
    on ([&]
    {
        auto& e = ew();
        check (! e.content().variations.empty(), where + "(the file has edited versions)");
        const auto line = e.variationBounds (0);
        const auto open = e.button ("Open Original")->getBounds(), store = e.button ("Storage")->getBounds(), reveal = e.button ("Reveal Original")->getBounds();
        check (! line.isEmpty() && open.getBottom() <= line.getY() && reveal.getRight() < store.getX() && store.getRight() <= e.getWidth(), where + "the buttons, and the versions below them, each have their place");
        check (e.waveform().getHeight() >= 60 && e.waveform().getBottom() <= e.button ("Play slice")->getY() && e.overviewStrip().getBottom() <= e.waveform().getY() && ! e.overviewStrip().getBounds().intersects (e.waveform().getBounds()),
               where + "overview, waveform and slices do not overlap (waveform " + std::to_string (e.waveform().getHeight()) + " high)");
        picture ("smallest.png");
    });
    closeEditor();
}

/** Approved design 4: the original file from an edit that is not saved. */
void EditorEntrySelfTest::Impl::originals (bool docked)
{
    openByDoubleClick (ListId::library, other.file);
    if (editor() == nullptr) return;
    addWidth();
    typeWidth ("0");
    quiet();
    std::string hash;
    EditorHost* first = nullptr;
    const fs::path file = out / "library" / other.file, away = out / "away.wav";
    auto press = [&] (const char* what) { on ([&, what] { auto* b = ew().button (what); check (b != nullptr && b->isShowing() && b->isAvailable(), where + what + " is there"); if (b != nullptr) click (*b); }); };
    on ([&]
    {
        first = editor();
        hash = first->document().controller().session().recipeHash();
        check (first->unsaved(), where + "(an edit that is not saved)");
        check (ew().content().lockText == "Source read-only \xc2\xb7 verified at opening", where + "the file is as the library measured it, and the window says so: " + ew().content().lockText);
        picture (docked ? "original-docked.png" : "original-window.png");
    });
    // Open Original: a new edit, and the first stays
    keyboardEditor();
    bring ([&] { return selftest::Target { ew().button ("Open Original") }; });
    press ("Open Original");
    (void) until ([&] { return w.editors().size() == 2; }, "the second editor");
    pause (300);
    on ([&]
    {
        check (w.editors().size() == 2 && editor() != first && editor()->untouched() && editor()->sampleId() == first->sampleId(), where + "Open Original starts a new edit of the same file");
        check (first->unsaved() && first->document().controller().session().recipeHash() == hash, where + "the first editor stays, with what is not saved");
        check (! m->playing(), where + "and nothing plays");
    });
    keyboardEditor();
    bring ([&] { return selftest::Target { ew().button ("Open Original") }; });
    press ("Open Original");
    pause (400);
    on ([&] { check (w.editors().size() == 2, where + "with nothing edited yet, Open Original opens no third one"); });
    on ([&] { auto* e = editor(); e->giveUpDock(); e->onClosed (e); });
    (void) until ([&] { return w.editors().size() == 1; }, "the second editor to close");
    // Locate Original: its row in the library's list
    on ([&] { const AppModel::ListScope here (*m, ListId::library); m->select (rowNamed (ListId::library, wide.file), false); m->setQueryText ("Noise"); });
    keyboardEditor();
    bring ([&] { return selftest::Target { ew().button ("Locate Original") }; });
    press ("Locate Original");
    pause (500);
    on ([&]
    {
        const AppModel::ListScope here (*m, ListId::library);
        const auto* r = m->row (m->selectedIndex());
        check (r != nullptr && r->filename == other.file, where + "Locate Original: chosen in the library's list, whatever was searched for: " + (r != nullptr ? r->filename : std::string ("nothing")));
        auto& b = w.main->browser();
        check (b.isShowing() && b.getLocalBounds().toFloat().contains (b.boundsOfRow (m->selectedIndex()).toFloat().getCentre()), where + "its row is in view");
        check (w.editors().size() == 1 && first->unsaved() && first->document().controller().session().recipeHash() == hash, where + "the editor stays open, with what is not saved");
        check (! m->playing(), where + "it is not played");
        auto* open = first->docked() ? nullptr : first;
        check (open != nullptr && open->isVisible(), where + "the editor is in a window of its own, so that the list is seen");
        const auto img = w.main->createComponentSnapshot (w.main->getLocalBounds(), true, 1.0f);
        juce::File f (juce::String::fromUTF8 (pathToUtf8 (out / (docked ? "located-docked.png" : "located-window.png")).c_str())); f.deleteFile();
        juce::FileOutputStream s (f); juce::PNGImageFormat().writeImageToStream (img, s);
    });
    // Reveal Original: the file itself; and when it is not there, why
    auto shown = std::make_shared<std::string>();
    on ([&] { first->revealFile = [shown] (const juce::File& f) { *shown = f.getFullPathName().toStdString(); }; });
    keyboardEditor();
    bring ([&] { return selftest::Target { ew().button ("Reveal Original") }; });
    press ("Reveal Original");
    (void) until ([&] { return ! shown->empty(); }, "the Finder to be asked");
    check (fs::path (*shown) == file, where + "Reveal Original in Finder asks for the original file");
    fs::rename (file, away);
    shown->clear();
    press ("Reveal Original");
    pause (600);
    on ([&]
    {
        check (shown->empty() && ew().refusalShown().find ("was not found where the library expects it") != std::string::npos, where + "a file that is gone is not looked for in vain: " + ew().refusalShown());
        picture (docked ? "original-missing-docked.png" : "original-missing-window.png");
    });
    press ("Open Original");
    (void) until ([&] { return juce::ModalComponentManager::getInstance()->getModalComponent (0) != nullptr; }, "the reason");
    on ([&]
    {
        auto* a = dynamic_cast<juce::AlertWindow*> (juce::ModalComponentManager::getInstance()->getModalComponent (0));
        check (a != nullptr && a->getName().contains ("Could not open the sample editor"), where + "Open Original says that it cannot, and why");
        check (w.editors().size() == 1 && first->unsaved(), where + "and the edit stays");
        if (a != nullptr) a->exitModalState (0);
    });
    fs::rename (away, file);
    // a file whose audio is no longer what the library measured
    closeEditor();
    const auto bytes = bytesOf (file);
    { auto changed = bytes; for (std::size_t i = 50000; i < 53000; ++i) changed[i] = (char) (changed[i] ^ 0x10); std::ofstream (file, std::ios::binary) << changed; }
    openByDoubleClick (ListId::library, other.file);
    on ([&] { if (editor() != nullptr) check (ew().content().lockText.find ("has changed") != std::string::npos, where + "a file that has changed since is never called unchanged: " + ew().content().lockText); });
    closeEditor();
    { std::ofstream (file, std::ios::binary) << bytes; }
    // a MIDI key that is held while the editor opens is not a note for it
    on ([&] { m->midiNotes().noteOn (1, 60, 100); });
    openByDoubleClick (ListId::library, wide.file);
    pause (500);
    auto h = listen (docked ? "docked-midi-held" : "window-midi-held", wide, "silence", 700);
    check (h.silent, where + "a MIDI key held while the editor opens: " + h.text);
    on ([&] { m->midiNotes().noteOff (1, 60); });
    pause (100);
    on ([&] { m->midiNotes().noteOn (1, 60, 127); });
    pause (400);
    h = listen (docked ? "docked-midi-again" : "window-midi-again", wide, "width 100");
    check (isWidth (h, 100), where + "pressed again, it plays: " + h.text);
    on ([&] { m->midiNotes().noteOff (1, 60); });
    closeEditor();
}

/** Two editors: opening one, or asking for one, ends every sound; going from one window to the other ends nothing. */
void EditorEntrySelfTest::Impl::twoEditors (bool docked)
{
    const std::string n = docked ? "docked-two-" : "window-two-";
    openByDoubleClick (ListId::library, wide.file);
    if (editor() == nullptr) return;
    addWidth();
    typeWidth ("0");
    playInEditor();
    EditorHost* first = editor();
    check (isWidth (listen (n + "first", wide, "width 0"), 0), where + "the first editor plays its edit at 0 %");
    reach (*ew().button ("Open Original"), ew().button ("Open Original")->getLocalBounds().toFloat().getCentre());
    on ([&] { click (*ew().button ("Open Original")); });
    if (! until ([&] { return w.editors().size() == 2; }, "the second editor")) return;
    pause (400);
    auto h = listen (n + "opened", wide, "silence");
    check (h.silent, where + "Open Original while the first editor plays: every sound ends: " + h.text);
    addWidth();
    typeWidth ("200");
    h = listen (n + "typed", wide, "silence or width 200");
    check (h.silent || isWidth (h, 200), where + "the second's width is moved: never the first editor's sound: " + h.text);
    playInEditor();
    EditorHost* second = editor();
    auto to = [&] (EditorHost* e)
    {
        on ([&] { e->editorWindow().getTopLevelComponent()->toFront (true); });
        keyboard ([e]() -> juce::Component* { return e->editorWindow().getTopLevelComponent(); });
        on ([&] { e->editorWindow().grabKeyboardFocus(); });
        pause (400);
    };
    to (first);
    h = listen (n + "to-first", wide, "width 200");
    check (isWidth (h, 200), where + "going to the first editor's window ends nothing: " + h.text);
    to (second);
    h = listen (n + "back", wide, "width 200");
    check (isWidth (h, 200), where + "nor going back: " + h.text);
    // the first asks for a render and, before it is ready, the other is asked for
    on ([&] { m->stop(); });
    pause (100);
    on ([&] { first->editorWindow().transportView().onPlay (true); second->enter(); });
    pause (900);
    h = listen (n + "pending", wide, "silence");
    check (h.silent, where + "a sound the first editor was still rendering does not start under the one asked for: " + h.text);
    // an open editor asked for again
    on ([&] { first->editorWindow().transportView().onPlay (true); });
    (void) until ([&] { return first->transportPlaying(); }, "the first editor to play");
    on ([&] { second->enter(); });
    pause (300);
    h = listen (n + "asked", wide, "silence");
    check (h.silent, where + "an open editor asked for again: every sound ends, the other editor's too: " + h.text);
    closeEditor();
    closeEditor();
}

/** What is kept where: said as it is, and nothing touched. */
void EditorEntrySelfTest::Impl::storage()
{
    where = "storage: ";
    auto listing = [&] { std::map<std::string, std::uintmax_t> l; for (const auto& e : fs::recursive_directory_iterator (out / "dragged")) if (e.is_regular_file()) l[pathToUtf8 (e.path())] = e.file_size(); return l; };
    const auto before = listing();
    std::uintmax_t bytes = 0;
    for (const auto& [p, n] : before) bytes += n;
    openByDoubleClick (ListId::library, wide.file);
    if (editor() == nullptr) return;
    on ([&] { editor()->dragFolder = out / "dragged"; });
    keyboardEditor();
    bring ([&] { return selftest::Target { ew().button ("Storage") }; });
    on ([&] { click (*ew().button ("Storage")); });
    juce::Component::SafePointer<StoragePanel> panel;
    (void) until ([&]
    {
        for (int i = juce::TopLevelWindow::getNumTopLevelWindows(); --i >= 0;)
            if (auto* d = dynamic_cast<juce::DialogWindow*> (juce::TopLevelWindow::getTopLevelWindow (i))) if (auto* p = dynamic_cast<StoragePanel*> (d->getContentComponent())) panel = p;
        return panel != nullptr && panel->figures().has_value();
    }, "the storage window");
    if (panel == nullptr) return;
    on ([&]
    {
        const auto& f = *panel->figures();
        const auto text = panel->text();
        check (f.draggedFiles == before.size() && f.draggedBytes == bytes && ! before.empty(), where + std::to_string (before.size()) + " dragged files, " + std::to_string (bytes) + " bytes: counted as they are");
        check (text.contains (juce::String::fromUTF8 (pathToUtf8 (m->databaseFile()).c_str())) && text.contains (juce::String::fromUTF8 (pathToUtf8 (out / "dragged").c_str())), where + "both places are named in full");
        check (f.databaseBytes >= fs::file_size (m->databaseFile()) && f.editedSamples == m->database().scalarInt ("SELECT count(*) FROM virtual_samples WHERE trashed_at IS NULL"), where + "the library file's size and " + std::to_string (f.editedSamples) + " edited samples");
        std::vector<std::string> asked;
        panel->revealFile = [&] (const juce::File& file) { asked.push_back (file.getFullPathName().toStdString()); };
        panel->showDatabase.onClick(); panel->showDragged.onClick();
        check (panel->showDragged.isEnabled() && asked.size() == 2 && fs::path (asked[0]) == m->databaseFile() && fs::path (asked[1]) == out / "dragged", where + "each button shows its own place in the Finder");
        const auto b = panel->getScreenBounds();
        const auto d = selftest::usableDisplay();
        check (b.getWidth() <= d.getWidth() && b.getHeight() + selftest::titleBar <= d.getHeight(), where + "the window fits this display (" + b.toString().toStdString() + ")");
        const auto img = panel->createComponentSnapshot (panel->getLocalBounds(), true, 1.0f);
        juce::File file (juce::String::fromUTF8 (pathToUtf8 (out / "storage.png").c_str())); file.deleteFile();
        juce::FileOutputStream s (file); juce::PNGImageFormat().writeImageToStream (img, s);
    });
    on ([&] { if (auto* d = panel->findParentComponentOfClass<juce::DialogWindow>()) d->exitModalState (0); });
    (void) until ([&] { return panel == nullptr; }, "the storage window to close");
    check (listing() == before, where + "nothing in the folder is changed or deleted");
    closeEditor();
    // Audio, MIDI and Preferences has the same window behind its button
    on ([&] { if (auto* menu = dynamic_cast<juce::MenuBarModel*> (w.window.get())) menu->menuItemSelected (7, 0); });
    juce::Component::SafePointer<juce::DialogWindow> preferences;
    juce::TextButton* button = nullptr;
    (void) until ([&]
    {
        for (int i = juce::TopLevelWindow::getNumTopLevelWindows(); --i >= 0;)
            if (auto* d = dynamic_cast<juce::DialogWindow*> (juce::TopLevelWindow::getTopLevelWindow (i)); d != nullptr && d->getContentComponent() != nullptr)
                for (auto* c : d->getContentComponent()->getChildren())
                    if (auto* b = dynamic_cast<juce::TextButton*> (c); b != nullptr && b->getButtonText().startsWith ("Storage")) { preferences = d; button = b; }
        return button != nullptr;
    }, "Storage in the preferences");
    if (preferences == nullptr) return;
    on ([&]
    {
        auto& c = *preferences->getContentComponent();
        const auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
        juce::File file (juce::String::fromUTF8 (pathToUtf8 (out / "preferences.png").c_str())); file.deleteFile();
        juce::FileOutputStream f (file); juce::PNGImageFormat().writeImageToStream (img, f);
        button->onClick();
    });
    (void) until ([&]
    {
        panel = nullptr;
        for (int i = juce::TopLevelWindow::getNumTopLevelWindows(); --i >= 0;)
            if (auto* d = dynamic_cast<juce::DialogWindow*> (juce::TopLevelWindow::getTopLevelWindow (i))) if (auto* p = dynamic_cast<StoragePanel*> (d->getContentComponent())) panel = p;
        return panel != nullptr && panel->figures().has_value();
    }, "the storage window from the preferences");
    on ([&]
    {
        check (panel != nullptr && panel->text().contains (juce::String::fromUTF8 (pathToUtf8 (draggedAudioFolder()).c_str())), where + "the preferences open it too, with the app's own folder for dragged audio");
        if (panel != nullptr) if (auto* d = panel->findParentComponentOfClass<juce::DialogWindow>()) d->exitModalState (0);
    });
    pause (200);
    on ([&] { if (preferences != nullptr) preferences->exitModalState (0); });
    pause (200);
}

/** The notice as it is on the screen: its words, in the body under the box, inside the rack and large. No words wanted: no notice at all. */
void EditorEntrySelfTest::Impl::rightNotice (const std::string& what, const std::string& words)
{
    (void) until ([&] { return ew().sideMeasured(); }, "the side to be measured: " + what);
    on ([&]
    {
        const auto said = noticeText();
        const auto* cell = ew().parameterBody().cell ("width-notice");
        check (words.empty() ? said.empty() && cell == nullptr : said.find (words) != std::string::npos && cell != nullptr, where + what + ": " + (said.empty() ? std::string ("no notice") : said));
        if (cell == nullptr) return;
        auto& body = ew().parameterBody();
        const auto b = cell->bounds;
        std::string shown = juce::String::fromUTF8 (cell->text.c_str()).replace ("\n", " ").toStdString();
        bool all = true;
        for (const auto& n : ew().widthNotice()) all = all && shown.find (n) != std::string::npos;
        check (all, where + what + ": every word of it is in the lines drawn");
        check (body.isShowing() && b.getY() >= body.cell ("width")->bounds.getBottom() && b.getBottom() <= (float) body.getHeight() && b.getRight() <= (float) body.getWidth(), where + what + ": it has its place below the box");
    });
}

/** D-63 (R06-07): mono, very little stereo, and everything that is neither. */
void EditorEntrySelfTest::Impl::notices (bool docked)
{
    const std::string n = docked ? "notice-docked-" : "notice-window-";
    where = docked ? "notice, docked: " : "notice, own window: ";
    for (const auto& k : kinds)
    {
        openByDoubleClick (ListId::library, k.file);
        if (editor() == nullptr) return;
        on ([&] { check (noticeText().empty() && ! ew().sideMeasured(), where + std::string (k.file) + ": without a width nothing is measured and nothing said"); });
        addWidth();
        on ([&] { ew().openParameters ("fx0"); });
        rightNotice (k.file, k.words);
        if (std::string (k.words).empty()) { closeEditor(); continue; }
        scrollToWidthBox();
        pause (100);
        on ([&] { picture (n + juce::String (k.file).upToFirstOccurrenceOf (".", false, false).replaceCharacter (' ', '-').toLowerCase().toStdString() + ".png"); });
        // the notice takes nothing away: a width is set as before, and a click on the notice does nothing
        typeWidth ("150");
        on ([&]
        {
            auto& body = ew().parameterBody();
            const auto at = body.cell ("width-notice")->bounds.getCentre();
            const auto before = ew().content().recipeId;
            click (body, at);
            check (body.typing().empty() && ew().content().recipeId == before && *ew().content().effects[0].width == 1.5, where + "a width is set beside the notice; a click on the notice does nothing");
        });
        // the row while its body is closed, by a click on it, and open again
        auto row = [&] { const auto r = ew().effectBounds (0); return juce::Point<float> (r.getX() + 90, r.getCentreY()); };
        reach (ew(), row());
        on ([&] { click (ew(), row()); check (ew().parametersOpen().empty(), where + "a click on the row closes the body"); picture (n + "closed.png"); });
        on ([&] { click (ew(), row()); check (ew().parametersOpen() == "fx0" && ew().parameterBody().cell ("width-notice") != nullptr, where + "another one opens it, with the notice"); });
        // the width taken out with Undo: nothing is said any more
        for (int i = 0; i < 4; ++i) on ([&] { if (! ew().content().effects.empty()) if (auto* u = ew().button ("Undo")) click (*u); });
        on ([&] { check (ew().content().effects.empty() && noticeText().empty(), where + "without the width there is no notice"); });
        closeEditor();
    }
    // the part that is edited, not the file: End dragged with the mouse from the wide half into the mono one, and back
    openByDoubleClick (ListId::library, halves);
    if (editor() == nullptr) return;
    addWidth();
    on ([&] { ew().openParameters ("fx0"); });
    rightNotice ("mono, then wide, the whole file", "");
    auto dragEnd = [&] (double to)
    {
        using H = editor::gui::WaveformView::Handle;
        auto handle = [&] { return ew().waveform().handleBounds ({ H::Kind::end, -1 }).getCentre(); };
        reach (ew().waveform(), handle());
        on ([&] { auto& v = ew().waveform(); const auto a = handle(); const auto b = a.withX (v.xAtFrame (to)); event (v, a, 0); event (v, a, left); for (int i = 1; i <= 10; ++i) event (v, a + (b - a) * ((float) i / 10), left); event (v, b, 0); });
        pause (300);
    };
    dragEnd (40000);
    on ([&] { check (ew().content().regionEnd < 44100, where + "(End was dragged into the first half: " + std::to_string (ew().content().regionEnd) + ")"); });
    rightNotice ("only its mono half", "The source region is mono");
    dragEnd (80000);
    rightNotice ("most of it again", "");
    closeEditor();
    // one channel in the file: the width is refused by name, as before; no second text beside it
    openByDoubleClick (ListId::library, single);
    if (editor() == nullptr) return;
    on ([&] { ew().onEvent ({ "effect-add", 0, 0, "Stereo width" }); });
    pause (300);
    on ([&] { check (noticeText().empty(), where + "a file with one channel gets no notice; what the window says: " + (ew().refusalShown().empty() ? ew().standingNotice() : ew().refusalShown())); picture (n + "single-channel.png"); });
    closeEditor();
}

/** D-63 (Review 06, finding 7): the original changes, goes away and comes back while the editor is open. What is heard and exported stays the audio read at opening. */
void EditorEntrySelfTest::Impl::sourceState (bool docked)
{
    const std::string n = docked ? "source-docked-" : "source-window-";
    where = docked ? "the original, docked: " : "the original, own window: ";
    const fs::path file = out / "library" / other.file, away = out / "away.wav", libraryAway = out / "library-away";
    openByDoubleClick (ListId::library, other.file);
    if (editor() == nullptr) return;
    addWidth();
    typeWidth ("0");
    const auto good = bytesOf (file);
    auto changed = good;
    for (std::size_t i = 50000; i < 53000; ++i) changed[i] = (char) (changed[i] ^ 0x10);
    auto write = [&] (const std::string& b) { std::ofstream (file, std::ios::binary) << b; };
    auto playAgain = [&]
    {
        int before = 0;
        pause (SourceWatch::rhythmMs + 100);
        on ([&] { before = editor()->source().looks(); });
        playInEditor();
        (void) until ([&] { return editor()->source().looks() > before; }, "the original to be looked at");
    };
    auto says = [&] (const std::string& what, const std::string& words)
    {
        on ([&] { check (ew().content().lockText == "Source read-only \xc2\xb7 " + words && ew().content().stagesBefore[0].value == words, where + what + ": \"" + ew().content().lockText + "\", and the Source stage: \"" + ew().content().stagesBefore[0].value + "\""); });
    };
    says ("opened", "verified at opening");
    playAgain();
    says ("played, the file as it was", "verified at opening");
    stopInEditor();
    write (changed);
    playAgain();
    says ("another audio in the file", "changed since opening");
    on ([&] { check (ew().refusalShown().find ("The original file has changed since the editor opened") != std::string::npos, where + "it is said over the waveform: " + ew().refusalShown()); picture (n + "changed.png"); });
    auto h = listen (n + "changed", other, "width 0");
    check (isWidth (h, 0), where + "the edit plays on, made from the audio read at opening: " + h.text);
    stopInEditor();
    write (good);
    playAgain();
    says ("the same audio in it again, with another date", "verified at opening");
    stopInEditor();
    fs::rename (file, away);
    playAgain();
    says ("the file is gone", "file not found");
    on ([&] { picture (n + "missing.png"); });
    stopInEditor();
    fs::rename (away, file);
    fs::rename (out / "library", libraryAway);
    playAgain();
    says ("the library's folder is gone, as with a drive", "not connected");
    on ([&] { picture (n + "offline.png"); });
    stopInEditor();
    fs::rename (libraryAway, out / "library");
    playAgain();
    says ("it is back", "verified at opening");
    stopInEditor();
    // a change that leaves size and date as they were: only an export, which reads the whole file, can see it
    const auto date = fs::last_write_time (file);
    write (changed);
    fs::last_write_time (file, date);
    playAgain();
    says ("changed, with size and date as before: Play cannot see it and claims no more than the opening", "verified at opening");
    stopInEditor();
    auto exportNow = [&] (const std::string& name)
    {
        auto ended = std::make_shared<std::atomic<bool>> (false);
        on ([&, ended] { editor()->exportAudio (out / "exp", name, { 32, true }, true, [this, ended, name] (Result<EditorAudioFile> r) { check (r.ok(), where + name + " is written" + (r ? std::string() : ": " + r.error().message)); *ended = true; }); });
        (void) until ([ended] { return ended->load(); }, name);
    };
    exportNow (n + "a");
    says ("exported: the whole file was read again", "changed since opening");
    on ([&] { const auto t = editor()->exportedText ({}, { 32, true }); check (t.find ("Made from the earlier audio") != std::string::npos && t.find ("not the file as it is now") != std::string::npos, where + "the message after the export says that the earlier audio was used"); });
    playAgain();
    says ("and Play does not forget it", "changed since opening");
    stopInEditor();
    write (good);
    fs::last_write_time (file, date);
    exportNow (n + "b");
    says ("the right audio in it, exported again", "verified at opening");
    check (bytesOf (out / "exp" / (n + "a.wav")) == bytesOf (out / "exp" / (n + "b.wav")), where + "both exported files are the same: made from the audio read at opening");
    closeEditor();
}

/** D-63 (Review 06, finding 1): the truly wide sound, from a list sound that is still being loaded to a sweep without a stop. */
void EditorEntrySelfTest::Impl::independent (bool docked)
{
    const std::string n = docked ? "wide-docked-" : "wide-window-";
    where = docked ? "independent left and right, docked: " : "independent left and right, own window: ";
    auto gate = std::make_shared<juce::WaitableEvent> (true);
    auto begun = std::make_shared<std::atomic<bool>> (false);
    on ([&]
    {
        stop();
        auto seams = std::make_shared<engine::ClipLoader::TestSeams>();
        seams->loadBegun = [gate, begun] (std::int64_t) { *begun = true; gate->wait (30000); };
        engine::ClipLoader::seamsForTests = seams;
        start (48000);
        EditorHost::prefersWindow = ! docked;
        m->setLoop (true);
    });
    keyboardMain();
    openByDoubleClick (ListId::library, apart);
    if (editor() == nullptr) { gate->signal(); return; }
    on ([&] { check (editor()->docked() == docked, where + "the editor is where this part of the test wants it"); });
    addWidth();
    typeWidth ("0");
    playInEditor();
    check (*begun, where + "(the list's sound is still being loaded while the edit plays)");
    keep (n + "0", "width 0", 4600);
    gate->signal();
    pause (900);
    keep (n + "0-late-load", "width 0", 1100);
    for (const char* p : { "100", "200" }) { typeWidth (p); keep (n + p, std::string ("width ") + p, 4600); }
    // A/B, with the mouse: B is the file itself, A the edit again
    auto ab = [&] (float at) { auto& s = *ew().segmented ("A \xc2\xb7 Processed"); const juce::Point<float> p ((float) s.getWidth() * at, (float) s.getHeight() / 2); reach (s, p); on ([&] { click (s, p); }); pause (700); };
    typeWidth ("0");
    ab (0.75f);
    keep (n + "B", "original 100", 4600);
    ab (0.25f);
    keep (n + "A", "width 0", 1100);
    // one sweep without a stop, from 200 to 0 %, held at the end
    typeWidth ("200");
    scrollToWidthBox();
    reach (ew().parameterBody(), widthBox());
    keep (n + "sweep", "sweep 200 0", 0, [&]
    {
        pause (400);
        auto from = std::make_shared<juce::Point<float>>();
        on ([&, from] { auto& b = ew().parameterBody(); *from = widthBox(); event (b, *from, 0); event (b, *from, left); });
        for (int y = 5; y <= 200; y += 5) { on ([&, from, y] { event (ew().parameterBody(), from->translated (0, (float) y), left); }); pause (75); }
        pause (900);
        on ([&, from] { event (ew().parameterBody(), from->translated (0, 200), 0); });
    });
    on ([&] { check (*ew().content().effects[0].width == 0.0, where + "the sweep ends at 0 %"); });
    // the output loses one of its two channels while the sound plays, and gets it back
    typeWidth ("200");
    typeWidth ("100");
    keep (n + "to-one-channel", "middle", 0, [&] { pause (500); m->setSimulatedChannelsForTests (1); pause (600); tap.channels = 1; });
    (void) until ([&] { return ! ew().widthNotice().empty(); }, "the notice about the output");
    on ([&]
    {
        check (noticeText() == "Your sound output is mono. Width cannot be heard on it.", where + "it is said at the width: " + noticeText());
        check (m->soundText().find ("(L + R) / 2") != std::string::npos, where + "and in the report");
        check (editor()->transportPlaying(), where + "the sound goes on");
        picture (n + "mono-output.png");
    });
    m->setSimulatedChannelsForTests (2); tap.channels = 2;
    (void) until ([&] { return ew().widthNotice().empty(); }, "the notice to go");
    pause (200);
    keep (n + "two-channels-again", "width 100", 1100);
    stopInEditor();
    keep (n + "stopped", "silence", 500);
    closeEditor();
    on ([&] { stop(); engine::ClipLoader::seamsForTests.reset(); start(); EditorHost::prefersWindow = ! docked; m->setLoop (true); });
    keyboardMain();
}

/** Other devices: one that runs at 48 kHz, and one with a single channel. */
void EditorEntrySelfTest::Impl::devices()
{
    for (const auto& [name, deviceRate, channels] : { std::tuple { "48k", 48000.0, 2 }, std::tuple { "one-channel", 44100.0, 1 } })
    {
        where = std::string ("device ") + name + ": ";
        on ([&, r = deviceRate, c = channels] { stop(); start (r, c); EditorHost::prefersWindow = true; m->setLoop (true); });
        keyboardMain();
        openByDoubleClick (ListId::library, wide.file);
        if (editor() == nullptr) return;
        quiet();
        addWidth();
        typeWidth ("0");
        playInEditor();
        on ([&, c = channels] { check (m->soundText().find (c == 1 ? "1 channel," : "2 channels,") != std::string::npos, where + "the report names the device's channels"); });
        for (const char* p : { "0", "100", "200" })
        {
            typeWidth (p);
            // D-63 (finding 2): one channel gets (L + R) / 2: the middle as it is at every width, and nothing of the side
            const auto h = listen (std::string (name) + "-" + p, wide, std::string ("width ") + (channels == 1 ? "0" : p));
            check (isWidth (h, channels == 1 ? 0 : std::atof (p)), where + p + " %: " + h.text + (channels == 1 ? " (one channel: the middle only)" : ""));
        }
        stopInEditor();
        closeEditor();
    }
    where = "device one-channel, independent left and right: ";
    on ([&] { stop(); start (48000, 1); EditorHost::prefersWindow = true; m->setLoop (true); });
    keyboardMain();
    openByDoubleClick (ListId::library, apart);
    if (editor() == nullptr) return;
    addWidth();
    typeWidth ("0");
    playInEditor();
    for (const char* p : { "0", "100", "200" }) { typeWidth (p); keep (std::string ("wide-one-") + p, "middle", 1100); }
    stopInEditor();
    closeEditor();
}

/** Review 05 section 3, step 2: the files a person gets at 0, 100 and 200 %, for tests/dsp/width/measure_exports.py. */
void EditorEntrySelfTest::Impl::files()
{
    where = "files: ";
    std::ofstream made (out / "exports.tsv");
    for (const char* file : { wide.file, noise, apart })
    {
        openByDoubleClick (ListId::library, file);
        if (editor() == nullptr) return;
        quiet();
        addWidth();
        const std::string id = file == noise ? "noise" : file == apart ? "independent" : "tones";
        for (const char* p : { "0", "100", "200" })
        {
            typeWidth (p);
            std::string hash;
            for (const auto& [kind, format] : { std::pair { "float32", EditorAudioFormat { 32, true } }, std::pair { "int24", EditorAudioFormat { 24, false } }, std::pair { "int16", EditorAudioFormat { 16, false } } })
            {
                auto ended = std::make_shared<std::atomic<bool>> (false);
                const std::string name = id + "-" + p + "-" + kind;
                on ([&, ended, f = format]
                {
                    hash = editor()->document().controller().session().recipeHash();
                    editor()->exportAudio (out / "exp", name, f, true, [this, ended, name] (Result<EditorAudioFile> r)
                    {
                        if (! r) check (false, where + name + ": " + r.error().message);
                        else if (r->clippedSamples > 0) check (false, where + name + ": the fixture is to clip nowhere");
                        *ended = true;
                    });
                });
                (void) until ([ended] { return ended->load(); }, name);
                made << name << ".wav\t" << file << '\t' << p << '\t' << kind << '\t' << hash << '\n';
            }
            on ([&] { editor()->dragFolder = out / "dragged"; editor()->prepareDragFile(); });
            if (! until ([&] { editor()->prepareDragFile(); return editor()->dragFile().has_value(); }, "the file to drag out")) continue;
            on ([&]
            {
                const std::string name = id + "-" + p + "-dragged";
                fs::copy_file (*editor()->dragFile(), out / "exp" / (name + ".wav"), fs::copy_options::overwrite_existing);
                made << name << ".wav\t" << file << '\t' << p << "\tdragged\t" << hash << '\n';
            });
        }
        closeEditor();
    }
    on ([&] { check (true, where + "exported at 0, 100 and 200 % (measured outside: measure_exports.py)"); });
}

void EditorEntrySelfTest::Impl::steps()
{
    const fs::path lib = out / "library";
    std::map<std::string, std::string> before;
    bool docks = false;
    on ([&]
    {
        std::error_code ec;
        for (const char* d : { "library", "data", "cap", "exp", "dragged" }) fs::remove_all (out / d, ec);
        for (const char* d : { "data", "cap", "exp" }) fs::create_directories (out / d);
        list.open (out / "captures.tsv");
        wideList.open (out / "independent.tsv");
        const bool made = fs::exists (out / "fixture" / apart);
        check (made, "the truly wide sound is there (tests/dsp/width/run_entry_selftest.sh makes it)");
        for (const auto& t : { wide, other, Tones { noise, 0, 0 } }) { writeTones (lib / t.file, t); before[t.file] = bytesOf (lib / t.file); }
        if (made) { fs::copy_file (out / "fixture" / apart, lib / apart); before[apart] = bytesOf (lib / apart); }
        writeKinds (lib);
        for (const auto& e : fs::directory_iterator (lib)) before[pathToUtf8 (e.path().filename())] = bytesOf (e.path());
        start();
        docks = w.main->editorArea().getWidth() >= W::dockedMinimumWidth && w.main->editorArea().getHeight() >= W::dockedMinimumHeight;
        (void) m->addLibraries ({ lib });
    });
    keyboardMain();
    (void) until ([&] { return ! m->scanRunning() && ! m->countsBusy(); }, "the scan", 60000);
    for (const bool docked : { true, false })
    {
        where = docked ? "docked: " : "own window: ";
        if (docked && ! docks)
        {
            const auto d = selftest::wholeDisplay();
            std::printf ("not run: the display is %d x %d: the editor inside the main window\n", d.getWidth(), d.getHeight());
            if (d.getWidth() >= 1512 && d.getHeight() >= 982) check (false, "the editor inside the main window (this display has room for it)");
            ++notRun;
            continue;
        }
        on ([&] { EditorHost::prefersWindow = ! docked; });
        entering (docked);
        if (editor() == nullptr) continue;
        if (docked) barAndKeys(); else otherWindow();
        closeEditor();
        lateSound (docked);
        fromGroups (docked);
        originals (docked);
        twoEditors (docked);
        independent (docked);
        notices (docked);
        sourceState (docked);
    }
    where = "Play in order: ";
    inOrder();
    files();
    storage();
    smallest();
    devices();
    where.clear();
    on ([&] { stop(); for (const auto& [f, b] : before) check (bytesOf (lib / f) == b, "the original is unchanged: " + f); });
}

EditorEntrySelfTest::EditorEntrySelfTest (fs::path out, MakeWindow make, std::function<void (int)> done) : impl (std::make_unique<Impl>())
{
    impl->out = fs::absolute (std::move (out));
    impl->make = std::move (make);
    impl->done = std::move (done);
    std::error_code ec;
    fs::create_directories (impl->out, ec);
    impl->worker = std::thread ([p = impl.get()]
    {
        try { p->steps(); }
        catch (const selftest::NoKeyboard& no) { p->on ([p, no] { p->check (false, no.why); }); }
        p->on ([p] { p->stop(); });
        std::printf ("%d check(s) failed of %d%s\n", p->failures, p->checks, p->notRun > 0 ? ("; " + std::to_string (p->notRun) + " not run on this display").c_str() : "");
        std::fflush (stdout);
        juce::MessageManager::callAsync ([done = p->done, rc = p->failures == 0 && p->checks > 0 ? 0 : 1] { done (rc); });
    });
}

EditorEntrySelfTest::~EditorEntrySelfTest()
{
    impl->stopping = true;
    if (impl->worker.joinable()) impl->worker.join();
    impl->stop();
}

} // namespace sv::gui
