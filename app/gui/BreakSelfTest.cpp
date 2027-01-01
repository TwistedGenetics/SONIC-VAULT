#include "BreakSelfTest.h"
#include "BreakOutSheet.h"
#include "BreakPanel.h"
#include "Organisation.h"
#include "Panels.h"
#include "SelfTestWindow.h"
#include "sv/audio_io/PcmReader.h"
#include "sv/core/Hash.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include "sv/dsp/Svf.h"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <random>
#include <set>
#include <thread>

namespace sv::gui {
namespace fs = std::filesystem;
using W = editor::gui::EditorWindowA;
using Part = breaks::BreakView::Part;

namespace {
constexpr const char* amen = "Amen_Break_Chopped_170.wav";
/** A made-up break: two bars at 170 BPM (124,518 frames) from frame 62,269, the hits of the drawing, a little early or late; sound before and after. */
void writeBreak (const fs::path& file)
{
    constexpr std::uint32_t frames = 62269 + 124518 + 40000;
    static const double hits[][2] = { { 0, 1 }, { 2.03, .55 }, { 4.05, .95 }, { 6.1, .4 }, { 7.06, .6 }, { 8.02, .5 }, { 9.12, .55 }, { 10, .9 }, { 12.07, .95 }, { 14.1, .5 }, { 16, 1 }, { 18.05, .5 }, { 20.04, .95 },
                                      { 22.1, .45 }, { 23.08, .6 }, { 25.1, .55 }, { 26, .9 }, { 28.06, .98 }, { 30.1, .5 }, { 31.05, .4 }, { 32, 1 } };
    std::string data;
    auto put = [&] (std::uint32_t v, int n) { for (int i = 0; i < n; ++i) data += (char) (v >> (8 * i) & 255); };
    data += "RIFF"; put (36 + frames * 4, 4); data += "WAVEfmt "; put (16, 4); put (1, 2); put (2, 2); put (44100, 4); put (44100 * 4, 4); put (4, 2); put (16, 2);
    data += "data"; put (frames * 4, 4);
    std::mt19937 r (4);
    for (std::uint32_t i = 0; i < frames; ++i)
    {
        const double at = ((double) i - 62269) * 32 / 124518;
        double a = 0.02;
        for (const auto& h : hits) if (at >= h[0]) a = std::max (a, h[1] * std::exp (-(at - h[0]) / 1.1));
        for (int c = 0; c < 2; ++c) put ((std::uint32_t) (std::int16_t) std::lround (a * ((double) (r() % 60001) - 30000)), 2);
    }
    fs::create_directories (file.parent_path());
    std::ofstream (file, std::ios::binary) << data;
}
constexpr const char* loudOne = "Loud_Float_170.wav";
/** One second, 32-bit float, 12 dB over full scale from its middle on. */
void writeLoud (const fs::path& file)
{
    constexpr std::uint32_t frames = 44100;
    std::string data;
    auto put = [&] (std::uint32_t v, int n) { for (int i = 0; i < n; ++i) data += (char) (v >> (8 * i) & 255); };
    data += "RIFF"; put (36 + frames * 4, 4); data += "WAVEfmt "; put (16, 4); put (3, 2); put (1, 2); put (44100, 4); put (44100 * 4, 4); put (4, 2); put (32, 2);
    data += "data"; put (frames * 4, 4);
    for (std::uint32_t i = 0; i < frames; ++i)
    {
        const float v = (float) ((i < frames / 2 ? 0.25 : 4.0) * std::sin (6.283185307179586 * 441 * i / 44100));
        std::uint32_t bits = 0;
        std::memcpy (&bits, &v, 4);
        put (bits, 4);
    }
    std::ofstream (file, std::ios::binary) << data;
}
std::string bytesOf (const fs::path& p) { std::ifstream f (p, std::ios::binary); return { std::istreambuf_iterator<char> (f), std::istreambuf_iterator<char>() }; }
std::map<std::string, std::string> tree (const fs::path& root)
{
    std::map<std::string, std::string> t;
    if (fs::exists (root)) for (const auto& e : fs::recursive_directory_iterator (root)) { const auto b = e.is_regular_file() ? bytesOf (e.path()) : std::string ("folder"); t[pathToUtf8 (fs::relative (e.path(), root))] = xxh3_128 (b.data(), b.size()).hex(); }
    return t;
}
bool samePixels (const juce::Image& a, const juce::Image& b)
{
    if (a.getBounds() != b.getBounds()) return false;
    for (int y = 0; y < a.getHeight(); ++y) for (int x = 0; x < a.getWidth(); ++x) if (a.getPixelAt (x, y) != b.getPixelAt (x, y)) return false;
    return true;
}
} // namespace

struct BreakSelfTest::Impl
{
    fs::path out;
    SaveAndAddSelfTest::MakeWindow make;
    std::function<void (int)> done;
    std::unique_ptr<AppModel> m;
    SaveAndAddSelfTest::Window w;
    int checks = 0, failures = 0;
    std::atomic<bool> stopping { false };
    std::thread worker;
    selftest::HeldWindows system;
    selftest::Hand mouse;
    bool stepRunning = false;
    std::unique_ptr<selftest::WindowOrder> order;
    int lost = 0;                                                // presses that reached nothing without being meant to
    juce::int64 clock = 0;
    std::string where;

