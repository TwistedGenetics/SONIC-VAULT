#include "ListsSelfTest.h"
#include "SelfTestWindow.h"
#include "AppModel.h"
#include "GroupsPanel.h"
#include "Inspector.h"
#include "MainComponent.h"
#include "Settings.h"
#include "StallMonitor.h"
#include "Synthetic.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include "sv/contracts/PcmAccess.h"
#include "sv/core/Hash.h"
#include "sv/editor/RecipeStore.h"
#include "sv/recipe/Recipe.h"
#include "sv/library/Edits.h"
#include "sv/library/Library.h"
#include "sv/search/SmartQuery.h"
#include "sv/virtual/Organiser.h"
#include <atomic>
#include <cstdio>
#include <set>
#include <thread>

namespace sv::gui {
namespace fs = std::filesystem;

struct ListsSelfTest::Impl
{
    fs::path out;
    std::function<void (int)> done;
    std::unique_ptr<AppModel> m;
    std::unique_ptr<MainComponent> main;
    int checks = 0, failures = 0, savedLayouts = 0;
    std::atomic<bool> stopping { false };
    std::thread worker;
    selftest::HeldWindows system;
    selftest::Hand mouse;
    /** The window has the keyboard, or the self-test ends. */
    /** Brings a target under the mouse, in a step of its own, waited for by the app's own messages. */
    void reachable (std::function<selftest::Target()> t)
    {
        const auto leftover = selftest::bringThere ([this] (std::function<void()> f) { on (std::move (f)); }, t, stopping);
        if (! leftover.empty()) on ([&] { check (false, leftover); });
    }
    bool stepRunning = false;
    void keyboard() { selftest::needKeyboard ([this] (std::function<void()> f) { on (std::move (f)); }, [this] { return main.get(); }, stopping); }

    // ---- the worker's side -----------------------------------------------------------------------------------
    /** Runs f on the message thread and waits for it. */
    void on (std::function<void()> f)
    {
        if (stopping) return;
        auto ready = std::make_shared<juce::WaitableEvent>();
        auto changed = std::make_shared<bool> (false);               // the order of the windows: the display is waited for before the next step (run 286)
        juce::MessageManager::callAsync ([this, f = std::move (f), ready, changed] { { const selftest::OneStep one (stepRunning); if (one.alone()) f(); else check (false, one.fault); } *changed = selftest::LateOrder::orderChanged(); ready->signal(); });
        while (! ready->wait (50)) if (stopping) return;
        if (*changed) selftest::displayFollows ([this] (std::function<void()> g) { on (std::move (g)); }, stopping);
    }
    bool ask (const std::function<bool()>& f) { auto r = std::make_shared<bool> (false); on ([f, r] { *r = f(); }); return *r; }
    /** Waits until f is true, looked at on the message thread between the application's own messages. */
    bool until (const std::function<bool()>& f, int ms = 20000)
    {
        for (int waited = 0; waited < ms && ! stopping; waited += 15) { if (ask (f)) return true; juce::Thread::sleep (15); }
        return false;
    }
    void settle() { (void) until ([this] { return ! m->scanRunning() && ! m->countsBusy(); }); juce::Thread::sleep (40); }
    void check (bool ok, const std::string& what)
    {
        std::fprintf (stdout, "%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
        std::fflush (stdout);
        ++checks;
        if (! ok) ++failures;
    }

    // ---- hands: everything through the window's peer ------------------------------------------------------------
    juce::int64 clock = 0;                                      // clicks far enough apart that two are not a double-click
    static constexpr int left = juce::ModifierKeys::leftButtonModifier, cmd = juce::ModifierKeys::commandModifier;
    void event (juce::Point<float> at, int mods)
    {
        clock = std::max (clock + 12, juce::Time::currentTimeMillis());
        const bool goes = mouse.goes (*main, at, juce::ModifierKeys (mods).isAnyMouseButtonDown());
        juce::ModifierKeys::currentModifiers = juce::ModifierKeys (mods);         // the system's window code sets the keys held, then tells of the mouse
        if (auto* peer = main->getPeer(); peer != nullptr && goes)
            peer->handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, at, juce::ModifierKeys (mods), juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation, clock);
    }
    juce::Point<float> in (juce::Component& c, juce::Point<float> p) { return main->getLocalPoint (&c, p); }
    juce::Point<float> middle (juce::Component& c) { return in (c, c.getLocalBounds().toFloat().getCentre()); }
    void click (juce::Component& c, juce::Point<float> p, int extra = 0, int times = 1)
    {
        const auto at = in (c, p);
        clock = std::max (clock, juce::Time::currentTimeMillis()) + 1000;
        for (int i = 0; i < times; ++i) { event (at, extra); event (at, left | extra); event (at, extra); }
    }
    void drag (juce::Point<float> from, juce::Point<float> to)
    {
        clock = std::max (clock, juce::Time::currentTimeMillis()) + 1000;
        event (from, 0);
        event (from, left);
        for (int i = 1; i <= 8; ++i) event (from + (to - from) * ((float) i / 8.0f), left);
        event (to, 0);
    }
    /** Files dragged in by the system, from the Finder. */
    void dropFiles (const juce::StringArray& files, juce::Point<float> at, juce::String* said = nullptr)
    {
        auto* peer = main->getPeer();
        juce::ComponentPeer::DragInfo info;
        info.files = files;
        for (int i = 3; i >= 0; --i) { info.position = (at + juce::Point<float> (0, (float) i * 4)).toInt(); (void) peer->handleDragMove (info); }
        if (said != nullptr) *said = main->groupsBrowser().dropText();
        (void) peer->handleDragDrop (info);
    }
    Browser& list (ListId l) { return l == ListId::groups ? main->groupsBrowser() : main->browser(); }
    /** The row in sight, as a person scrolls to it: with the wheel, over that list. */
    void bring (ListId l, int row)
    {
        auto& c = list (l);
        for (int i = 0; i < 200; ++i)
        {
            const auto r = c.boundsOfRow (row);
            const bool above = r.getY() < 90, below = r.getBottom() > (float) c.getHeight() - 14;
            if (! above && ! below) return;
            const double was = c.scrollPosition();
            juce::MouseWheelDetails w {};
            w.deltaY = above ? 0.1f : -0.1f;
            clock = std::max (clock + 12, juce::Time::currentTimeMillis());
            if (auto* peer = main->getPeer()) peer->handleMouseWheel (juce::MouseInputSource::InputSourceType::mouse, middle (c), clock, w);
            if (c.scrollPosition() == was) return;                 // at an end
        }
    }
    juce::Point<float> rowAt (ListId l, int row) { bring (l, row); return in (list (l), list (l).boundsOfRow (row).getCentre()); }
    void clickRow (ListId l, int row, int extra = 0, int times = 1) { bring (l, row); click (list (l), list (l).boundsOfRow (row).getCentre(), extra, times); }
    void clickFolder (ListId l, const juce::String& name)
    {
        auto& p = main->pathOf (l);
        for (int i = 0; i < (int) p.folders().size(); ++i) if (p.folders()[(std::size_t) i].text == name) { click (p, p.folderBounds (i).getCentre()); return; }
        std::fprintf (stdout, "no button for %s\n", name.toRawUTF8());
    }
    void snap (const std::string& name, float scale = 1.0f)
    {
        const auto img = main->createComponentSnapshot (main->getLocalBounds(), true, scale);
        juce::File file (juce::String::fromUTF8 (pathToUtf8 (out / name).c_str()));
        file.deleteFile();
        juce::FileOutputStream f (file);
        std::fprintf (stdout, "%s %s\n", f.openedOk() && juce::PNGImageFormat().writeImageToStream (img, f) ? "rendered" : "COULD NOT RENDER", name.c_str());
    }