    // ---- the worker's side, as in SavedStateSelfTest -----------------------------------------------------------------------
    void on (std::function<void()> f)
    {
        if (stopping) return;
        auto ready = std::make_shared<juce::WaitableEvent>();
        auto changed = std::make_shared<bool> (false);               // the order of the windows: the display is waited for before the next step (run 286)
        juce::MessageManager::callAsync ([this, f = std::move (f), ready, changed] { { const selftest::OneStep one (stepRunning); if (one.alone()) { look(); f(); look(); } else check (false, one.fault); } *changed = selftest::LateOrder::orderChanged(); ready->signal(); });
        while (! ready->wait (50)) if (stopping) return;
        if (*changed) selftest::displayFollows ([this] (std::function<void()> g) { on (std::move (g)); }, stopping);
    }
    void look()
    {
        if (order == nullptr) { order = std::make_unique<selftest::WindowOrder>(); order->inStep = &stepRunning; }
        order->look();
    }
    bool until (const std::function<bool()>& f, const std::string& what, int ms = 15000)
    {
        for (int waited = 0; waited < ms && ! stopping; waited += 15)
        {
            auto r = std::make_shared<bool> (false);
            on ([f, r] { *r = f(); });
            if (*r) return true;
            juce::Thread::sleep (15);
        }
        check (false, "waited " + std::to_string (ms / 1000) + " s for " + what);
        return false;
    }
    void check (bool ok, const std::string& what)
    {
        std::printf ("%s  %s%s\n", ok ? "ok  " : "FAIL", where.c_str(), what.c_str());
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

    // ---- hands
    static constexpr int left = juce::ModifierKeys::leftButtonModifier;
    void event (juce::Component& c, juce::Point<float> p, int mods)
    {
        clock = std::max (clock + 12, juce::Time::currentTimeMillis());
        auto* top = c.getTopLevelComponent();
        const bool down = juce::ModifierKeys (mods).isAnyMouseButtonDown();
        const auto at = top->getLocalPoint (&c, p);
        if (down && ! selftest::reached (*top, at)) ++lost;
        if (mouse.goes (*top, at, down) && top->getPeer() != nullptr)
            top->getPeer()->handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, at * top->getDesktopScaleFactor(), juce::ModifierKeys (mods), juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation, clock);
    }
    void clickNow (juce::Component& c, juce::Point<float> p, int times = 1)
    {
        clock = std::max (clock, juce::Time::currentTimeMillis()) + 1000;
        juce::Component::SafePointer<juce::Component> safe (&c);
        for (int i = 0; i < times && safe != nullptr; ++i) { event (c, p, 0); event (c, p, left); if (safe != nullptr) event (c, p, 0); }
    }
    /** Brought under the mouse as a person does, checked to be what lies there, and clicked. */
    void click (const std::string& what, std::function<juce::Component*()> c, std::function<std::optional<juce::Point<float>>()> place = [] { return std::nullopt; })
    {
        bring ([&] { return selftest::Target { c(), place() }; });
        on ([&]
        {
            auto* k = c();
            if (k == nullptr) { check (false, what + " is there"); return; }
            const auto p = place().value_or (selftest::placeOn (*k).value_or (k->getLocalBounds().toFloat().getCentre()));
            auto* top = k->getTopLevelComponent();
            const auto at = top->getLocalPoint (k, p);
            auto* hit = top->getComponentAt (at);
            if (! (selftest::reached (*top, at) && hit != nullptr && (hit == k || k->isParentOf (hit)))) check (false, "the mouse reaches " + what);
            else clickNow (*k, p);
        });
        pause (60);
    }
    void key (const juce::KeyPress& k) { on ([&] { if (auto* p = peer()) p->handleKeyPress (k); }); pause (30); }
    void type (const std::string& t) { for (char ch : t) key (juce::KeyPress ((int) ch, {}, (juce::juce_wchar) ch)); }
    juce::ComponentPeer* peer() { auto* e = editor(); return e != nullptr ? e->editorWindow().getPeer() : nullptr; }
    juce::Image image (juce::Component& c) { return c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f); }
    void picture (const std::string& name)
    {
        juce::Image img;
        on ([&] { img = image (editor()->editorWindow()); });
        if (img.isValid()) save (img, name);
    }
    void save (const juce::Image& img, const std::string& name)
    {
        on ([&]
        {
            juce::File file (juce::String::fromUTF8 (pathToUtf8 (out / (name + ".png")).c_str()));
            file.deleteFile();
            juce::FileOutputStream f (file);
            const bool ok = f.openedOk() && juce::PNGImageFormat().writeImageToStream (img, f);
            std::printf ("%s %s.png (%d x %d)\n", ok ? "rendered" : "COULD NOT RENDER", name.c_str(), img.getWidth(), img.getHeight());
            if (! ok) ++failures;
        });
    }

    // ---- the app
    EditorHost* editor() { const auto v = w.editors(); return v.empty() ? nullptr : v.back(); }
    BreakPanel* panel() { auto* e = editor(); return e != nullptr ? e->breakPanel() : nullptr; }
    BreakOutSheet* sheet() { auto* p = panel(); return p != nullptr ? p->sheet() : nullptr; }
    editor::EditSession& session() { return editor()->document().controller().session(); }
    std::int64_t number (const std::string& sql) { return m->database().scalarInt (sql.c_str()); }
    std::string rows() { return m->database().scalarText ("SELECT (SELECT count(*) FROM virtual_samples) || ' ' || (SELECT count(*) FROM recipes) || ' ' || (SELECT count(*) FROM virtual_slices) || ' ' || (SELECT count(*) FROM collection_items)"); }
    void press (Part p) { click (breaks::BreakView::nameOf (p), [this, p] { return panel() != nullptr ? &panel()->part (p) : nullptr; }); }
    void choose (Part p, int i)
    {
        click (std::string (breaks::BreakView::nameOf (p)) + ", choice " + std::to_string (i + 1), [this, p] { return panel() != nullptr ? &panel()->part (p) : nullptr; },
               [this, p, i] { return std::optional<juce::Point<float>> (panel()->choiceBounds (p, i).toFloat().getCentre()); });
    }
    void pressSheet (const std::string& name)
    {
        click (name, [this, name]() -> juce::Component* { if (sheet() != nullptr) for (auto& [n, c] : sheet()->controls()) if (n.find (name) != std::string::npos) return c; return nullptr; });
    }
    /** Every control: in the window, none over another, reached by the mouse, and by Tab. */
    void reachAll (const std::string& what, std::function<std::vector<std::pair<std::string, juce::Component*>>()> controls)
    {
        std::size_t n = 0;
        on ([&] { n = controls().size(); });
        std::size_t hit = 0;
        for (std::size_t i = 0; i < n; ++i)
        {
            bring ([&] { return selftest::Target { controls()[i].second }; });
            on ([&]
            {
                auto [name, c] = controls()[i];
                auto* top = c->getTopLevelComponent();
                const auto p = selftest::placeOn (*c);
                const bool inside = editor()->editorWindow().getLocalBounds().contains (editor()->editorWindow().getLocalArea (c, c->getLocalBounds()));
                bool apart = true;
                for (auto& [other, d] : controls()) if (d != c && c->getScreenBounds().intersects (d->getScreenBounds())) apart = false;
                auto* there = p ? top->getComponentAt (top->getLocalPoint (c, *p)) : nullptr;
                const bool ok = p && inside && apart && (there == c || c->isParentOf (there));
                if (ok) ++hit; else check (false, what + ": the mouse reaches \"" + name + "\"" + (inside ? "" : " (outside the window)") + (apart ? "" : " (over another control)"));
            });
        }
        on ([&] { check (n > 0 && hit == n, what + ": the mouse reaches " + std::to_string (hit) + " of " + std::to_string (n) + " controls"); });
        std::set<juce::Component*> seen;
        on ([&] { controls().front().second->grabKeyboardFocus(); });
        for (std::size_t i = 0; i < n; ++i)
        {
            on ([&] { auto* f = juce::Component::getCurrentlyFocusedComponent(); for (auto& [name, c] : controls()) if (c == f || (f != nullptr && c->isParentOf (f))) seen.insert (c); });
            key (juce::KeyPress (juce::KeyPress::tabKey));
        }
        on ([&]
        {
            auto* f = juce::Component::getCurrentlyFocusedComponent();
            check (seen.size() == n && f != nullptr && (f == controls().front().second || controls().front().second->isParentOf (f)), what + ": Tab goes through " + std::to_string (seen.size()) + " of " + std::to_string (n) + " and comes back to the first");
        });
    }
    void showEditor (bool docked, const std::string& wanted = amen)
    {
        std::size_t was = 0;
        on ([&] { EditorHost::prefersWindow = ! docked; was = w.editors().size(); w.window->toFront (true); });
        const auto row = [this, wanted]
        {
            const AppModel::ListScope here (*m, ListId::library);
            for (int i = 0; i < (int) m->resultCount(); ++i) if (const auto* r = m->row (i); r != nullptr && r->id > 0 && r->filename == wanted) return i;
            return -1;
        };
        if (! until ([&] { return row() >= 0 && w.main->browser().isShowing(); }, "the sample's row")) return;
        const auto place = [&] { auto& b = w.main->browser(); return b.boundsOfRow (row()).toFloat().getIntersection (b.getLocalBounds().toFloat()).getCentre(); };
        bring ([&] { return selftest::Target { &w.main->browser(), place() }; });
        on ([&] { clickNow (w.main->browser(), place(), 2); });
        (void) until ([&] { return w.editors().size() == was + 1; }, "the editor");
        pause (200);
        on ([&] { check (editor()->docked() == docked, docked ? "the editor is inside the main window" : "the editor is a window of its own"); });
    }
    void closeEditors() { on ([&] { for (auto* e : w.editors()) { e->giveUpDock(); e->onClosed (e); } }); (void) until ([&] { return w.editors().empty(); }, "the editor to close"); }

    void work (const std::string& size);
    void breakOut (const std::string& size);
    void byKeyboard();
    void hitsKit (const std::string& size);
    void refusals (const std::string& size);
    void folderWindow (const std::string& size);
    void races (const std::string& size);
    void veryLoud();
    void exactSize (const std::string& size);
    void start();
    void stop() { w = {}; m.reset(); }
    void steps();
    fs::path places;
};

void BreakSelfTest::Impl::work (const std::string& size)
{
    juce::Image edit, again;
    std::string library;
    on ([&]
    {
        library = rows();
        check (editor()->editorWindow().viewSwitch().isVisible() && ! editor()->breakShown(), "the toolbar has Edit | Break; the Edit view is shown");
        check (session().setStartMarker (62269).ok() && session().setEndMarker (62269 + 124518).ok(), "(the two bars are the selected part)");
        editor()->editorWindow().grabKeyboardFocus();
    });
    pause (400);
    picture (size + "-0-edit-view");
    on ([&]
    {
        auto& e = editor()->editorWindow();
        const auto a = e.viewSwitch().getBounds();
        bool apart = true;
        for (const char* b : { "Undo", "Redo", "Save", "Export", "Close" }) apart = apart && ! e.button (b)->getBounds().intersects (a) && e.getLocalBounds().contains (e.button (b)->getBounds());
        check (apart && a.getX() >= 180, "Edit | Break lies beside the other buttons and leaves " + std::to_string (a.getX() - 62) + " px for the name");
    });
    // the panel beside it catches up 150 ms after an edit, later on a slow machine: the picture is taken when two in a row are the same
    for (int i = 0; i < 20; ++i)
    {
        juce::Image now;
        on ([&] { now = image (editor()->editorWindow()); });
        const bool still = edit.isValid() && samePixels (edit, now);
        edit = now;
        if (still) break;
        pause (400);
    }
    const auto toBreak = [this]
    {
        click ("Break in the toolbar", [this] { return &editor()->editorWindow().viewSwitch(); }, [this] { auto& s = editor()->editorWindow().viewSwitch(); return std::optional<juce::Point<float>> ({ (float) s.getWidth() * 0.75f, (float) s.getHeight() / 2 }); });
        return until ([this] { return editor()->breakShown(); }, "the Break view");
    };
    if (! toBreak()) return;
    choose (Part::views, 0);
    (void) until ([&] { return ! editor()->breakShown(); }, "the Edit view again");
    pause (400);
    on ([&] { again = image (editor()->editorWindow()); check (samePixels (edit, again), "the Edit view is the same afterwards, pixel for pixel"); });
    if (! samePixels (edit, again)) { save (edit, size + "-DIFFERS-before"); save (again, size + "-DIFFERS-after"); }
    if (! toBreak()) return;
    on ([&]
    {
        auto& v = panel()->view();
        check (v.bars() == 0 && v.tempoText() == "\u2013" && ! v.canChoose (breaks::SliceChoice::eighth), "no number of bars is guessed: no tempo, no grid");
        check (panel()->part (Part::bars).hasKeyboardFocus (true), "the keyboard is in the number of bars");
    });
    picture (size + "-1-no-bars-yet");
    choose (Part::slices, 1);
    on ([&] { check (! panel()->said().empty() && session().slices().empty(), "1/8 without bars: refused in words: " + panel()->said()); });
    press (Part::barsMore);
    press (Part::barsMore);
    on ([&] { check (panel()->view().bars() == 2 && panel()->view().tempoText() == "170.00", "2 bars give 170.00 BPM"); });
    std::size_t depth = 0;
    on ([&] { depth = session().undoDepth(); });
    choose (Part::slices, 1);
    on ([&] { check (session().slices().size() == 15 && session().undoDepth() == depth + 1 && panel()->view().undoText() == "Undo Beat Grid Slices", "1/8: 16 slices, one Undo step"); });
    press (Part::tempo);
    type ("174.00");
    key (juce::KeyPress (juce::KeyPress::returnKey));
    on ([&] { check (panel()->view().targetText() == "2.824 s \u2192 2.759 s" && session().recipe().time.mode == recipe::TimeMode::none, "174.00 typed: " + panel()->view().targetText() + "; the edit is not stretched"); });
    picture (size + "-2-eighths-typed");
    reachAll (size + ", Break view", [this] { return panel()->controls(); });
    choose (Part::slices, 2);
    choose (Part::target, 1);
    on ([&] { check (panel()->view().sliceCount() == 32 && panel()->view().targetText() == "174.00 BPM" && panel()->view().target()->project->name == "Dark Jungle Track 001", "1/16: 32 slices; the song project's 174.00 BPM"); });
    picture (size + "-3-sixteenths-project");
    reachAll (size + ", Break view with a project", [this] { return panel()->controls(); });
    choose (Part::slices, 0);
    on ([&] { check (panel()->view().choice() == breaks::SliceChoice::hits && panel()->view().sliceCount() > 8, "Hits: " + std::to_string (panel()->view().sliceCount()) + " slices"); });
    picture (size + "-4-hits");
    press (Part::undo);
    on ([&] { check (panel()->view().sliceCount() == 32 && panel()->view().choice() == breaks::SliceChoice::sixteenth, "Undo by its button: 1/16 again"); });
    key (juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 0));
    (void) until ([&] { return panel()->view().choice() == breaks::SliceChoice::eighth; }, "Undo by Command Z: 1/8 again, and the view shows it");
    press (Part::play);
    (void) until ([&] { return editor()->transportPlaying(); }, "the original to play");
    on ([&] { check (editor()->transportPlaysOriginal(), "Play original plays the original"); });
    pause (150);
    press (Part::play);
    (void) until ([&] { return ! editor()->transportPlaying(); }, "Stop");
    on ([&] { check (rows() == library, "nothing was added to the library: " + rows()); });
}