    // ---- what a list shows ------------------------------------------------------------------------------------
    struct Seen
    {
        std::int64_t count = 0;
        std::vector<std::int64_t> ids, chosen;
        std::int64_t current = 0;
        Source source;
        bool operator== (const Seen&) const = default;
    };
    Seen see (ListId l)
    {
        const AppModel::ListScope here (*m, l);
        Seen s;
        s.count = m->resultCount();
        for (int i = 0; i < (int) s.count; ++i) if (const auto* r = m->row (i)) s.ids.push_back (r->id);
        for (const auto& r : m->selection().items()) s.chosen.push_back (r.id);
        if (const auto* r = m->row (m->selectedIndex())) s.current = r->id;
        s.source = m->source();
        return s;
    }
    std::int64_t countOf (ListId l) { const AppModel::ListScope here (*m, l); return m->resultCount(); }
    bool pending (ListId l) { const AppModel::ListScope here (*m, l); return m->resultsPending(); }
    int ratingShown (ListId l, std::int64_t id)
    {
        const AppModel::ListScope here (*m, l);
        for (int i = 0; i < (int) m->resultCount(); ++i) if (const auto* r = m->row (i); r && r->id == id) return r->rating;
        return -1;
    }
    std::int64_t node (virt::NodeKind kind, const std::string& name, std::optional<std::int64_t> parent)
    {
        virt::NewNode n;
        n.kind = kind; n.name = name;
        if (parent) n.parent = virt::NodeId { *parent };
        std::int64_t id = 0;
        m->organise ("self-test", [&]() -> sv::Result<void> { auto r = m->organisation().create (n); if (! r) return r.error(); id = r->value; return {}; });
        return id;
    }
    void put (std::int64_t where, const std::vector<std::int64_t>& ids)
    {
        std::vector<virt::ItemRef> refs;
        for (auto id : ids) refs.push_back ({ virt::ItemRef::Kind::sample, id });
        m->organise ("self-test", [&]() -> sv::Result<void> { auto r = m->organisation().addItems (virt::NodeId { where }, refs); if (! r) return r.error(); return {}; });
    }
    juce::StringArray filesOf (const std::vector<std::int64_t>& ids)
    {
        juce::StringArray f;
        for (auto id : ids) f.add (juce::String::fromUTF8 (pathToUtf8 (m->absolutePath (id)).c_str()));
        return f;
    }
    std::vector<std::int64_t> samplesOf (std::int64_t library)
    {
        std::vector<std::int64_t> v;
        auto st = m->database().prepare ("SELECT id FROM sample_files WHERE library_id = ?1 ORDER BY id");
        st.bind (1, library);
        while (st.step()) v.push_back (st.int64 (0));
        return v;
    }
    void steps();