void BreakSelfTest::Impl::byKeyboard()
{
    where = "keyboard: ";
    const auto to = [this] (Part p) { on ([this, p] { panel()->part (p).grabKeyboardFocus(); }); };
    const auto k = [this] (int code) { key (juce::KeyPress (code)); };
    to (Part::bars);
    k (juce::KeyPress::upKey);
    on ([&] { check (panel()->view().bars() == 3 && panel()->view().sliceCount() == 24, "Up in the number of bars: 3 bars, the slices follow"); });
    k (juce::KeyPress::downKey);
    to (Part::barsLess);
    k (juce::KeyPress::spaceKey);
    on ([&] { check (panel()->view().bars() == 1 && ! editor()->transportPlaying(), "Space presses the button that has the keyboard, and plays nothing"); });
    to (Part::bars);
    type ("2");
    k (juce::KeyPress::returnKey);
    on ([&] { check (panel()->view().bars() == 2, "2 typed over it"); });
    type ("99");
    k (juce::KeyPress::returnKey);
    on ([&] { check (panel()->view().bars() == 2 && ! panel()->said().empty(), "99 is refused in words, 2 stays: " + panel()->said()); });
    to (Part::slices);
    k (juce::KeyPress::rightKey);
    on ([&] { check (panel()->view().choice() == breaks::SliceChoice::sixteenth, "Right in the slices: 1/16"); });
    k (juce::KeyPress::leftKey);
    to (Part::target);
    k (juce::KeyPress::leftKey);
    on ([&] { check (panel()->view().choice() == breaks::SliceChoice::eighth && panel()->view().targetChoice() == breaks::TargetChoice::typed, "Left: 1/8; and Typed"); });
    on ([&] { panel()->grabKeyboardFocus(); });
    type ("asd");
    on ([&] { check (editor()->soundingNotes().empty(), "letters play no notes from here"); });
    where.clear();
}

void BreakSelfTest::Impl::breakOut (const std::string& size)
{
    fs::path chosen = places / size;
    std::string library;
    std::int64_t jobs = 0;
    on ([&] { std::error_code ec; fs::create_directories (chosen, ec); library = rows(); jobs = number ("SELECT count(*) FROM export_jobs"); });
    press (Part::breakOut);
    if (! until ([&] { return sheet() != nullptr; }, "the Break Out screen")) return;
    on ([&] { sheet()->askFolder = [chosen] (std::function<void (fs::path)> then) { then (chosen); }; });
    if (size == "docked" || size == "window") picture (size + "-5-break-out-no-place");
    pressSheet ("Choose");
    on ([&] { check (sheet()->question().state() == breaks::BreakOutQuestion::State::ready, "Choose: the place is taken"); });
    on ([&] { sheet()->nameField().grabKeyboardFocus(); });
    key (juce::KeyPress ('a', juce::ModifierKeys::commandModifier, 0));
    type ("Amen 170 Kit");
    on ([&] { check (sheet()->question().name() == "Amen 170 Kit" && sheet()->question().primaryText() == "Write 19 files", "the name typed: " + sheet()->question().name()); });
    picture (size + "-6-break-out");
    reachAll (size + ", Break Out screen", [this] { return sheet()->controls(); });
    on ([&] { check (fs::is_empty (chosen), "nothing is written before the press"); });
    pressSheet ("Write 19 files");
    (void) until ([&] { return sheet()->isFinished() || ! sheet()->result().lead.empty(); }, "the files", 60000);
    std::map<std::string, std::string> kit;
    on ([&]
    {
        check (sheet()->isFinished() && sheet()->result().ok, sheet()->result().lead + " " + sheet()->result().text);
        kit = tree (chosen / "Amen 170 Kit");
        check (kit.size() == 19 && kit.count ("Amen 170 Kit.sfz") == 1 && kit.count ("Amen 170 Kit.mid") == 1 && kit.count ("sonic-vault-manifest.json") == 1, std::to_string (kit.size()) + " files: 16 WAV, SFZ, MIDI, list");
        check (rows() == library && number ("SELECT count(*) FROM export_jobs") == jobs + 1, "the library has one more export job and nothing else");
        // bit for bit the original, one after another
        auto src = audio::PcmReader::open (out / "library" / "Breaks" / amen);
        bool same = src.ok();
        std::int64_t at = 62269;
        for (int i = 1; same && i <= 16; ++i)
        {
            char n[64];
            std::snprintf (n, sizeof n, "Amen_Break_Chopped_170 S%02d.wav", i);
            auto f = audio::PcmReader::open (chosen / "Amen 170 Kit" / n);
            if (! f) { same = false; break; }
            const auto len = (*f)->info().frames;
            std::vector<float> a[4];
            for (auto& v : a) v.resize ((std::size_t) len);
            float* x[] = { a[0].data(), a[1].data() };
            float* y[] = { a[2].data(), a[3].data() };
            same = (*f)->read (0, len, x).ok() && (*src)->read (at, len, y).ok() && a[0] == a[2] && a[1] == a[3];
            at += len;
        }
        check (same && at == 62269 + 124518, "the 16 slices, one after another, are the selected part of the original, sample for sample");
    });
    picture (size + "-7-written");
    reachAll (size + ", Break Out screen, written", [this] { return sheet()->controls(); });
    pressSheet ("Done");
    (void) until ([&] { return sheet() == nullptr; }, "the screen to close");
    // the same again: the folder is there
    press (Part::breakOut);
    if (! until ([&] { return sheet() != nullptr; }, "the Break Out screen again")) return;
    on ([&] { sheet()->nameField().setText ("Amen 170 Kit"); });
    on ([&] { check (sheet()->question().state() == breaks::BreakOutQuestion::State::taken && sheet()->question().message().find ("19 files") != std::string::npos, "the folder is already there: " + sheet()->question().message()); });
    picture (size + "-8-folder-exists");
    reachAll (size + ", Break Out screen, folder exists", [this] { return sheet()->controls(); });
    pressSheet ("Use");
    on ([&] { check (sheet() != nullptr && sheet()->question().name() == "Amen 170 Kit 2" && ! sheet()->isWriting() && tree (chosen / "Amen 170 Kit") == kit && ! fs::exists (chosen / "Amen 170 Kit 2"), "the button takes the free name, and writes nothing yet"); });
    // written and stopped at once: whole or not there
    on ([&] { sheet()->nameField().grabKeyboardFocus(); });
    key (juce::KeyPress (juce::KeyPress::returnKey));
    key (juce::KeyPress (juce::KeyPress::escapeKey));
    (void) until ([&] { return sheet() == nullptr || ! sheet()->isWriting(); }, "the end of the second one", 60000);
    on ([&]
    {
        const auto two = tree (chosen / "Amen 170 Kit 2");
        std::size_t left = 0;
        for (const auto& e : fs::directory_iterator (chosen)) { juce::ignoreUnused (e); ++left; }
        check ((two.empty() && left == 1) || (two.size() == 19 && left == 2), two.empty() ? "stopped with Escape: nothing of it is there" : "it was finished before Escape: it is whole");
        check (tree (chosen / "Amen 170 Kit") == kit, "the first folder is unchanged");
    });
    bool stopped = false;
    on ([&] { stopped = sheet() != nullptr && sheet()->result().cancelled; });
    if (stopped) picture (size + "-9-stopped");
    on ([&] { if (sheet() != nullptr) panel()->closeSheet(); });
    // no place in the library
    press (Part::breakOut);
    if (! until ([&] { return sheet() != nullptr; }, "the Break Out screen, third")) return;
    on ([&] { sheet()->setFolder (out / "library" / "Breaks"); check (sheet()->question().state() == breaks::BreakOutQuestion::State::insideLibrary && ! sheet()->question().primaryEnabled(), "a place inside the library is refused"); });
    picture (size + "-10-inside-library");
    on ([&] { sheet()->focusFirst(); });
    key (juce::KeyPress (juce::KeyPress::escapeKey));
    (void) until ([&] { return sheet() == nullptr; }, "Escape to close the screen");
    press (Part::breakOut);
    if (! until ([&] { return sheet() != nullptr; }, "the Break Out screen after a refused place")) return;
    on ([&] { check (sheet()->question().folder() == chosen, "the refused place is not offered again, the last good one is"); panel()->closeSheet(); });
    // Undo at the top while the question is open: the question goes first, then the slices
    press (Part::breakOut);
    if (! until ([&] { return sheet() != nullptr; }, "the Break Out screen, fourth")) return;
    std::size_t depth = 0;
    on ([&] { depth = session().undoDepth(); });
    press (Part::undo);
    on ([&] { check (sheet() == nullptr && session().undoDepth() == depth - 1, "Undo at the top puts the question away and takes one step back"); (void) session().redo(); panel()->update(); panel()->part (Part::breakOut).grabKeyboardFocus(); });
    on ([&] { BreakPanel* p = panel(); check (p != nullptr && p->part (Part::breakOut).hasKeyboardFocus (true), "the keyboard is back on Break Out"); });
}

/** Edits that Break Out cannot write (Review 14): a press says why, nothing is opened or written, and the reason goes when the edit does. */
void BreakSelfTest::Impl::refusals (const std::string& size)
{
    choose (Part::slices, 1);
    const auto stretch = [] (editor::EditSession& e) { recipe::Time t; t.mode = recipe::TimeMode::ratio; t.ratio = 1.1; t.algorithm = recipe::TimeAlgorithm::akaiClassic; t.akai = recipe::AkaiParams { 1000, std::nullopt }; return e.setTime (t); };
    const struct { const char *name, *words; std::function<editor::EditResult (editor::EditSession&)> edit; } all[] = {
        { "repitched", "The break is repitched. Set its pitch to 0 first.", [] (editor::EditSession& e) { return e.setTranspose (3, 0); } },
        { "stretched", "The break has a time stretch. Switch it off first.", stretch },
        { "reversed", "The break is reversed. Switch Reverse off first.", [] (editor::EditSession& e) { return e.setReverse (true); } },
        { "normalised", "The break is normalised.", [] (editor::EditSession& e) { return e.setPeakNormalise (-1); } },
    };
    std::map<std::string, std::string> before;
    std::int64_t jobs = 0;
    std::string library;
    on ([&] { before = tree (places); jobs = number ("SELECT count(*) FROM export_jobs"); library = rows(); });
    for (const auto& k : all)
    {
        on ([&] { check (k.edit (session()).ok(), std::string ("(the break is ") + k.name + ")"); });
        pause (250);                                             // the view follows an edit made elsewhere by its own clock
        on ([&] { check (! static_cast<breakui::Button&> (panel()->part (Part::breakOut)).isAvailable(), std::string (k.name) + ": Break Out is dimmed"); });
        press (Part::breakOut);
        on ([&] { check (sheet() == nullptr && panel()->said().rfind (k.words, 0) == 0, std::string (k.name) + ": the press opens nothing and says: " + panel()->said()); });
        picture (size + "-12-refused-" + k.name);
        key (juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 0));
        pause (250);
        on ([&] { check (panel()->said().empty() && panel()->view().whyNoBreakOut().empty(), std::string (k.name) + ": undone, the reason is gone" + (panel()->said().empty() ? "" : ", but it still says: " + panel()->said())); });
    }
    on ([&] { check (tree (places) == before && number ("SELECT count(*) FROM export_jobs") == jobs && rows() == library, "nothing was written, no export job, nothing in the library"); });
    // written, but not in every way as in the whole break: the screen says it before
    on ([&]
    {
        const auto r = session().recipe().region;
        check (session().setLoop (r.startFrame, r.endFrame).ok() && session().setFadeIn (300, recipe::Curve::linear).ok() && session().setFadeOut (2000, recipe::Curve::linear).ok(), "(a loop and fades)");
        recipe::Effect e;
        e.id = newUuid();
        e.algorithm = dsp::svfMethod;
        e.params = recipe::FilterParams { recipe::FilterShape::lowpass, 8000, 0, 12 };
        check (session().addEffect (std::move (e)).ok(), "(and a filter)");
    });
    pause (250);
    press (Part::breakOut);
    if (! until ([&] { return sheet() != nullptr; }, "the Break Out screen, with a loop and fades")) return;
    on ([&]
    {
        sheet()->setFolder (places / size);
        const auto t = sheet()->question().soundText();
        check (t.find ("Fades and effects start anew in every slice") != std::string::npos && t.find ("The loop is not written") != std::string::npos, "a loop and fades: the screen says: " + t);
    });
    picture (size + "-13-loop-and-fades");
    on ([&] { sheet()->setFolder (out / "library" / "Breaks"); });      // the longest message above it
    picture (size + "-14-loop-and-fades-refused-place");
    reachAll (size + ", Break Out screen, longest text", [this] { return sheet()->controls(); });
    on ([&] { panel()->closeSheet(); while (session().canUndo() && (session().recipe().loop.enabled || session().recipe().envelope.fadeIn.frames > 0)) (void) session().undo(); });
    pause (250);
}