    // ---- times (--rows) ---------------------------------------------------------------------------------------
    /** The longest time the message thread did not come back to a 5 ms timer. */
    struct Beat final : juce::Timer
    {
        double last = 0, longest = 0;
        void start() { last = juce::Time::getMillisecondCounterHiRes(); longest = 0; startTimer (5); }
        void timerCallback() override { const auto now = juce::Time::getMillisecondCounterHiRes(); longest = std::max (longest, now - last); last = now; }
    };
    std::unique_ptr<Beat> beat;
    int rows = 0;
    /** Five runs; the limit is on the longest. `before` (not timed) makes each run the same. With `off`, every run is followed by
        one of the same action with the area off (this build's window of 3e40c8d6), so both met the same noise of the machine. */
    struct Off { std::function<void()> action, before; };
    void timed (const std::string& what, const std::function<void()>& f, const std::function<void()>& before = {}, const std::optional<Off>& off = {});
    struct Held { std::vector<double> held; std::vector<std::string> why; };
    void once (Held& to, const char* which, int run, const std::function<void()>& f, const std::function<void()>& before);
    int times = 0, timesOver = 0;
    void measure();
};

static constexpr int limitMs = 50;

void ListsSelfTest::Impl::once (Held& to, const char* which, int run, const std::function<void()>& f, const std::function<void()>& before)
{
    if (before) { on (before); juce::Thread::sleep (120); settle(); juce::Thread::sleep (120); }
    on ([&] { if (! beat) beat = std::make_unique<Beat>(); StallMonitor::get().reset(); beat->start(); });
    juce::Thread::sleep (30);
    on (f);
    juce::Thread::sleep (150);
    settle();
    juce::Thread::sleep (150);
    on ([&]
    {
        beat->stopTimer();
        to.held.push_back (beat->longest);
        if (beat->longest > limitMs)
            for (const auto& t : StallMonitor::get().totals())
                if (t.maxMs >= 4) { char line[160]; std::snprintf (line, sizeof line, "        run %d %s: %-36s %3lld times, longest %.1f ms", run, which, t.name.c_str(), (long long) t.count, t.maxMs); to.why.push_back (line); }
    });
}

void ListsSelfTest::Impl::timed (const std::string& what, const std::function<void()>& f, const std::function<void()>& before, const std::optional<Off>& off)
{
    Held now, was;
    for (int i = 1; i <= 5; ++i)
    {
        once (now, "groups on", i, f, before);
        if (! off) continue;
        const auto area = [this] (bool isOn) { on ([this, isOn] { main->setGroupsArea (isOn); }); juce::Thread::sleep (250); settle(); juce::Thread::sleep (150); };
        area (false);
        once (was, "area off ", i, off->action, off->before);
        area (true);
    }
    if (now.held.size() != 5) return;
    const auto say = [] (Held& h) { std::sort (h.held.begin(), h.held.end()); char t[80]; std::snprintf (t, sizeof t, "median %.1f, longest %.1f ms", h.held[2], h.held.back()); return std::string (t); };
    std::string text = what + ": " + say (now);
    const bool over = now.held.back() > limitMs, offOver = off && was.held.size() == 5 && was.held.back() > limitMs;
    if (off && was.held.size() == 5) { std::sort (was.held.begin(), was.held.end()); text += "   | area off: " + say (was) + (offOver ? " (over the limit too)" : ""); }
    ++times;
    if (over) ++timesOver;
    std::fprintf (stdout, "%s  %s\n", over ? "FAIL time" : "ok   time", text.c_str());
    for (const auto* h : { &now, &was }) for (const auto& w : h->why) std::fprintf (stdout, "%s\n", w.c_str());
    std::fflush (stdout);
}

void ListsSelfTest::Impl::measure()
{
    const auto L = ListId::library, G = ListId::groups;
    std::vector<std::int64_t> folders, ids;
    on ([&]
    {
        std::error_code ec;
        fs::remove_all (out / "library", ec);
        fs::create_directories (out / "library" / "data");
        AppModel::Options o;
        o.database = out / "library" / "data" / "library.sqlite"; o.peaks = out / "library" / "data" / "peaks.sqlite";
        o.audio = false; o.simulatedAudio = true; o.watchFolders = false; o.autoUpdate = false;
        {
            auto db = db::openLibraryDatabase (o.database);
            (void) svault::generateRows (*db, rows, 1);
            virt::Organiser org (*db);
            auto st = db->prepare ("SELECT id FROM sample_files ORDER BY id LIMIT 3000");
            while (st.step()) ids.push_back (st.int64 (0));
            (void) org.batch ("5,000 folders", [&]() -> sv::Result<void>
            {
                for (int d = 0; d < 20; ++d)
                {
                    virt::NewNode n; n.kind = virt::NodeKind::group; n.name = "Divider " + std::to_string (d);
                    const auto top = org.create (n);
                    if (! top) return top.error();
                    for (int f = 0; f < 249; ++f)
                    {
                        virt::NewNode k; k.kind = virt::NodeKind::folder; k.name = "Folder " + std::to_string (f); k.parent = *top;
                        const auto r = org.create (k);
                        if (! r) return r.error();
                        folders.push_back (r->value);
                    }
                }
                std::vector<virt::ItemRef> refs;
                for (auto id : ids) refs.push_back ({ virt::ItemRef::Kind::sample, id });
                if (auto r = org.addItems (virt::NodeId { folders[0] }, refs); ! r) return r.error();
                refs.resize (40);
                if (auto r = org.addItems (virt::NodeId { folders[1] }, refs); ! r) return r.error();
                return {};
            });
        }
        m = std::make_unique<AppModel> (o);
        m->setOrganisationSidebar (true);
        main = std::make_unique<MainComponent> (*m);
        main->setSize (1600, 1000);
        main->setGroupsArea (true);
        main->addToDesktop (0);
        main->setVisible (true);
        for (const auto x : { L, G }) { const AppModel::ListScope here (*m, x); m->setView (View::list); }
    });
    juce::Thread::sleep (500);
    settle();
    on ([&] { std::fprintf (stdout, "%lld samples, %d folders in 20 dividers; the first folder holds %d samples, the second 40\n", (long long) (std::int64_t) countOf (L), (int) folders.size(), (int) ids.size()); });
    if (folders.size() < 2) { check (false, "the folders were made"); return; }
    const auto small = [&] { main->showInGroups (folders[1]); };
    const auto large = [&] { main->showInGroups (folders[0]); };
    int stars = 0;
    const auto rate = [&] { m->setRating (*m->selectedId(), 1 + (stars++ % 5)); };
    const auto all = [&] { m->setSource (Source()); };
    const auto off3000 = [&] { m->setSource (sourceOfNode (*m, folders[0])); };
    timed ("a folder of 40 samples shown below", small, large, Off { [&] { m->setSource (sourceOfNode (*m, folders[1])); }, off3000 });
    on (all);
    timed ("a folder of 3,000 samples shown below", large, small, Off { off3000, all });
    on ([&] { all(); large(); });
    timed ("a click above", [&] { clickRow (L, 2); }, [&] { clickRow (G, 3); }, Off { [&] { clickRow (L, 2); }, [&] { clickRow (L, 4); } });
    on (large);
    timed ("a click below", [&] { clickRow (G, 1); }, [&] { clickRow (L, 3); });
    const auto both = [&]
    {
        // The library's search finds the very sample chosen below, so both lists show it.
        large();
        clickRow (G, 1);
        const auto name = m->database().scalarText ("SELECT filename FROM sample_files WHERE id = " + std::to_string (*m->selectedId()));
        m->setQueryText (juce::String::fromUTF8 (name.c_str()));
    };
    on (both);
    settle();
    on ([&]
    {
        const auto id = *m->selectedId();
        rate();
        const int now = ratingShown (G, id);
        check (now > 0 && ratingShown (L, id) == now && countOf (G) == 3000, "a rating shows at once in both lists, with a folder of 3,000 below");
    });
    const auto one = [&] { m->select (0, false); };
    timed ("a rating of a sample that both lists show", rate, both, Off { rate, one });
    timed ("its Undo", [&] { m->undo(); }, [&] { both(); rate(); }, Off { [&] { m->undo(); }, [&] { one(); rate(); } });
    const auto refresh = [&] { m->refresh (true); };
    on ([&] { m->setQueryText ({}); });
    timed ("a refresh, as after a scan, the folder of 3,000 below", refresh, large, Off { refresh, all });
    timed ("a refresh with the folder of 40 below", refresh, small, Off { refresh, all });
    timed ("the bar dragged", [&] { const auto b = main->halvesBar().toFloat().getCentre(); drag (b, b + juce::Point<float> (0, stars++ % 2 == 0 ? -80.0f : 80.0f)); });
    on (large);
    timed ("the wheel over the lower list", [&] { bring (G, 200); }, [&] { bring (G, 0); });
    on (small);
    timed ("three samples dragged onto the folder", [&] { drag (rowAt (L, m->selectedIndex()), middle (main->groupsBrowser())); }, [&]
    {
        static int at = 60;                                       // three others each time
        clickRow (L, at); clickRow (L, at + 1, cmd); clickRow (L, at + 2, cmd);
        at += 3;
    });
    timed ("Groups closed", [&] { main->groupsPanel()->setOpen (false); }, [&] { main->groupsPanel()->setOpen (true); });
    on ([&] { main->groupsPanel()->setOpen (false); clickRow (L, 1); });
    timed ("a rating with Groups closed", rate);
    timed ("a refresh with Groups closed", refresh);
    on (large);
    timed ("Groups opened on the folder of 3,000", [&] { main->groupsPanel()->setOpen (true); }, [&] { main->groupsPanel()->setOpen (false); });
    std::fprintf (stdout, "%d of %d time(s) over %d ms\n", timesOver, times, limitMs);
}

void ListsSelfTest::Impl::steps()
{
    using Ids = std::vector<std::int64_t>;
    const auto L = ListId::library, G = ListId::groups;
    std::int64_t first = 0, second = 0, divider = 0, breaks = 0, amen = 0, smart = 0;
    Ids a, b;
    on ([&]
    {
        std::error_code ec;
        fs::remove_all (out / "library", ec);
        svault::generateLibrary (out / "library" / "First", 24, 5);
        svault::generateLibrary (out / "library" / "Second", 6, 6);
        AppModel::Options o;
        o.database = out / "library" / "data" / "library.sqlite"; o.peaks = out / "library" / "data" / "peaks.sqlite";
        o.audio = false; o.simulatedAudio = true; o.watchFolders = false; o.autoUpdate = false;
        m = std::make_unique<AppModel> (o);
        m->setOrganisationSidebar (true);
        main = std::make_unique<MainComponent> (*m);
        main->setSize (1600, 1000);
        main->onLayoutChanged = [this] { ++savedLayouts; };
        main->setGroupsArea (true);
        main->setTopLeftPosition (selftest::usableDisplay().getPosition());
        main->addToDesktop (0);
        main->setVisible (true);
        (void) m->addLibraries ({ out / "library" / "First", out / "library" / "Second" });
        first = m->database().scalarInt ("SELECT id FROM libraries WHERE name = 'First'");
        second = m->database().scalarInt ("SELECT id FROM libraries WHERE name = 'Second'");
    });
    keyboard();
    juce::Thread::sleep (100);
    settle();
    on ([&]
    {
        a = samplesOf (first); b = samplesOf (second);
        divider = node (virt::NodeKind::group, "Jungle", {});
        breaks = node (virt::NodeKind::folder, "Breaks", divider);
        amen = node (virt::NodeKind::folder, "Amen", breaks);
        put (breaks, { a[0], b[0] });
        search::SmartQuery any;                              // two rules, any of them: found on a worker
        any.match = search::SmartQuery::Match::any;
        any.minRating = 4;
        any.favouritesOnly = true;
        std::string error;
        if (const auto id = m->createSmartFolder ("Best", divider, any, {}, error)) smart = *id; else std::fprintf (stdout, "no smart folder: %s\n", error.c_str());
    });
    settle();
    const auto all = (std::int64_t) (a.size() + b.size());
    check (a.size() == 24 && b.size() == 6 && smart > 0, "(two libraries, a divider, two folders and a smart folder)");
    if (a.size() != 24 || b.size() != 6 || smart == 0) return;

    // 1. all four in view, one bar over both sides
    on ([&]
    {
        main->showInGroups (breaks);
        auto& side = main->sidebarView(); auto& g = *main->groupsPanel(); auto& up = main->browser(); auto& low = main->groupsBrowser();
        const auto bar = main->halvesBar();
        check (side.isVisible() && g.isVisible() && up.isVisible() && low.isVisible() && side.getBottom() == up.getBottom() && g.getBottom() == low.getBottom()
                   && bar.getX() == side.getX() && bar.getRight() == up.getRight() && bar.getY() == side.getBottom() && bar.getBottom() == g.getY(),
               "Libraries, Groups and both sample lists are in view at once, and one bar runs across both sides");
        const auto l = see (L), s = see (G);
        check (l.count == all && s.ids == Ids { a[0], b[0] }, "a Groups folder shows its own samples below (" + std::to_string (s.count) + "); the library above is as it was (" + std::to_string (l.count) + ")");
        snap ("lists-1-both.png");
        for (const auto x : { L, G }) { const AppModel::ListScope here (*m, x); m->setView (View::list); }
        snap ("lists-1-both-as-lists.png");
    });

    // 2. one selection, and the information about the sample chosen last
    on ([&] { clickRow (L, 3); });
    settle();
    on ([&]
    {
        const auto l = see (L), s = see (G);
        check (m->activeList() == L && l.chosen.size() == 1 && l.current == l.ids[3] && m->selectedId() == l.ids[3] && s.chosen.empty(), "a click above: that sample is chosen, and the information is about it");
        clickRow (G, 1);
    });
    settle();
    on ([&]
    {
        const auto l = see (L), s = see (G);
        check (m->activeList() == G && s.chosen == Ids { b[0] } && m->selectedId() == b[0] && l.chosen.empty() && l.source == Source(), "a click below: that one is chosen, and the one above no longer is");
        check (main->keyPressed (juce::KeyPress (juce::KeyPress::upKey)) && m->selectedId() == a[0] && see (L).count == all, "the arrow keys go through the list clicked last");
    });

    // 3. the search field is the upper list's, whatever is chosen
    Seen below;
    on ([&]
    {
        below = see (G);
        const auto name = m->database().scalarText ("SELECT filename FROM sample_files WHERE id = " + std::to_string (a[5]));
        main->topBar().searchField().setText (juce::String::fromUTF8 (name.c_str()), true);      // the field tells the window a message later
    });
    (void) until ([&] { return see (L).count < all; }, 5000);
    on ([&]
    {
        const auto l = see (L);
        check (l.count > 0 && l.count < all && see (G) == below && m->activeList() == G, "typing in the search field changes the upper list (" + std::to_string (l.count) + ") and neither the lower one nor what is chosen there");
        main->topBar().searchField().setText ({}, true);
    });
    (void) until ([&] { return see (L).count == all; }, 5000);
    settle();

    // 4. three samples chosen above, the folder opened below, and then they are dragged onto its samples
    Ids three;
    on ([&] { clickRow (L, 4); clickRow (L, 6, cmd); clickRow (L, 7, cmd); three = see (L).chosen; clickFolder (G, "Amen"); });
    settle();
    on ([&]
    {
        const auto l = see (L), s = see (G);
        check (three.size() == 3 && s.source.nodeId == amen && s.count == 0 && l.chosen == three && m->activeList() == L, "opening the target folder below keeps the 3 samples chosen above");
        const auto from = rowAt (L, 6), to = middle (main->groupsBrowser());
        clock = std::max (clock, juce::Time::currentTimeMillis()) + 1000;
        event (from, 0);
        event (from, left);
        for (int i = 1; i <= 8; ++i) event (from + (to - from) * ((float) i / 8.0f), left);
        const auto said = main->groupsBrowser().dropText();
        snap ("lists-2-drag.png");
        check (main->isDragAndDropActive() && said.startsWith ("Add 3 samples to Amen"), "dragging one of them drags all 3, and the list below says what the drop will do: " + said.toStdString());
        event (to, 0);
    });
    settle();
    juce::Thread::sleep (300);                                   // JUCE takes the picture of a finished drag away at its next 200 ms tick
    // From here on every group of steps makes the state it needs, so that one that failed hides nothing after it.
    bool droppedOk = false;
    juce::String said;
    on ([&]
    {
        const auto s = see (G);
        droppedOk = three.size() == 3 && s.ids.size() == 3;
        check (std::set<std::int64_t> (s.ids.begin(), s.ids.end()) == std::set<std::int64_t> (three.begin(), three.end()) && see (L).count == all, "dropped on the lower samples: all 3 are in the folder shown there, the library is unchanged");
        dropFiles (filesOf ({ a[9] }), middle (main->browser()));
        check (see (L).count == all && see (G).count == 3, "files dropped on the library's samples change nothing");
        if (! droppedOk)
        {
            main->showInGroups (amen);
            three = { a[4], a[6], a[8] };
            m->organise ("self-test", [&]() -> sv::Result<void> { Ids there; if (auto items = m->organisation().items (virt::NodeId { amen })) for (auto& i : *items) there.push_back (i.itemId);
                                                                 return there.empty() ? sv::Result<void>() : m->organisation().removeItems (there); });
            put (amen, three);
        }
        dropFiles (filesOf ({ three[0], a[9] }), middle (main->groupsBrowser()), &said);
    });
    (void) until ([&] { return see (G).count == 4; }, 3000);     // JUCE gives the drop to the list one message later
    on ([&]
    {
        check (see (G).count == 4 && said.contains ("1 is already there"), "files from outside dropped below: the new one is added, the one that is there is skipped, and that is said: " + said.toStdString());
        m->undo();
        const bool three3 = see (G).count == 3;
        m->undo();
        const bool none = see (G).count == 0;
        m->redo();
        check (three3 && none && see (G).count == 3, "Undo takes each of the two drops back, Redo puts one there again");
    });
    // Between two folders of Groups a drag moves.
    on ([&]
    {
        const auto items = [&] { const AppModel::ListScope here (*m, G); return main->groupsBrowser().itemsToDrag (0); }();
        check (items && items->fromNode == amen && items->itemIds.size() == 1 && ! main->groupsBrowser().filesToDrag (0).isEmpty(), "a sample dragged out of a Groups folder knows its folder, and has its file for outside");
    });

    // 5. results that arrive late reach the list they were made for
    on ([&]
    {
        Ids there;                                              // the folder's own two, whatever happened before
        if (auto items = m->organisation().items (virt::NodeId { breaks })) for (auto& i : *items) there.push_back (i.itemId);
        if (there.size() != 2) { m->organise ("self-test", [&] { return m->organisation().removeItems (there); }); put (breaks, { a[0], b[0] }); }
        m->setSource (Source());
    });
    on ([&] { main->showInGroups (breaks); clickRow (L, 2); });
    settle();
    on ([&]
    {
        // The library's count is being made on the worker while a sample below is clicked.
        const auto was = m->resultCountsArrived();
        m->database().exec ("UPDATE sample_files SET status = 'trashed' WHERE id = " + std::to_string (a[20]));
        m->refresh (true);
        const bool running = m->resultCountsArrived() == was && m->countsBusy();
        clickRow (G, 1);
        check (running && see (L).count == all, "(the library's count is still being made while a sample below is clicked)");
    });
    settle();
    on ([&]
    {
        const auto l = see (L), s = see (G);
        check (l.count == all - 1 && s.count == 2 && s.chosen == Ids { b[0] } && m->selectedId() == b[0],
               "the count goes to the library list (" + std::to_string (l.count) + "); the lower list keeps its " + std::to_string (s.count) + " and its sample");
        m->database().exec ("UPDATE sample_files SET status = 'analysed' WHERE id = " + std::to_string (a[20]));
        for (auto id : { a[1], a[2], a[3] }) library::setRating (m->database(), id, 5);
        m->refresh (true);
        // A smart folder below is being found on its worker while a sample above is clicked.
        main->showInGroups (smart);
        const bool finding = pending (G);
        clickRow (L, 5);
        check (finding && pending (G), "(a smart folder's rows are still being found below while a sample above is clicked)");
    });
    check (until ([&] { return ! pending (G); }), "the rows arrive");
    settle();
    on ([&]
    {
        const auto l = see (L), s = see (G);
        check (s.count == 3 && l.count == all && l.chosen.size() == 1 && m->activeList() == L && m->selectedId() == l.chosen[0] && l.source == Source(),
               "they go to the lower list (" + std::to_string (s.count) + "); the library keeps its " + std::to_string (l.count) + " and the sample chosen there");
        // And the other way round: the smart folder above, a click below.
        main->showInGroups (breaks);
        Source src; src.kind = SourceKind::smart; src.nodeId = smart; src.label = "Best";
        m->setSource (src);
        const bool finding = pending (L);
        clickRow (G, 0);
        check (finding && pending (L), "(the same smart folder above, a click below meanwhile)");
    });
    check (until ([&] { return ! pending (L); }), "the rows arrive");
    settle();
    on ([&]
    {
        const auto l = see (L), s = see (G);
        check (l.count == 3 && s.count == 2 && m->activeList() == G && m->selectedId() == a[0] && s.source.nodeId == breaks, "they go to the upper list; the lower one keeps its folder and its sample");
        m->setSource (Source());
    });

    // 6. the same sample in both lists: an edit, Undo, Redo; Delete below
    on ([&]
    {
        clickRow (G, 1);
        m->setRating (*m->selectedId(), 4);
        const bool both = ratingShown (L, b[0]) == 4 && ratingShown (G, b[0]) == 4;
        m->undo();
        const bool back = ratingShown (L, b[0]) == 0 && ratingShown (G, b[0]) == 0;
        m->redo();
        const bool again = ratingShown (L, b[0]) == 4 && ratingShown (G, b[0]) == 4;
        check (both && back && again && m->selectedId() == b[0] && m->activeList() == G, "a rating of a sample that both lists show, its Undo and its Redo are seen in both; the sample stays chosen");
        const bool taken = main->keyPressed (juce::KeyPress (juce::KeyPress::deleteKey));
        const auto l = see (L), s = see (G);
        check (taken && s.ids == Ids { a[0] } && s.chosen.empty() && l.count == all, "Delete below takes the sample out of the folder; the library still has it, and no gone sample stays chosen");
        m->undo();
        check (see (G).count == 2 && see (L).count == all, "Undo puts it back");
    });

    // 7. a scan while both lists show samples
    std::int64_t chosenBefore = 0;
    on ([&]
    {
        clickRow (G, 0);
        chosenBefore = *m->selectedId();
        fs::copy_file (m->absolutePath (a[0]), out / "library" / "First" / "added later.wav", fs::copy_options::overwrite_existing);
        m->rescan (false, 0, "lists self-test");
    });
    check (until ([&] { return ! m->scanRunning() && see (L).count == all + 1; }), "after a scan the library list has the new file");
    settle();
    on ([&]
    {
        const auto s = see (G);
        check (s.count == 2 && m->selectedId() == chosenBefore && m->activeList() == G, "and the lower list its own two and the sample chosen in it");
        // 8. the path, Up, and the buttons of folders
        main->showInGroups (amen);
        const auto p = main->pathOf (G).path();
        const bool named = p.size() == 3 && p[0].text == "Jungle" && p[1].text == "Breaks" && p[2].text == "Amen";
        const bool up = main->keyPressed (juce::KeyPress (juce::KeyPress::upKey, juce::ModifierKeys::commandModifier, 0));
        check (named && up && see (G).source.nodeId == breaks && see (L).source == Source(), "the path names the folders, and Command-Up goes one up in the list used last");
        click (main->pathOf (G), main->pathOf (G).upBounds().getCentre());
        check (see (G).source.nodeId == divider && see (G).count == 0 && main->pathOf (G).folders().size() == 2, "Up again shows the divider: it holds no samples itself, what is in it is offered");
        clickFolder (L, "First");
        const auto in1 = see (L);
        check (in1.source.kind == SourceKind::folder && in1.source.libraryId == first && in1.count == (std::int64_t) a.size() + 1 && see (G).source.nodeId == divider, "a library's button above goes into that library, and Groups stays");
        m->setSource (Source());
        main->showInGroups (breaks);
    });

    // The keyboard goes through the areas in reading order.
    on ([&]
    {
        main->sidebarView().grabKeyboardFocus();
        std::string way;
        for (int i = 0; i < 12; ++i)
        {
            auto* f = juce::Component::getCurrentlyFocusedComponent();
            const auto in1 = [&] (juce::Component& c, const char* n) { if (f != nullptr && (f == &c || c.isParentOf (f)) && way.find (n) == std::string::npos) way += n; };
            in1 (main->sidebarView(), "Libraries "); in1 (main->browser(), "samples "); in1 (*main->groupsPanel(), "Groups "); in1 (main->groupsBrowser(), "its-samples ");
            if (f == nullptr) break;
            f->moveKeyboardFocusToSibling (true);
        }
        check (way == "Libraries samples Groups its-samples ", "Tab goes from Libraries to its samples, to Groups, to its samples: " + way);
        main->groupsBrowser().grabKeyboardFocus();
        const bool chosen = main->groupsBrowser().keyPressed (juce::KeyPress (juce::KeyPress::downKey));
        check (chosen && m->activeList() == G, "with the keyboard in the lower list, the arrows choose there");
    });

    // 9. the bar, held on either side, and half and half
    reachable ([&] { const auto bar = main->halvesBar().toFloat(); return selftest::Target { main.get(), juce::Point<float> { bar.getRight() - 60, bar.getCentreY() } }; });
    int side = 0, up = 0, saved = 0, up1 = 0, side1 = 0;
    bool line1 = false;
    auto line = [&] { return main->groupsPanel()->getY() == main->pathOf (G).getY() && main->sidebarView().getBottom() == main->browser().getBottom(); };
    on ([&]
    {
        side = main->sidebarView().getBottom(); up = main->browser().getBottom(); saved = savedLayouts;
        const auto bar = main->halvesBar().toFloat();
        drag ({ bar.getRight() - 60, bar.getCentreY() }, { bar.getRight() - 60, bar.getCentreY() - 90 });
        up1 = up - main->browser().getBottom(); side1 = side - main->sidebarView().getBottom();
        line1 = line();
    });
    reachable ([&] { const auto bar = main->halvesBar().toFloat(); return selftest::Target { main.get(), juce::Point<float> { bar.getX() + 40, bar.getCentreY() } }; });
    on ([&]
    {
        const auto bar2 = main->halvesBar().toFloat();
        drag ({ bar2.getX() + 40, bar2.getCentreY() }, { bar2.getX() + 40, bar2.getCentreY() + 40 });
        const int up2 = up - main->browser().getBottom(), side2 = side - main->sidebarView().getBottom();
        check (std::abs (up1 - 90) <= 1 && up1 == side1 && line1 && std::abs (up2 - 50) <= 1 && up2 == side2 && line() && savedLayouts > saved,
               "the bar moves both sides together, held on the samples' side (" + std::to_string (up1) + ", " + std::to_string (side1) + ") or on the folders' (" + std::to_string (up2) + ", " + std::to_string (side2) + "), and is kept");
    });
    reachable ([&] { return selftest::Target { main.get(), main->halvesBar().toFloat().getCentre() }; });
    on ([&]
    {
        click (*main, main->halvesBar().toFloat().getCentre(), 0, 2);
        check (std::abs (main->sidebarView().getHeight() - main->groupsPanel()->getHeight()) <= 1 && main->panelLayout().upperShare == 0.5, "a double-click makes it half and half");
    });

    // Kept over a restart; a settings file of 3e40c8d6 has neither value: half and half, open.
    on ([&]
    {
        const auto file = out / "library" / "settings.xml", old = out / "library" / "settings-before.xml";
        PanelLayout l;
        l.upperShare = 0.31; l.groupsClosed = true; l.sidebar = 262;
        { Settings s (file); s.setPanelLayout (l); }
        const auto kept = Settings (file).panelLayout();
        {
            juce::File (juce::String::fromUTF8 (pathToUtf8 (old).c_str())).replaceWithText ("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n\n<PROPERTIES>\n  <VALUE name=\"panel.sidebar.size\" val=\"262\"/>\n"
                "  <VALUE name=\"panel.inspector.size\" val=\"410\"/>\n  <VALUE name=\"panel.rack.size\" val=\"180\"/>\n  <VALUE name=\"panel.rack.hidden\" val=\"1\"/>\n</PROPERTIES>\n");
        }
        const auto before = Settings (old).panelLayout();
        check (kept == l && before.upperShare == 0.5 && ! before.groupsClosed && before.sidebar == 262 && before.inspector == 410 && before.rack == 180 && before.rackHidden,
               "the share and closed Groups are kept over a restart; a settings file from before opens half and half, with the sizes it has");
    });

    // 10. Groups closed: the library has the room, and nothing chosen stays out of sight
    on ([&]
    {
        clickRow (G, 0);
        const int openHeight = main->browser().getHeight();
        const bool chosenBelow = m->activeList() == G && ! m->selection().empty();
        main->groupsPanel()->setOpen (false);
        check (chosenBelow && m->activeList() == L && m->selection().empty() && see (G).chosen.empty() && ! main->groupsBrowser().isVisible() && main->browser().getHeight() > openHeight + 100,
               "Groups closed: the library list has the room and is the one in use; what was chosen below no longer is");
        snap ("lists-3-groups-closed.png");
        put (breaks, { a[7] });                                 // changed while nobody sees it
        main->groupsPanel()->setOpen (true);
        const auto s = see (G);
        check (s.count == 3 && s.source.nodeId == breaks && main->browser().getHeight() == openHeight, "open again: the folder as it is now, at the size it had");
    });

    // 11. the tabs change only the upper samples
    on ([&]
    {
        clickRow (G, 2);
        const auto before = see (G);
        bool same = true, shown = true;
        for (int tab : { 1, 2, 3, 0 })
        {
            main->selectTab (tab);
            same = same && see (G) == before && m->selectedId() == a[7];
            shown = shown && main->groupsBrowser().isVisible() && main->groupsPanel()->isVisible() && main->sidebarView().isVisible() && main->inspector().isVisible();
            snap ("lists-4-tab" + std::to_string (tab) + ".png");
        }
        // Each tab keeps its own list; a library chosen beside Collections is Browse again.
        main->selectTab (1);
        const bool bar = main->collectionsBar() != nullptr && main->collectionsBar()->isVisible() && see (L).count == 0;
        if (bar) main->collectionsBar()->onChoose (breaks);
        const bool listed = see (L).source.nodeId == breaks && see (L).count > 0 && main->collectionsBar()->chosen() == breaks;
        snap ("lists-4-collection-chosen.png");
        main->selectTab (0);
        const bool browse = see (L).source == Source() && main->collectionsBar() == nullptr;
        main->selectTab (1);
        const bool back = see (L).source.nodeId == breaks;
        m->setSource (Source());                                // All Samples in the sidebar
        check (bar && listed && browse && back && see (L).source == Source() && main->topBar().activeTab == 0 && see (G).source.nodeId == breaks,
               "the Collections tab offers collections above the upper samples, keeps the one chosen, and going to the library is Browse again ("
                   + std::to_string (bar) + std::to_string (listed) + std::to_string (browse) + std::to_string (back) + std::to_string (main->topBar().activeTab) + ")");
        check (same && shown, "Collections, Pack builder and Review change only the upper samples; Libraries, Groups, its samples and the information stay");
    });

    // 12. a library removed while both lists show its samples, and while the folder with one of them is being read on the worker
    on ([&] { m->setLongFolderForTests (0); main->showInGroups (breaks); m->refresh (true); });
    on ([&]
    {
        const bool during = m->longFolderReading();
        m->organise ("self-test", [&]() -> sv::Result<void>
        {
            Ids gone;                                           // a library whose samples are in folders cannot be removed
            if (auto items = m->organisation().items (virt::NodeId { breaks })) for (auto& i : *items) if (i.ref.id == b[0]) gone.push_back (i.itemId);
            return m->organisation().removeItems (gone);
        });
        int above = 0;
        { const auto l = see (L); for (int i = 0; i < (int) l.ids.size(); ++i) if (l.ids[(std::size_t) i] == b[1]) above = i; }
        m->select (above, false);
        bool removed = true;
        try { m->removeLibrary (second); } catch (const std::exception& e) { removed = false; std::fprintf (stdout, "not removed: %s\n", e.what()); }
        const auto l = see (L), s = see (G);
        const std::set<std::int64_t> left (l.ids.begin(), l.ids.end());
        for (auto id : b) removed = removed && left.count (id) == 0;
        check (during && removed && l.count == (std::int64_t) a.size() + 1 && s.ids == Ids { a[0], a[7] }, "a library removed while a folder with one of its samples is read again: they leave both lists at once, the others stay (reading " + std::to_string (during) + ")");
    });
    settle();
    on ([&]
    {
        const auto l = see (L), s = see (G);
        bool none = true;
        for (auto id : b) none = none && std::find (l.ids.begin(), l.ids.end(), id) == l.ids.end() && std::find (s.ids.begin(), s.ids.end(), id) == s.ids.end();
        check (none && s.ids == Ids { a[0], a[7] } && ! m->longFolderReading(), "and the rows read before it was removed do not bring them back: nothing of it can be played, edited or dragged");
        m->setLongFolderForTests (300);
    });

    // 12b. A refresh reads a long folder on a worker (here every folder counts as long). What happens meanwhile wins.
    const auto reading = [&] { return m->longFolderReading(); };
    const auto startRead = [&]
    {
        on ([&] { m->refresh (true); });
        return until (reading, 3000);                              // the read has begun; its rows come back in a message of their own
    };
    on ([&]
    {
        m->setLongFolderForTests (0);
        put (breaks, { a[10], a[11], a[12], a[13], a[14], a[15], a[16], a[17], a[18], a[19] });
        clickRow (G, 6);
    });
    settle();
    {
        Seen before;
        double scroll = 0;
        int taken = 0;
        bool emptied = false;
        on ([&]
        {
            before = see (G); scroll = main->groupsBrowser().scrollPosition(); taken = m->longFolderReadsTaken();
            m->refresh (true);
        });
        (void) until ([&] { emptied = emptied || !(see (G) == before); return m->longFolderReadsTaken() > taken; }, 5000);
        settle();
        on ([&] { check (! emptied && see (G) == before && main->groupsBrowser().scrollPosition() == scroll && before.chosen.size() == 1 && scroll > 0,
                         "a refresh of a long folder: its rows stay in sight until the new ones are there; the chosen row and the scroll place stay"); });
    }
    {
        // D-61: rows read again that are exactly those shown are not made and drawn again; one changed field and they are.
        int same = 0, taken = 0;
        std::int64_t id = 0;
        on ([&] { same = m->longFolderReadsUnchanged(); taken = m->longFolderReadsTaken(); id = see (G).ids[2]; m->refresh (true); });
        (void) until ([&] { return m->longFolderReadsTaken() > taken; }, 5000);
        settle();
        bool skipped = false;
        on ([&]
        {
            skipped = m->longFolderReadsUnchanged() == same + 1;
            same = m->longFolderReadsUnchanged(); taken = m->longFolderReadsTaken();
            auto elsewhere = db::Database::open (out / "library" / "data" / "library.sqlite");     // as the scan's worker writes: by another connection
            auto st = elsewhere->prepare ("UPDATE sample_files SET duration_ms = 4321 WHERE id = ?1");
            st.bind (1, id);
            st.step();
            m->refresh (true);
        });
        (void) until ([&] { return m->longFolderReadsTaken() > taken; }, 5000);
        settle();
        on ([&]
        {
            const AppModel::ListScope here (*m, G);
            const auto* r = m->row (2);
            check (skipped && m->longFolderReadsUnchanged() == same && r != nullptr && r->id == id && r->durationMs == 4321,
                   "a folder read again unchanged is left as it is; one value changed by a scan and the list shows it");
        });
    }
    {
        std::int64_t id = 0;
        bool during = false, seenAtOnce = false;
        on ([&]
        {
            // In one go: the read is started by the message the refresh posts, so the edit is made while it runs.
            id = *m->selectedId();
            m->refresh (true);
        });
        on ([&]
        {
            during = m->longFolderReading();
            m->setRating (id, 3);
            seenAtOnce = ratingShown (G, id) == 3 && ratingShown (L, id) == 3;
        });
        settle();
        on ([&] { check (during && seenAtOnce && ratingShown (G, id) == 3 && ratingShown (L, id) == 3 && m->selectedId() == id,
                         "a rating given while the folder is read again shows at once in both lists, and the older rows do not take it back (reading " + std::to_string (during) + ")"); });
    }
    {
        Ids moved;
        bool during = false;
        on ([&] { m->refresh (true); });
        on ([&]
        {
            during = m->longFolderReading();
            const AppModel::ListScope here (*m, G);
            m->moveManualItem (0, 4);
            moved = see (G).ids;
        });
        settle();
        on ([&] { const auto now = see (G).ids; check (during && now == moved && now.size() == 12 && now[4] == a[0], "an order changed while the folder is read again stays (reading " + std::to_string (during) + ")"); m->undo(); });
    }
    {
        std::int64_t gone = 0;
        bool during = false, absent = false;
        on ([&]
        {
            // A sample taken out of the library while the rows are read: as removing its library does it.
            gone = a[15];
            m->refresh (true);
        });
        on ([&]
        {
            during = m->longFolderReading();
            m->organise ("self-test", [&]() -> sv::Result<void>
            {
                Ids items;
                if (auto all1 = m->organisation().items (virt::NodeId { breaks })) for (auto& i : *all1) if (i.ref.id == gone) items.push_back (i.itemId);
                return m->organisation().removeItems (items);
            });
            const auto s = see (G);
            absent = std::find (s.ids.begin(), s.ids.end(), gone) == s.ids.end();
        });
        settle();
        on ([&]
        {
            const auto s = see (G);
            check (during && absent && std::find (s.ids.begin(), s.ids.end(), gone) == s.ids.end() && s.count == 11,
                   "a sample taken out while the folder is read again does not come back with the older rows: nothing can play, edit or drag it there (reading " + std::to_string (during) + ")");
            m->setLongFolderForTests (300);
        });
    }

    // The information follows every sample clicked, in either half and also an edited one, whatever tab a folder had opened.
    {
        auto& info = main->inspector();
        std::int64_t edited = 0;
        juce::String nameA, nameB, wrong;
        const auto folderRow = [&] { (void) main->groupsPanel()->scrollToRow (amen); click (*main->groupsPanel(), main->groupsPanel()->rowBounds (amen).toFloat().getCentre()); };
        const auto rowName = [&] (ListId l, int row) { const AppModel::ListScope here (*m, l); const auto* r = m->row (row); return r != nullptr ? juce::String (r->filename) : juce::String(); };
        const auto expect = [&] (const char* step, const juce::String& name)
        {
            if (info.folderTabShown() || name.isEmpty() || info.shownSampleName() != name)
                wrong << step << ": \"" << info.shownSampleName() << "\" for \"" << name << "\"" << (info.folderTabShown() ? " (the Folder tab)" : "") << "; ";
        };
        const auto expectFolder = [&] (const char* step) { if (! info.folderTabShown()) wrong << step << ": not the Folder tab; "; };
        const auto step = [&] (const std::function<void()>& act, const std::function<void()>& seen) { on (act); settle(); if (seen) on (seen); };
        on ([&]
        {
            auto st = m->database().prepare ("SELECT uuid, lower(hex(audio_hash)), sample_rate, channels, frames FROM sample_files WHERE id = ?1");
            st.bind (1, a[20]); st.step();
            auto recipe = recipe::makeNeutral ({ st.text (0), contracts::hashText (st.text (1)), st.int64 (2), st.int64 (3), st.int64 (4) });
            recipe.region.endFrame = st.int64 (4) / 2;
            st.reset();
            if (const auto v = editor::RecipeStore (m->database()).create (a[20], "Two bars", recipe)) edited = v->id;
            m->organise ("self-test", [&]() -> sv::Result<void> { auto r = m->organisation().addItems (virt::NodeId { amen }, { { virt::ItemRef::Kind::virtualSample, edited } }); if (! r) return r.error(); return {}; });
            m->clearSelection();
        });
        settle();
        step (folderRow, [&] { expectFolder ("the folder"); });
        step ([&] { nameA = rowName (G, 0); clickRow (G, 0); }, [&] { expect ("A below", nameA); });
        step ([&] { int row = 0; while (row < 20 && rowName (L, row) == nameA) ++row; nameB = rowName (L, row); clickRow (L, row); }, [&] { expect ("B above", nameB); });
        step ([&] { clickRow (G, 0); }, [&] { expect ("A below again", nameA); });
        int last = 0;
        on ([&] { last = (int) see (G).ids.size() - 1; });
        step ([&] { clickRow (G, last); }, [&] { expect ("the edited sample", "Two bars"); });
        on ([&] { check (edited > 0 && nameA != nameB && wrong.isEmpty(), "the folder's own tab, then A below, B above, A below again and an edited sample below: the information names each one clicked (" + wrong.toStdString() + ")"); wrong.clear(); });

        step (folderRow, [&] { expectFolder ("the same folder clicked again"); });
        step ([&] { main->keyPressed (juce::KeyPress (juce::KeyPress::upKey)); }, [&] { expect ("an arrow key", rowName (G, last - 1)); });
        reachable ([&] { return selftest::Target { &info, info.tabBounds (0).getCentre() }; });
        step ([&] { click (info, info.tabBounds (0).getCentre()); }, [&] { expectFolder ("the Folder tab by hand"); });
        step ([&] { m->refresh (true); }, [&] { expectFolder ("a refresh"); });
        reachable ([&] { return selftest::Target { &list (G), list (G).boundsOfRow (0).getCentre() }; });
        step ([&] { clickRow (G, 0); }, [&] { expect ("a sample after it", nameA); });
        reachable ([&] { return selftest::Target { &info, info.tabBounds (2).getCentre() }; });
        step ([&] { click (info, info.tabBounds (2).getCentre()); }, [&] { expect ("Analysis", nameA); });
        reachable ([&] { return selftest::Target { main->groupsPanel(), main->groupsPanel()->rowBounds (amen).toFloat().getCentre() }; });
        step (folderRow, [&] { expectFolder ("the folder after Analysis"); });
        step ([&] { clickRow (G, 1); }, [&] { expect ("a sample, in the tab used last", rowName (G, 1)); });
        step ([&] { info.setTab (0); main->selectTab (1); if (main->collectionsBar() != nullptr) main->collectionsBar()->onChoose (breaks); m->clearSelection(); }, {});
        step ([&] { clickRow (L, 2); }, [&] { expect ("a sample of a collection above", rowName (L, 2)); });
        on ([&] { check (wrong.isEmpty(), "the Folder tab opens for a folder clicked again and by hand and stays through a refresh; an arrow key, a click and a sample in the Collections tab show the sample (" + wrong.toStdString() + ")"); });
        step ([&] { main->selectTab (0); m->undo(); main->showInGroups (breaks); clickRow (G, 0); }, {});
    }

    // 13. the sample editor's place in the window
    on ([&]
    {
        juce::Component view;
        int changed = 0, behind = 0;
        main->onEditorAreaChanged = [&] { ++changed; };
        main->onChosenBehindEditor = [&] { ++behind; };
        const auto before = main->panelLayout();
        main->setEditorView (&view);
        const bool covered = ! main->browser().isVisible() && ! main->groupsBrowser().isVisible() && ! main->inspector().isVisible()
                          && main->sidebarView().isVisible() && main->groupsPanel()->isVisible() && view.getBounds() == main->editorArea() && view.getX() >= main->sidebarView().getRight();
        main->showInGroups (amen);
        main->setSize (1500, 950);
        const bool followed = changed > 0 && view.getBounds() == main->editorArea() && behind == 1;
        main->setSize (1600, 1000);
        main->setEditorView (nullptr);
        check (covered && followed && main->browser().isVisible() && main->groupsBrowser().isVisible() && main->inspector().isVisible() && main->panelLayout() == before && see (G).source.nodeId == amen,
               "the editor's place covers the samples and the information, never the folder lists; without it all is as before");
        main->onEditorAreaChanged = nullptr;
        main->onChosenBehindEditor = nullptr;
        main->showInGroups (breaks);
    });

    // 14. how much each half shows as the window starts, and pictures. At 150 % the window has two thirds of the room in its own
    // units, as View > Interface Size gives it.
    on ([&] { for (const auto x : { L, G }) { const AppModel::ListScope here (*m, x); m->setView (View::list); } m->clearSelection(); });
    for (const auto& [w, h] : { std::pair { 1280, 800 }, std::pair { 1440, 900 }, std::pair { 1512, 917 }, std::pair { 1728, 1050 }, std::pair { 1920, 1200 } })
        for (const int percent : { 100, 125, 150 })
        {
            const int width = w, height = h;
            on ([&, width, height, percent]
            {
                main->setSize (width * 100 / percent, height * 100 / percent);
                const auto size = std::to_string (width) + "x" + std::to_string (height) + "-" + std::to_string (percent);
                snap ("lists-" + size + ".png", (float) percent / 100.0f);
                const int above = main->browser().rowsInView(), below = main->groupsBrowser().rowsInView();
                check (above >= 1 && below >= 1, "at " + size + " %: whole rows above " + std::to_string (above) + ", below " + std::to_string (below) + "; lists " + std::to_string (main->browser().getWidth())
                       + " wide; the rack " + (main->panelHidden (MainComponent::Panel::rack) ? "starts hidden" : "is shown") + "; path and heading on one line: above "
                       + (main->pathOf (L).isCompact() ? "yes" : "no") + ", below " + (main->pathOf (G).isCompact() ? "yes" : "no"));
                // D-61, the lead's review of the pictures: names stay readable. The text of a name is its column without 38.
                for (const auto x : { L, G })
                {
                    const AppModel::ListScope here (*m, x);
                    const float width_ = (float) (x == L ? main->browser() : main->groupsBrowser()).getWidth() - 30, order = x == G ? 46.0f : 0.0f;
                    const auto c = (x == L ? main->browser() : main->groupsBrowser()).columnWidths (width_);
                    const float used = 34 + order + c.name + c.category + c.pitch + std::min (c.length, 55.0f) + (c.rating ? 90 : 0) + 32;   // 55: a length's text; the approved wide columns end in empty room
                    check (used <= width_ + 1 && (width_ < 390 || c.name - 38 >= 125), "at " + size + " %, " + (x == L ? "above" : "below") + ": " + std::to_string ((int) c.name - 38)
                           + " pixels for a name's text, category " + std::to_string ((int) c.category) + ", key " + std::to_string ((int) c.pitch) + ", length " + std::to_string ((int) c.length)
                           + (c.rating ? ", with the rating" : ", the rating is in the information"));
                }
            });
        }
    on ([&]
    {
        // What the person asks for wins, and all comes back with the room.
        main->setSize (960, 600);
        const bool left = main->panelHidden (MainComponent::Panel::rack);
        main->setPanelHidden (MainComponent::Panel::rack, false);
        const bool shown = ! main->panelHidden (MainComponent::Panel::rack);
        main->resetPanelSizes();
        const bool again = main->panelHidden (MainComponent::Panel::rack);
        main->setSize (1920, 1200);
        check (left && shown && again && ! main->panelHidden (MainComponent::Panel::rack) && ! main->pathOf (L).isCompact() && ! main->pathOf (G).isCompact(),
               "the rack left out for the rows is shown when the person asks for it, and by itself when there is room again");
    });
}

ListsSelfTest::ListsSelfTest (fs::path out, int rows, std::function<void (int)> done) : impl (new Impl)
{
    impl->rows = rows;
    impl->out = fs::absolute (std::move (out));
    fs::create_directories (impl->out);
    impl->done = std::move (done);
    impl->worker = std::thread ([p = impl.get()]
    {
        try { if (p->rows > 0) p->measure(); else p->steps(); }
        catch (const selftest::NoKeyboard& no) { p->on ([p, no] { std::printf ("FAIL  %s\n", no.why.c_str()); ++p->checks; ++p->failures; }); }
        if (p->stopping) return;
        std::fprintf (stdout, "%d of %d check(s) failed\n", p->failures, p->checks);
        std::fflush (stdout);
        juce::MessageManager::callAsync ([d = p->done, rc = p->failures > 0 ? 1 : p->timesOver > 0 ? 2 : 0] { d (rc); });
    });
}

ListsSelfTest::~ListsSelfTest()
{
    impl->stopping = true;
    if (impl->worker.joinable()) impl->worker.join();
    impl->beat.reset();
    impl->main.reset();
    impl->m.reset();
}

} // namespace sv::gui