/** The window that asks for the folder, opened by the app itself. Linux without zenity: JUCE's own window; macOS has the system's, which no test can press. */
void BreakSelfTest::Impl::folderWindow (const std::string& size)
{
   #if JUCE_LINUX
    const auto dialog = []() -> juce::FileChooserDialogBox* { for (int i = 0; i < juce::Desktop::getInstance().getNumComponents(); ++i) if (auto* d = dynamic_cast<juce::FileChooserDialogBox*> (juce::Desktop::getInstance().getComponent (i)); d != nullptr && d->isVisible()) return d; return nullptr; };
    const std::function<juce::Component* (juce::Component&, const std::function<bool (juce::Component&)>&)> find = [&find] (juce::Component& c, const std::function<bool (juce::Component&)>& f) -> juce::Component*
    { if (f (c)) return &c; for (auto* k : c.getChildren()) if (auto* r = find (*k, f)) return r; return nullptr; };
    const auto button = [&] (const char* name) { return [&, name]() -> juce::Component* { auto* d = dialog(); return d == nullptr ? nullptr : find (*d, [name] (juce::Component& c) { auto* b = dynamic_cast<juce::TextButton*> (&c); return b != nullptr && b->isVisible() && b->getButtonText() == name; }); }; };
    if (juce::FileChooser::isPlatformDialogAvailable()) { std::printf ("not run: the folder window: this system has its own\n"); return; }
    const fs::path wanted = places / "By the folder window";
    on ([&] { fs::create_directories (wanted); });
    press (Part::breakOut);
    if (! until ([&] { return sheet() != nullptr; }, "the Break Out screen, for the folder window")) return;
    fs::path was;
    on ([&] { was = sheet()->question().folder(); });
    pressSheet ("Choose");
    if (! until ([&] { return dialog() != nullptr; }, "the folder window")) return;
    click ("Cancel in the folder window", button ("Cancel"));
    (void) until ([&] { return dialog() == nullptr; }, "the folder window to close");
    on ([&] { check (sheet() != nullptr && sheet()->question().folder() == was && ! sheet()->isWriting(), "Cancel in the folder window: the place stays as it was"); });
    (void) until ([&] { return sheet() != nullptr && sheet()->hasKeyboardFocus (true); }, "the keyboard back on the screen after Cancel, not in the window behind it", 5000);
    pressSheet ("Choose");
    if (! until ([&] { return dialog() != nullptr; }, "the folder window again")) return;
    on ([&]
    {
        auto* b = dynamic_cast<juce::FileBrowserComponent*> (find (*dialog(), [] (juce::Component& c) { return dynamic_cast<juce::FileBrowserComponent*> (&c) != nullptr; }));
        check (b != nullptr, "the folder window shows folders");
        if (b != nullptr) b->setRoot (juce::File (juce::String::fromUTF8 (pathToUtf8 (wanted).c_str())));
    });
    pause (300);
    const auto open = [&]() -> juce::Component* { for (const char* n : { "Choose", "Open" }) if (auto* c = button (n)()) return c; return nullptr; };
    click ("the button of the folder window", open);
    (void) until ([&] { return dialog() == nullptr; }, "the folder window to close with a folder");
    on ([&]
    {
        check (sheet() != nullptr && sheet()->question().folder() == wanted && sheet()->question().state() == breaks::BreakOutQuestion::State::ready, "the folder chosen there is the place: " + (sheet() != nullptr ? sheet()->question().folderText() : std::string()));
        check (fs::is_empty (wanted), "nothing is written yet");
    });
    (void) until ([&] { return sheet() != nullptr && sheet()->nameField().hasKeyboardFocus (true); }, "the keyboard in the name, once the folder window has gone", 5000);
    on ([&] { auto* f = juce::Component::getCurrentlyFocusedComponent(); check (f == &sheet()->nameField(), "the keyboard is in the name; it is on: " + (f == nullptr ? std::string ("nothing") : f->getTitle().toStdString())); });
    // the chosen place is gone when Write is pressed
    on ([&] { fs::remove (wanted); });
    pressSheet ("Write 19 files");
    on ([&] { check (sheet() != nullptr && ! sheet()->isWriting() && sheet()->question().state() == breaks::BreakOutQuestion::State::folderMissing && ! fs::exists (wanted), "the place is gone: said, and not made again: " + sheet()->question().messageLead()); });
    picture (size + "-15-place-gone");
    on ([&] { fs::create_directories (wanted); sheet()->setFolder (wanted); });
    pressSheet ("Write 19 files");
    (void) until ([&] { return sheet()->isFinished(); }, "the files in the chosen folder", 60000);
    on ([&] { std::size_t n = 0; for (const auto& e : fs::directory_iterator (wanted)) { juce::ignoreUnused (e); ++n; } check (n == 1, "one new folder in the chosen place"); });
    pressSheet ("Done");
    (void) until ([&] { return sheet() == nullptr; }, "the screen to close");
   #else
    juce::ignoreUnused (size);
    std::printf ("not run: the folder window: the system's own cannot be pressed by a test\n");
   #endif
}

/** The folder appears between the question and the writing, and while it writes; two editors write the same name at once. Never into, never over. */
void BreakSelfTest::Impl::races (const std::string& size)
{
    const fs::path here = places / "Races";
    const auto writeInto = [] (const fs::path& d) { fs::create_directories (d); std::ofstream (d / "mine.txt") << "keep"; };
    const auto onlyMine = [] (const fs::path& d) { std::size_t n = 0; for (const auto& e : fs::directory_iterator (d)) { juce::ignoreUnused (e); ++n; } return n == 1 && bytesOf (d / "mine.txt") == "keep"; };
    const auto opened = [&] (const std::string& name)
    {
        press (Part::breakOut);
        if (! until ([&] { return sheet() != nullptr; }, "the Break Out screen, " + name)) return false;
        on ([&] { fs::create_directories (here); sheet()->setFolder (here); sheet()->nameField().setText (juce::String::fromUTF8 (name.c_str())); check (sheet()->question().state() == breaks::BreakOutQuestion::State::ready, "(" + name + " is free)"); });
        return true;
    };
    if (! opened ("Before")) return;
    on ([&] { writeInto (here / "Before"); });
    pressSheet ("Write 19 files");
    on ([&] { check (sheet() != nullptr && ! sheet()->isWriting() && sheet()->question().name() == "Before 2" && onlyMine (here / "Before") && ! fs::exists (here / "Before 2"), "the folder came after the question: the press takes the free name instead and writes nothing"); });
    on ([&] { panel()->closeSheet(); });
    const auto primary = [] (BreakOutSheet& s) { for (auto& [n, c] : s.controls()) if (n.rfind ("Write", 0) == 0) return c; return static_cast<juce::Component*> (nullptr); };
    if (! opened ("During")) return;
    on ([&] { if (auto* c = primary (*sheet())) clickNow (*c, c->getLocalBounds().toFloat().getCentre()); check (sheet()->isWriting(), "(it writes)"); writeInto (here / "During"); });
    (void) until ([&] { return ! sheet()->isWriting(); }, "the end of the writing", 60000);
    on ([&]
    {
        check (sheet()->result().lead == "Nothing was written." && sheet()->result().text.find ("in the meantime") != std::string::npos && onlyMine (here / "During"), "the folder came while it was writing: " + sheet()->result().lead + " " + sheet()->result().text);
        check (sheet()->question().primaryText() == "Use \u201CDuring 2\u201D", "the button offers the free name: " + sheet()->question().primaryText());
        std::size_t n = 0;
        for (const auto& e : fs::directory_iterator (here)) { juce::ignoreUnused (e); ++n; }
        check (n == 2, "nothing half-made lies beside it");
    });
    picture (size + "-16-folder-came-while-writing");
    on ([&] { panel()->closeSheet(); });
    // two editors, one name
    if (! opened ("Together")) return;
    auto* first = editor();
    BreakOutSheet* one = nullptr;
    on ([&] { one = sheet(); });
    showEditor (false, loudOne);
    if (editor() == nullptr || editor() == first) return;
    on ([&] { editor()->showBreak(); check (panel()->view().setBars (1) && panel()->view().choose (breaks::SliceChoice::eighth), "(another sample, one bar, 1/8)"); panel()->update(); });
    if (! opened ("Together")) return;
    BreakOutSheet* two = nullptr;
    on ([&]
    {
        two = sheet();
        one->grabKeyboardFocus();
        for (auto* s : { one, two }) { const juce::KeyPress enter (juce::KeyPress::returnKey); s->nameField().grabKeyboardFocus(); if (auto* p = s->getPeer()) p->handleKeyPress (enter); }
        check (one->isWriting() && two->isWriting(), "two editors write the same new folder at once");
    });
    (void) until ([&] { return ! one->isWriting() && ! two->isWriting(); }, "both to end", 60000);
    on ([&]
    {
        check (one->isFinished() != two->isFinished(), "one of them has written it: " + one->result().lead + " | " + two->result().lead);
        auto* late = one->isFinished() ? two : one;
        check (late->result().lead == "Nothing was written." && late->result().text.find ("in the meantime") != std::string::npos && late->question().primaryText().rfind ("Use ", 0) == 0, "the other one says: " + late->result().lead + " " + late->result().text);
        const auto kit = tree (here / "Together");
        check (kit.size() == (one->isFinished() ? 19u : 11u) && kit.count ("Together.sfz") == 1 && kit.count ("sonic-vault-manifest.json") == 1, "the folder is whole, " + std::to_string (kit.size()) + " files of one break only");
        std::size_t n = 0;
        for (const auto& e : fs::directory_iterator (here)) { juce::ignoreUnused (e); ++n; }
        check (n == 3, "nothing half-made lies beside it");
    });
    picture (size + "-17-two-at-once");
    on ([&] { panel()->closeSheet(); auto* e = editor(); e->giveUpDock(); e->onClosed (e); });
    (void) until ([&] { return editor() == first; }, "the second editor to close");
    on ([&] { panel()->closeSheet(); });
}

/** Play original asks before a very loud sound, as B does in the Edit view (Review 13, ruling 7; ADR-0046). */
void BreakSelfTest::Impl::veryLoud()
{
    using Choice = editor::gui::LoudPanel::Choice;
    where = "a very loud original: ";
    showEditor (false, loudOne);
    if (editor() == nullptr) return;
    const auto question = [this]() -> editor::gui::LoudPanel& { return editor()->editorWindow().loudPanel(); };
    const auto answer = [&] (const std::string& name, Choice c) { click (name + " in the question", [&] { return &question(); }, [&, c] { return std::optional<juce::Point<float>> (question().buttonBounds (c).toFloat().getCentre()); }); };
    on ([&] { check (session().setGain (-24).ok(), "(the edit itself is turned down: A would not be asked about)"); editor()->showBreak(); });
    const auto recipe = [&] { std::string h; on ([&] { h = session().recipeHash(); }); return h; };
    const auto before = recipe();
    press (Part::play);
    (void) until ([&] { return question().showsQuestion(); }, "the question");
    on ([&]
    {
        auto& w0 = editor()->editorWindow();
        const auto middle = question().boxBounds().getCentre();
        auto* top = w0.getComponentAt (middle);
        check (! editor()->transportPlaying() && editor()->soundGate().asking(), "nothing sounds while it is asked");
        check (top == &question(), "the question lies over the Break view");
        check (question().buttonBounds (Choice::fit).isEmpty() && question().wording().contains ("original"), "it is about the original: no Turn Down to Fit. " + question().wording().replace ("\n", " ").toStdString());
    });
    picture ("window-11-very-loud-original");
    answer ("Cancel", Choice::cancel);
    pause (300);
    on ([&] { check (! question().showsQuestion() && ! editor()->transportPlaying() && ! editor()->soundGate().holding() && editor()->breakShown(), "Cancel: it does not start, and the Break view is still there"); });
    press (Part::play);
    (void) until ([&] { return question().showsQuestion(); }, "the question again");
    answer ("Play Anyway", Choice::playAnyway);
    (void) until ([&] { return editor()->transportPlaying(); }, "the original after Play Anyway");
    on ([&] { check (editor()->transportPlaysOriginal(), "Play Anyway: the original plays"); });
    press (Part::play);
    (void) until ([&] { return ! editor()->transportPlaying(); }, "Stop");
    press (Part::play);
    (void) until ([&] { return editor()->transportPlaying(); }, "the same part, not asked about twice");
    on ([&] { check (! question().showsQuestion(), "a yes counts for this part"); });
    press (Part::play);
    // another part is another sound; its first half is quiet
    on ([&] { (void) session().setStartMarker (10); });
    press (Part::play);
    (void) until ([&] { return question().showsQuestion(); }, "the question about another part");
    on ([&] { editor()->hideBreak(); });
    pause (200);
    on ([&] { check (! question().showsQuestion() && ! editor()->soundGate().holding() && ! editor()->transportPlaying(), "back to Edit: the question goes, nothing starts"); (void) session().setEndMarker (20000); editor()->showBreak(); });
    press (Part::play);
    (void) until ([&] { return editor()->transportPlaying(); }, "a quiet part of the same file, without a question");
    press (Part::play);
    on ([&] { (void) session().undo(); (void) session().undo(); });
    check (recipe() == before, "nothing of this changed the edit");
    closeEditors();
}

/** The slices on the hits, written too: for the readers that are not ours (tests/streams/breaks/compat). */
void BreakSelfTest::Impl::hitsKit (const std::string& size)
{
    choose (Part::slices, 0);
    press (Part::breakOut);
    if (! until ([&] { return sheet() != nullptr; }, "the Break Out screen, on hits")) return;
    std::size_t n = 0;
    on ([&]
    {
        n = panel()->view().sliceCount();
        check (sheet()->question().timing().find ("own timing") != std::string::npos, "on hits the screen says: " + sheet()->question().timing());
        sheet()->setFolder (places / size);
        sheet()->nameField().setText ("Amen 170 Hits");
        sheet()->nameField().grabKeyboardFocus();
    });
    key (juce::KeyPress (juce::KeyPress::returnKey));
    (void) until ([&] { return sheet() != nullptr && sheet()->isFinished(); }, "the files on hits", 60000);
    on ([&] { check (tree (places / size / "Amen 170 Hits").size() == n + 3, std::to_string (n) + " slices on hits are written"); });
    pressSheet ("Done");
}

void BreakSelfTest::Impl::start()
{
    AppModel::Options o;
    o.database = out / "data" / "library.sqlite"; o.peaks = out / "data" / "peaks.sqlite";
    o.audio = false; o.simulatedAudio = true; o.watchFolders = false; o.autoUpdate = false;
    m = std::make_unique<AppModel> (o);
    m->setOrganisationSidebar (true);
    m->setIconFolder (out / "data" / "icons");
    w = make (*m, juce::File (juce::String::fromUTF8 (pathToUtf8 (out / "data" / "settings.xml").c_str())));
    w.window->setTopLeftPosition (selftest::usableDisplay().getPosition()); w.window->setSize (1720, 1040); selftest::HeldWindows::hold (*w.window);
}

/** The editor at an exact size: its pictures can be laid beside the drawings. */
void BreakSelfTest::Impl::exactSize (const std::string& size)
{
    int wide = 0, high = 0;
    if (std::sscanf (size.c_str(), "%dx%d", &wide, &high) != 2) return;
    on ([&] { editor()->setSize (wide, high); });
    pause (200);
    on ([&] { check (editor()->editorWindow().getWidth() == wide && editor()->editorWindow().getHeight() == high, "the editor is " + std::to_string (editor()->editorWindow().getWidth()) + " x " + std::to_string (editor()->editorWindow().getHeight())); });
}

void BreakSelfTest::Impl::steps()
{
    const fs::path lib = out / "library";
    places = out / "written";
    std::string original, loud;
    bool docks = false;
    on ([&]
    {
        std::error_code ec;
        for (const char* d : { "library", "data", "written" }) fs::remove_all (out / d, ec);      // this test's own
        fs::create_directories (out / "data");
        writeBreak (lib / "Breaks" / amen);
        writeLoud (lib / "Breaks" / loudOne);
        original = bytesOf (lib / "Breaks" / amen);
        loud = bytesOf (lib / "Breaks" / loudOne);
        if (selftest::pretended()) BreakPanel::displayHeight = [] { return selftest::usableDisplay().getHeight(); };
        start();
        docks = w.main->editorArea().getWidth() >= W::dockedMinimumWidth && w.main->editorArea().getHeight() >= W::dockedMinimumHeight;
        (void) m->addLibraries ({ lib });
    });
    selftest::needKeyboard ([this] (std::function<void()> f) { on (std::move (f)); }, [this]() -> juce::Component* { return w.window.get(); }, stopping);
    (void) until ([&] { return ! m->scanRunning() && ! m->countsBusy(); }, "the scan", 60000);
    on ([&]
    {
        check (m->organise ("self-test", [&]() -> Result<void>
        {
            virt::NewNode p; p.kind = virt::NodeKind::songProject; p.name = "Dark Jungle Track 001"; p.tempoBpm = 174;
            auto made = m->organisation().create (p);
            if (! made) return made.error();
            if (auto r = m->organisation().addItems (*made, { { contracts::ItemRef::Kind::sample, number (std::string ("SELECT id FROM sample_files WHERE filename = '") + amen + "'") } }); ! r) return r.error();
            return {};
        }), "(a song project of 174 BPM holds the break)");
        m->rebuildTree();
    });
    for (const bool docked : { true, false })
    {
        where = docked ? "docked: " : "own window: ";
        if (docked && ! docks) { const auto d = selftest::wholeDisplay(); std::printf ("not run: the display is %d x %d: the editor inside the main window\n", d.getWidth(), d.getHeight()); continue; }
        showEditor (docked);
        if (editor() == nullptr) return;
        work (docked ? "docked" : "window");
        if (docked) byKeyboard();
        breakOut (docked ? "docked" : "window");
        if (! docked) { hitsKit ("window"); refusals ("window"); folderWindow ("window"); races ("window"); }
        closeEditors();
    }
    veryLoud();
    if (! selftest::pretended())
        for (const auto& [size, scale] : { std::pair { "1220x748", 1.f }, { "1680x1014", 1.f }, { "1220x748", 1.15f }, { "1680x1014", 1.15f } })
        {
            const std::string name = std::string (size) + (scale > 1 ? "-115-percent" : "");
            where = name + ": ";
            on ([&, s = scale] { juce::Desktop::getInstance().setGlobalScaleFactor (s); });
            pause (200);
            showEditor (false);
            if (editor() == nullptr) return;
            exactSize (size);
            work (name);
            breakOut (name);
            closeEditors();
        }
    on ([&] { juce::Desktop::getInstance().setGlobalScaleFactor (1.f); });
    where.clear();
    on ([&] { check (lost == 0, "every press reached what it was meant for" + (lost > 0 ? ": " + std::to_string (lost) + " did not" : std::string())); });
    on ([&] { check (m->database().checkIntegrity (false).ok, "the library is whole"); });
    on ([&] { stop(); check (bytesOf (lib / "Breaks" / amen) == original && bytesOf (lib / "Breaks" / loudOne) == loud && tree (lib).size() == 3, "both originals are unchanged, byte for byte, and nothing was added beside it: " + xxh3_128 (original.data(), original.size()).hex()); });
}

BreakSelfTest::BreakSelfTest (fs::path out, SaveAndAddSelfTest::MakeWindow make, std::function<void (int)> done) : impl (std::make_unique<Impl>())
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
        std::printf ("break self-test: %d of %d checks passed\n", p->checks - p->failures, p->checks);
        std::fflush (stdout);
        juce::MessageManager::callAsync ([done = p->done, rc = p->failures == 0 && p->checks > 0 ? 0 : 1] { done (rc); });
    });
}

BreakSelfTest::~BreakSelfTest()
{
    impl->stopping = true;
    if (impl->worker.joinable()) impl->worker.join();
    impl->stop();
}

} // namespace sv::gui
