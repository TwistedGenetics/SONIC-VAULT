#include "GroupsSelfTest.h"
#include "AppModel.h"
#include "GroupsPanel.h"
#include "SelfTestWindow.h"
#include "CollectionsBar.h"
#include "MainComponent.h"
#include "Synthetic.h"
#include "Widgets.h"
#include "sv/contracts/PcmAccess.h"
#include "sv/core/Hash.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include "sv/editor/RecipeStore.h"
#include "sv/library/Library.h"
#include "sv/recipe/Recipe.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <fstream>
#include <thread>
#include <typeinfo>

namespace sv::gui {
namespace fs = std::filesystem;
namespace {
double nowMs() { return juce::Time::getMillisecondCounterHiRes(); }
juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }
}

struct GroupsSelfTest::Impl
{
    fs::path out;
    std::function<void (int)> done;
    std::unique_ptr<AppModel> m;
    std::unique_ptr<MainComponent> main;
    int checks = 0, failures = 0;
    std::atomic<bool> stopping { false };
    std::thread worker;
    selftest::HeldWindows system;
    selftest::Hand mouse;
    /** The window has the keyboard, or the self-test ends. */
    /** Brings a target under the mouse, in a step of its own, waited for by the app's own messages. */
    void bring (std::function<selftest::Target()> t)
    {
        const auto leftover = selftest::bringThere ([this] (std::function<void()> f) { on (std::move (f)); }, t, stopping);
        if (! leftover.empty()) on ([&] { check (false, leftover); });
    }
    bool stepRunning = false;
    void keyboard() { selftest::needKeyboard ([this] (std::function<void()> f) { on (std::move (f)); }, [this] { return main.get(); }, stopping); }

    // ---- the worker's side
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
    bool until (const std::function<bool()>& f, int ms = 5000)
    {
        for (int waited = 0; waited < ms && ! stopping; waited += 15) { if (ask (f)) return true; juce::Thread::sleep (15); }
        return false;
    }
    void rest (int ms = 60) { juce::Thread::sleep (ms); }
    void settle() { (void) until ([this] { return ! m->scanRunning() && ! m->countsBusy(); }, 20000); rest (40); }
    /** For a check that failed: what the window was doing. */
    std::string state()
    {
        auto* f = juce::Component::getCurrentlyFocusedComponent();
        std::string t = " [chosen " + nameOf (tree().chosen()) + "; keyboard " + (f != nullptr ? std::string (typeid (*f).name()) : std::string ("none")) + "; drop \"" + tree().dropText().toStdString() + "\"; rows";
        std::vector<std::int64_t> all;
        auto st = m->database().prepare ("SELECT id FROM collection_nodes ORDER BY id LIMIT 12");
        while (st.step()) all.push_back (st.int64 (0));
        for (auto id : all) { const auto b = tree().rowBounds (id); t += " " + nameOf (id) + (b.isEmpty() ? "(-)" : "(" + std::to_string (b.getY()) + ")"); }
        return t + "; dividers " + std::to_string (dividers().size()) + "; undo " + m->undoLabel() + "]";
    }
    void check (bool ok, const std::string& what)
    {
        const std::string more = ok || main == nullptr || ! juce::MessageManager::existsAndIsCurrentThread() ? std::string() : state();
        std::fprintf (stdout, "%s  %s%s\n", ok ? "ok  " : "FAIL", what.c_str(), more.c_str());
        std::fflush (stdout);
        ++checks;
        if (! ok) ++failures;
    }

    // ---- hands: everything through the window's peer
    juce::int64 clock = 0;
    static constexpr int left = juce::ModifierKeys::leftButtonModifier, right = juce::ModifierKeys::rightButtonModifier, alt = juce::ModifierKeys::altModifier, cmd = juce::ModifierKeys::commandModifier,
                         shift = juce::ModifierKeys::shiftModifier;
    juce::Point<float> hand;
    int held = 0;
    void event (juce::Point<float> at, int mods)
    {
        clock = std::max (clock + 12, juce::Time::currentTimeMillis());
        hand = at; held = mods;
        const bool goes = mouse.goes (*main, at, juce::ModifierKeys (mods).isAnyMouseButtonDown());
        juce::ModifierKeys::currentModifiers = juce::ModifierKeys (mods);         // the system sets the keys held, then tells of the mouse
        if (auto* peer = main->getPeer(); peer != nullptr && goes)
            peer->handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, at, juce::ModifierKeys (mods), juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation, clock);
    }
    juce::Point<float> in (juce::Component& c, juce::Point<float> p) { return main->getLocalPoint (&c, p); }
    void click (juce::Point<float> at, int button = left, int times = 1)
    {
        clock = std::max (clock, juce::Time::currentTimeMillis()) + 1000;
        for (int i = 0; i < times; ++i) { event (at, 0); event (at, button); event (at, 0); }
    }
    void glide (juce::Point<float> to, int mods) { const auto from = hand; for (int i = 1; i <= 6; ++i) event (from + (to - from) * ((float) i / 6.0f), mods); }
    void key (int code, int mods = 0, juce::juce_wchar text = 0) { if (auto* peer = main->getPeer()) peer->handleKeyPress (juce::KeyPress (code, juce::ModifierKeys (mods), text)); }
    void type (const juce::String& s) { for (auto p = s.getCharPointer(); ! p.isEmpty(); ++p) key ((int) juce::CharacterFunctions::toUpperCase (*p), 0, *p); }

    // ---- the tree
    GroupsPanel& tree() { return *main->groupsPanel(); }
    juce::Point<float> rowAt (std::int64_t node, float part = 0.5f) { (void) tree().scrollToRow (node); const auto r = tree().rowBounds (node).toFloat(); return in (tree(), { r.getX() + r.getWidth() * 0.55f, r.getY() + r.getHeight() * part }); }
    bool shown (std::int64_t node) { return ! tree().rowBounds (node).isEmpty(); }
    std::int64_t node (virt::NodeKind kind, const std::string& name, std::optional<std::int64_t> parent)
    {
        virt::NewNode n;
        n.kind = kind; n.name = name;
        if (parent) n.parent = virt::NodeId { *parent };
        std::int64_t id = 0;
        m->organise ("self-test", [&]() -> sv::Result<void> { auto r = m->organisation().create (n); if (! r) return r.error(); id = r->value; return {}; });
        return id;
    }
    void put (std::int64_t where, const std::vector<virt::ItemRef>& refs)
    { m->organise ("self-test", [&]() -> sv::Result<void> { auto r = m->organisation().addItems (virt::NodeId { where }, refs); if (! r) return r.error(); return {}; }); }
    std::vector<std::int64_t> kids (std::optional<std::int64_t> parent)
    {
        std::vector<std::int64_t> v;
        if (auto r = m->organisation().children (parent ? std::optional<virt::NodeId> (virt::NodeId { *parent }) : std::nullopt)) for (auto n : *r) v.push_back (n.value);
        return v;
    }
    std::vector<std::int64_t> dividers() { std::vector<std::int64_t> v; for (auto n : kids ({})) if (m->organisation().node (virt::NodeId { n })->kind == virt::NodeKind::group) v.push_back (n); return v; }
    std::string nameOf (std::int64_t n) { auto i = m->organisation().node (virt::NodeId { n }); return i ? i->name : std::string ("(gone)"); }
    std::vector<virt::ItemRef> refs (std::int64_t n) { std::vector<virt::ItemRef> v; if (auto r = m->organisation().items (virt::NodeId { n })) for (auto& i : *r) v.push_back (i.ref); return v; }
    bool closed (std::int64_t n) { return m->database().scalarInt ("SELECT collapsed FROM collection_nodes WHERE id = " + std::to_string (n)) == 1; }
    std::string stored() { return m->database().scalarText ("SELECT group_concat(x, '|') FROM (SELECT id || ':' || COALESCE(parent_id, 0) || ':' || name || ':' || sort_key || ':' || COALESCE(icon_id, 0) || ':' || COALESCE(colour, '') AS x FROM collection_nodes ORDER BY id)"
                                                          ) + "#" + m->database().scalarText ("SELECT group_concat(x, '|') FROM (SELECT node_id || ':' || COALESCE(sample_id, 0) || ':' || COALESCE(virtual_id, 0) || ':' || sort_key AS x FROM collection_items ORDER BY id)"); }
    template <class T> T* open() { for (int i = main->getNumChildComponents(); --i >= 0;) if (auto* c = dynamic_cast<T*> (main->getChildComponent (i)); c != nullptr && c->isVisible()) return c; return nullptr; }
    /** A button with this text in the component, clicked with the mouse. */
    bool press (juce::Component& c, const juce::String& text)
    {
        for (auto* k : c.getChildren())
            if (auto* b = dynamic_cast<juce::Button*> (k); b != nullptr && b->isVisible() && b->getButtonText() == text) { click (in (*b, b->getLocalBounds().toFloat().getCentre())); return true; }
        return false;
    }
    /** An entry of the row menu that is open, by its first words, clicked. */
    bool pick (const juce::String& text)
    {
        auto* menu = open<OrgMenu>();
        if (menu == nullptr) return false;
        const int i = menu->indexOfText (text);
        if (i < 0) return false;
        click (in (*menu, { (float) menu->panel().getX() + 60, (float) menu->itemTop (i) + 14 }));
        return true;
    }
    void snap (const std::string& name, float scale = 1.0f)
    {
        const auto img = main->createComponentSnapshot (main->getLocalBounds(), true, scale);
        juce::File file (juce::String::fromUTF8 (pathToUtf8 (out / name).c_str()));
        file.deleteFile();
        juce::FileOutputStream f (file);
        std::fprintf (stdout, "%s %s\n", f.openedOk() && juce::PNGImageFormat().writeImageToStream (img, f) ? "rendered" : "COULD NOT RENDER", name.c_str());
    }
    void start (const std::string& folder, bool samples)
    {
        std::error_code ec;
        fs::remove_all (out / folder, ec);
        if (samples) svault::generateLibrary (out / folder / "Samples", 24, 5);
        else fs::create_directories (out / folder / "data");
        AppModel::Options o;
        o.database = out / folder / "data" / "library.sqlite"; o.peaks = out / folder / "data" / "peaks.sqlite";
        o.audio = false; o.simulatedAudio = true; o.watchFolders = false; o.autoUpdate = false;
        reopen (o);
        if (samples) (void) m->addLibraries ({ out / folder / "Samples" });
    }
    AppModel::Options options;
    /** On a display smaller than the window: as large as fits, the sample strip hidden and most of the height for Groups, as a person there
        would have it, so that everything the mouse is to reach lies on the display. */
    void fit()
    {
        const auto free = selftest::usableDisplay();
        if (free.getWidth() >= 1600 && free.getHeight() >= 1180) return;
        main->setSize (std::min (1600, free.getWidth()), std::min (1180, free.getHeight()));
        PanelLayout l = main->panelLayout();
        l.rackHidden = true; l.upperShare = 0.3;
        main->setPanelLayout (l);
    }
    void reopen (AppModel::Options o)
    {
        main.reset(); m.reset();
        options = o;
        m = std::make_unique<AppModel> (o);
        m->setOrganisationSidebar (true);
        m->setIconFolder (o.database.parent_path() / "icons");
        main = std::make_unique<MainComponent> (*m);
        main->setSize (1600, 1180);
        main->setGroupsArea (true);
        fit();
        main->setTopLeftPosition (selftest::usableDisplay().getPosition());
        main->addToDesktop (0);
        main->setVisible (true);
    }
    /** The whole tree and the rows of one list are drawn: how long, in ms. */
    double drawn (juce::Component& c) { juce::Image img (juce::Image::ARGB, c.getWidth(), c.getHeight(), true); juce::Graphics g (img); const auto a = nowMs(); c.paintEntireComponent (g, true); return nowMs() - a; }
    void steps();
    void pluses (std::int64_t jungle, std::int64_t breaks, std::int64_t amen, std::int64_t pads, std::int64_t next, std::int64_t drums);
    void springs (std::int64_t jungle, std::int64_t breaks, std::int64_t pads, std::int64_t next, std::int64_t drums, std::int64_t edited, std::int64_t variation);
    void collections (std::int64_t jungle, std::int64_t sample, std::int64_t variation);
    void large();
};

void GroupsSelfTest::Impl::steps()
{
    using Ids = std::vector<std::int64_t>;
    using K = virt::NodeKind;
    using Kind = virt::ItemRef::Kind;
    on ([&] { start ("library", true); });
    keyboard();
    rest (100);
    settle();
    Ids s;
    std::int64_t jungle = 0, breaks = 0, amen = 0, pads = 0, next = 0, drums = 0, edited = 0, variation = 0;
    on ([&]
    {
        auto st = m->database().prepare ("SELECT id FROM sample_files ORDER BY id");
        while (st.step()) s.push_back (st.int64 (0));
        check (tree().rowCount() == 0 && dividers().empty(), "a new library has no dividers: nothing is made by itself");
        snap ("groups-1-empty.png");
        // made by hand: the name is typed where the row is
        (void) tree().create (std::nullopt, K::group);
        type ("Jungle Samples");
        key (juce::KeyPress::returnKey);
    });
    rest();
    on ([&]
    {
        const auto d = dividers();
        check (s.size() == 24 && d.size() == 1 && nameOf (d[0]) == "Jungle Samples" && tree().renameField() == nullptr && tree().chosen() == d[0], "a divider made and named where it is");
        if (d.empty()) return;
        jungle = d[0];
        click (rowAt (jungle), right);                                     // the menu, with the mouse
        check (open<OrgMenu>() != nullptr && pick ("New folder inside"), "its menu offers a new folder inside");
        type ("Breaks"); key (juce::KeyPress::returnKey);
    });
    rest();
    if (jungle == 0) return;
    on ([&]
    {
        const auto k = kids (jungle);
        breaks = k.empty() ? 0 : k[0];
        check (breaks > 0 && nameOf (breaks) == "Breaks" && shown (breaks), "the folder is in it, named");
        click (rowAt (breaks));
        key ('N', cmd | shift);                                            // the keyboard: a folder in the chosen folder
        type ("Amen"); key (juce::KeyPress::returnKey);
    });
    rest();
    on ([&]
    {
        const auto a = kids (breaks);
        amen = a.empty() ? 0 : a[0];
        check (amen > 0 && nameOf (amen) == "Amen" && shown (amen), "a subfolder made with the keyboard");
        m->undo();
        check (kids (breaks).empty() || nameOf (amen) != "Amen", "Undo takes back the last step");
        m->redo();
        pads = node (K::folder, "Pads", jungle);
        next = node (K::group, "Next Track", {});
        drums = node (K::folder, "Drums", next);
        edited = node (K::folder, "Edited", drums);
        put (breaks, { { Kind::sample, s[0] }, { Kind::sample, s[1] } });
        auto st = m->database().prepare ("SELECT uuid, lower(hex(audio_hash)), sample_rate, channels, frames FROM sample_files WHERE id = ?1");
        st.bind (1, s[2]); st.step();
        auto recipe = recipe::makeNeutral ({ st.text (0), contracts::hashText (st.text (1)), st.int64 (2), st.int64 (3), st.int64 (4) });
        recipe.region.endFrame = st.int64 (4) / 2;
        st.reset();
        if (const auto v = editor::RecipeStore (m->database()).create (s[2], "Two bars", recipe)) variation = v->id;
        put (breaks, { { Kind::virtualSample, variation } });
        m->rebuildTree();
        click (rowAt (breaks));
    });
    settle();
    on ([&]
    {
        AppModel::ListScope g (*m, ListId::groups);
        check (variation > 0 && m->source().nodeId == breaks && m->resultCount() == 3, "a click on a folder shows its samples below, edited ones too (" + std::to_string (m->resultCount()) + ")");
        check (! tree().scrollBar().isVisible() && tree().treeArea().getWidth() == tree().getWidth(), "no scroll bar while everything fits");
        auto& side = main->sidebarView();
        check (textWidth (theme().font (F::heading, Weight::semibold), "Groups") <= 174 - 32 - 67, "the heading has its whole name at the narrowest width");
        const auto headings = [&] { for (const auto& t : m->tree()) if (t.kind == TreeItem::Kind::heading) return false; return true; }();
        check (headings && side.headingHeight() == tree().headingHeight(), "Libraries has a heading like the one of Groups");
        snap ("groups-2-tree.png");
        int asked = 0;
        side.onAddLibrary = [&asked] { ++asked; };
        click (in (side, side.addButton().toFloat().getCentre()));
        check (asked == 1, "its plus adds a library, the way the File menu does");
        side.onAddLibrary = nullptr;
    });

    pluses (jungle, breaks, amen, pads, next, drums);

    // open and closed, kept
    on ([&]
    {
        click (in (tree(), tree().chevronOf (breaks).toFloat()));
        check (closed (breaks) && ! shown (amen), "the mark in front of a folder closes it");
        click (rowAt (jungle), left, 2);
        check (closed (jungle) && ! shown (breaks), "a double-click closes a divider");
        auto o = options;
        reopen (o);
    });
    keyboard();                                                            // a new window: in front, before anything is clicked
    bring ([&] { return selftest::Target { main.get(), rowAt (jungle) }; });
    on ([&]
    {
        check (closed (jungle) && tree().rowCount() == 4 && ! shown (breaks), "closed ones are still closed after a restart, and the order is the same");
        click (in (tree(), tree().chevronOf (jungle).toFloat()));
        click (in (tree(), tree().chevronOf (breaks).toFloat()));
        check (shown (amen), "and they open again");
    });
    settle();

    // finding
    on ([&]
    {
        auto& f = tree().findField();
        click (in (f, f.getLocalBounds().toFloat().getCentre()));
        type ("edi NEXT");
    });
    rest();
    on ([&]
    {
        auto& f = tree().findField();
        check (tree().rowCount() == 3 && shown (edited) && ! shown (breaks) && tree().foundText() == "1 found", "Find in Groups: words of the name and of where it is, in any order (" + tree().foundText().toStdString() + ")");
        snap ("groups-2-found.png");
        key (juce::KeyPress::escapeKey);
    });
    rest();
    on ([&]
    {
        auto& f = tree().findField();
        check (f.isEmpty() && tree().rowCount() >= 7, "Escape shows everything again");
    });

    // keyboard
    on ([&]
    {
        click (rowAt (jungle));
        key (juce::KeyPress::downKey); const bool one = tree().chosen() == breaks;
        key (juce::KeyPress::leftKey); const bool shut = closed (breaks);
        key (juce::KeyPress::rightKey); const bool openAgain = ! closed (breaks);
        key (juce::KeyPress::rightKey); const bool inside = tree().chosen() == amen;
        key (juce::KeyPress::leftKey); const bool up = tree().chosen() == breaks;
        key (juce::KeyPress::endKey); const bool end = tree().chosen() == edited;
        key (juce::KeyPress::homeKey);
        check (one && shut && openAgain && inside && up && end && tree().chosen() == jungle, "arrows, Home and End go through the tree, open and close");
        click (rowAt (pads));
        key (juce::KeyPress::upKey, alt);
        check (kids (jungle) == Ids { pads, breaks }, "Option with an arrow moves a folder one place");
        m->undo();
        key (juce::KeyPress::returnKey);
        type ("Pads and strings");
        check (tree().renameField() != nullptr && tree().renameField()->getText() == "Pads and strings", "Return renames in place");
        key (juce::KeyPress::escapeKey);
    });
    rest();
    on ([&]
    {
        check (nameOf (pads) == "Pads" && kids (jungle) == Ids { breaks, pads }, "Escape keeps the old name");
    });

    // ---- dragging rows
    std::string before;
    on ([&]
    {
        before = stored();
        event (rowAt (pads), 0); event (hand, left);
        glide (rowAt (breaks, 0.1f), left);
        snap ("groups-3-reorder.png");
        event (hand, 0);
        check (kids (jungle) == Ids { pads, breaks }, "a folder dragged before another one");
        m->undo();
        event (rowAt (pads), 0); event (hand, left); glide (rowAt (breaks, 0.5f), left); event (hand, 0);
        check (kids (breaks) == Ids { amen, pads }, "dragged on the middle of a folder it goes inside");
        m->undo();
        event (rowAt (breaks), 0); event (hand, left); glide (rowAt (pads, 0.95f), left); event (hand, 0);
        check (kids (jungle) == Ids { pads, breaks }, "dragged after another one");
        m->undo();
        event (rowAt (pads), 0); event (hand, left); glide (rowAt (drums, 0.5f), left | alt); event (hand, left | alt); event (hand, alt);
        const auto k = kids (drums);
        check (kids (jungle) == Ids { breaks, pads } && k.size() == 2 && nameOf (k[1]).rfind ("Pads", 0) == 0, "with Option it is copied: the first one stays (" + (k.size() == 2 ? nameOf (k[1]) : std::string ("none")) + ")");
        m->undo();
        event (rowAt (next), 0); event (hand, left); glide (rowAt (jungle, 0.2f), left); event (hand, 0);
        check (dividers() == Ids { next, jungle }, "dividers change places");
        m->undo();
        event (rowAt (breaks), 0); event (hand, left); glide (rowAt (amen, 0.5f), left); event (hand, 0);
        check (stored() == before, "a folder is not put into itself, and Undo took every move back exactly");
        event (rowAt (pads), 0); event (hand, left); glide (rowAt (breaks, 0.5f), left); key (juce::KeyPress::escapeKey); event (hand, 0);
        check (stored() == before, "Escape during a drag moves nothing");
        event (rowAt (pads), 0); event (hand, left); glide (rowAt (next, 0.5f), left); event (hand, 0);
        check (kids (next).size() == 2, "a folder dragged on another divider goes into it");
        m->undo();
    });

    // ---- samples
    auto listRow = [&] (ListId l, int row) { auto& b = l == ListId::groups ? main->groupsBrowser() : main->browser(); return in (b, b.boundsOfRow (row).getCentre()); };
    on ([&] { { const AppModel::ListScope g (*m, ListId::groups); m->setView (View::list); } { const AppModel::ListScope l (*m, ListId::library); m->setView (View::list); } main->browser().setScrollPosition (0); click (listRow (ListId::library, 1)); });
    settle();
    std::int64_t picked = 0;
    on ([&]
    {
        picked = m->selectedId().value_or (0);
        event (listRow (ListId::library, 1), 0); event (hand, left); glide (rowAt (amen), left);
    });
    rest (80);
    on ([&] { check (tree().dropText().startsWith ("Add 1 sample to Amen"), "the words at the pointer say what the drop does: " + tree().dropText().toStdString()); snap ("groups-4-sample.png"); event (hand, 0); });
    (void) until ([&] { return ! refs (amen).empty(); }, 1500);
    on ([&]
    {
        check (refs (amen) == std::vector<virt::ItemRef> { { Kind::sample, picked } }, "a sample dragged from the library list on a folder is added to it");
        check (tree().chosen() == amen, "and the lower half shows where it went");
        click (rowAt (breaks));
    });
    settle();
    on ([&] { click (listRow (ListId::groups, 2)); });                     // the edited sample
    settle();
    on ([&] { event (listRow (ListId::groups, 2), 0); event (hand, left); glide (rowAt (pads), left); });
    rest (80);
    on ([&] { check (tree().dropText().startsWith ("Move 1 sample to Pads"), "between Groups folders: " + tree().dropText().toStdString()); event (hand, 0); });
    (void) until ([&] { return ! refs (pads).empty(); }, 1500);
    on ([&]
    {
        check (refs (pads) == std::vector<virt::ItemRef> { { Kind::virtualSample, variation } } && refs (breaks).size() == 2, "an edited sample dragged from one Groups folder to another is moved, the same one");
        m->undo();
        check (refs (pads).empty() && refs (breaks).size() == 3, "Undo puts it back");
    });
    settle();
    rest (300);                                                            // JUCE keeps the image of the last drag for a moment
    on ([&] { event (listRow (ListId::groups, 2), 0); event (hand, left); glide (rowAt (pads), left | alt); });
    rest (80);
    on ([&] { check (tree().dropText().startsWith ("Copy 1 sample to Pads"), "with Option: " + tree().dropText().toStdString()); event (hand, left | alt); event (hand, alt); });
    (void) until ([&] { return ! refs (pads).empty(); }, 1500);
    on ([&]
    {
        const auto r = refs (pads);
        check (r.size() == 1 && r[0].kind == Kind::virtualSample && r[0].id != variation && refs (breaks).size() == 3, "with Option it is copied: an independent edited sample, and the first stays");
        m->undo();
    });
    settle();

    // ---- closed ones open during a drag, and close again
    auto file = [&] (std::int64_t id) { return juce::StringArray { juce::String::fromUTF8 (pathToUtf8 (m->absolutePath (id)).c_str()) }; };
    auto over = [&] (const juce::StringArray& files, juce::Point<float> at) { juce::ComponentPeer::DragInfo i; i.files = files; i.position = at.toInt(); if (auto* p = main->getPeer()) (void) p->handleDragMove (i); hand = at; };
    auto release = [&] (const juce::StringArray& files) { juce::ComponentPeer::DragInfo i; i.files = files; i.position = hand.toInt(); if (auto* p = main->getPeer()) (void) p->handleDragDrop (i); };
    auto away = [&] { over (file (s[5]), in (main->topBar(), { 20, 20 })); };
    on ([&]
    {
        (void) m->organisation().setCollapsed (virt::NodeId { next }, true); (void) m->organisation().setCollapsed (virt::NodeId { drums }, true);
        m->rebuildTree();
        over (file (s[5]), rowAt (next));
    });
    rest (450);
    on ([&] { snap ("groups-12-over-closed-divider.png"); });
    check (until ([&] { return shown (drums); }, 3000), "a closed divider opens while something is held on it");
    on ([&] { check (closed (next), "(opened for the drag only, not stored)"); over (file (s[5]), rowAt (drums).translated (1, 1)); over (file (s[5]), rowAt (drums)); });
    check (until ([&] { return shown (edited); }, 3000), "and a closed folder in it");
    on ([&] { snap ("groups-5-opened-by-drag.png"); away(); });
    check (until ([&] { return ! shown (drums); }, 3000) && ask ([&] { return closed (next) && closed (drums); }), "left without dropping, both close again");
    on ([&] { over (file (s[5]), rowAt (next)); });
    (void) until ([&] { return shown (drums); }, 3000);
    on ([&] { over (file (s[5]), rowAt (drums).translated (1, 1)); over (file (s[5]), rowAt (drums)); });
    (void) until ([&] { return shown (edited); }, 3000);
    on ([&] { over (file (s[5]), rowAt (edited)); release (file (s[5])); });
    rest();
    on ([&] { check (refs (edited) == std::vector<virt::ItemRef> { { Kind::sample, s[5] } } && ! closed (next) && ! closed (drums) && shown (edited), "dropped in it, the way there stays open"); });

    // ---- a divider asks for a folder
    on ([&] { over (file (s[6]), rowAt (next)); release (file (s[6])); });
    rest();
    on ([&]
    {
        auto* d = open<OrgDialog>();
        check (d != nullptr && refs (next).empty() && kids (next).size() == 1, "a sample dropped on a divider: a new folder is asked for, nothing is made yet");
        snap ("groups-6-divider-asks.png");
        key ('A', cmd, 'a');
        type ("Tops");
        check (d != nullptr && press (*d, "Create and add"), "(its button)");
        const auto k = kids (next);
        check (k.size() == 2 && nameOf (k[1]) == "Tops" && refs (k[1]) == std::vector<virt::ItemRef> { { Kind::sample, s[6] } }, "the folder is made in the divider and the sample is in it");
        m->undo();
        check (kids (next).size() == 1, "one Undo takes back both");
        over (file (s[6]), rowAt (next)); release (file (s[6]));
    });
    rest();
    on ([&] { if (auto* d = open<OrgDialog>()) (void) press (*d, "Cancel"); check (kids (next).size() == 1, "Cancel makes nothing"); });

    // ---- the editor's tile, let go on a divider
    on ([&]
    {
        auto* tile = new juce::DynamicObject();
        tile->setProperty ("sonicVaultEditorTile", 7); tile->setProperty ("virtualId", (juce::int64) 0); tile->setProperty ("name", "Amen up 3"); tile->setProperty ("unsaved", true);
        const juce::var d (tile);
        std::int64_t token = 0, where = 0;
        const auto was = tree().onEditorTileDropped;
        tree().onEditorTileDropped = [&] (std::int64_t a, std::int64_t b) { token = a; where = b; };
        const juce::DragAndDropTarget::SourceDetails details (d, main.get(), tree().rowBounds (next).getCentre());
        const bool wanted = tree().isInterestedInDragSource (details);
        tree().itemDragMove (details);
        const auto said = tree().dropText();
        tree().itemDropped (details);
        auto* ask = open<OrgDialog>();
        const bool pressed = ask != nullptr && press (*ask, "Create and add");
        const auto k = kids (next);
        check (wanted && said.startsWith ("Make a new folder in Next Track") && pressed && token == 7 && k.size() == 2 && where == k[1] && nameOf (where) == "New folder",
               "the editor's tile on a divider: a folder is asked for and made, and the editor is told that folder");
        tree().onEditorTileDropped = was;
        m->undo();
    });
    rest();

    springs (jungle, breaks, pads, next, drums, edited, variation);

    // ---- the closed panel
    int low = 0;
    on ([&] { click (in (tree(), { 80, 12 })); low = tree().getHeight(); check (! tree().isOpen() && low == tree().headingHeight(), "a click on the heading closes Groups to the heading"); over (file (s[7]), in (tree(), { 80, 14 })); });
    check (until ([&] { return tree().isOpen() && tree().getHeight() > low; }, 3000), "closed, it opens while something is held on its heading");
    on ([&] { away(); });
    check (until ([&] { return ! tree().isOpen() && tree().getHeight() == low; }, 3000), "and closes again when the drag goes away");
    on ([&] { over (file (s[7]), in (tree(), { 80, 14 })); });
    (void) until ([&] { return tree().isOpen(); }, 3000);
    on ([&] { over (file (s[7]), rowAt (pads)); release (file (s[7])); });
    rest();
    on ([&] { check (refs (pads).size() == 1 && tree().isOpen(), "dropped in a folder, Groups stays open"); });

    // ---- pictures
    fs::path picture = out / "library" / "artwork.png", wrong = out / "library" / "notes.png", large = out / "library" / "large.png";
    auto drawPng = [] (const fs::path& p, int w, int h)
    {
        juce::Image img (juce::Image::ARGB, w, h, true);
        { juce::Graphics g (img); g.setGradientFill (juce::ColourGradient (col (C::amber), 0, 0, col (C::sel), (float) w, (float) h, false)); g.fillEllipse (img.getBounds().toFloat()); }
        juce::File f (juce::String::fromUTF8 (pathToUtf8 (p).c_str()));
        juce::FileOutputStream o (f);
        juce::PNGImageFormat().writeImageToStream (img, o);
    };
    drawPng (picture, 300, 150); drawPng (large, 4096, 2048);
    { std::ofstream (wrong) << "not a picture"; }
    const auto kept = sha256Hex (juce::File (juce::String::fromUTF8 (pathToUtf8 (picture).c_str())).loadFileAsString().toStdString());
    auto iconOf = [&] (std::int64_t n) { auto i = m->organisation().node (virt::NodeId { n }); return i && i->icon ? i->icon->key : std::string(); };
    auto pngFile = [] (const fs::path& p) { return juce::StringArray { juce::String::fromUTF8 (pathToUtf8 (p).c_str()) }; };
    on ([&] { over (pngFile (picture), rowAt (jungle)); release (pngFile (picture)); });
    rest();
    on ([&]
    {
        auto* d = open<IconImportDialog>();
        check (d != nullptr && iconOf (jungle).empty(), "a PNG dropped on a row is shown first");
        snap ("groups-7-picture.png");
        const auto steps = m->organisation().undoCount();
        check (d != nullptr && press (*d, "Use icon") && ! iconOf (jungle).empty() && m->organisation().undoCount() == steps + 1, "used, it is the divider's picture, in one undo step");
    });
    rest();
    on ([&]
    {
        const auto stored1 = options.database.parent_path() / "icons" / (iconOf (jungle) + ".png");
        const auto img = juce::ImageFileFormat::loadFrom (juce::File (juce::String::fromUTF8 (pathToUtf8 (stored1).c_str())));
        check (img.getWidth() == 300 && img.getHeight() == 150 && img.hasAlphaChannel() && img.getPixelAt (0, 0).getAlpha() == 0, "kept with its proportions and transparency, as a copy");
        check (sha256Hex (juce::File (juce::String::fromUTF8 (pathToUtf8 (picture).c_str())).loadFileAsString().toStdString()) == kept, "the person's file is as it was");
        snap ("groups-8-pictures.png");
        over (pngFile (large), rowAt (breaks)); release (pngFile (large));
    });
    (void) until ([&] { return open<IconImportDialog>() != nullptr; });
    on ([&]
    {
        auto* d = open<IconImportDialog>();
        check (d != nullptr && d->isReading(), "a picture of 4096 x 2048 is read on a thread: the window is not held up");
    });
    check (until ([&] { auto* d = open<IconImportDialog>(); return d != nullptr && ! d->isReading(); }, 15000), "and is then shown");
    on ([&] { auto* d = open<IconImportDialog>(); check (d != nullptr && press (*d, "Use icon") && ! iconOf (breaks).empty(), "used for a folder"); });
    rest();
    on ([&]
    {
        over (pngFile (wrong), rowAt (breaks)); release (pngFile (wrong));
    });
    (void) until ([&] { return open<IconImportDialog>() != nullptr; });
    on ([&]
    {
        auto* d = open<IconImportDialog>();
        const auto had = iconOf (breaks);
        check (d != nullptr && ! press (*d, "Use icon") && press (*d, "Close") && iconOf (breaks) == had, "a file that is no picture is refused; the picture there was stays");
    });
    rest();
    on ([&]
    {
        click (rowAt (jungle), right);
        check (pick (u8 ("Icon\xE2\x80\xA6")) && open<ColourIconPopover>() != nullptr, "the menu opens colour and picture");
        auto* p = open<ColourIconPopover>();
        snap ("groups-16-icon.png");
        const auto advice = ColourIconPopover::pngAdviceText();
        check (advice.contains (u8 ("512 \xC3\x97 512")) && advice.contains ("transparent") && advice.contains ("8192") && advice.contains ("20 MB")
                   && textWidth (theme().fontPx (14.5f, Weight::medium), advice) <= 560 - 8 - textWidth (theme().fontPx (14.5f, Weight::semibold), "Your icons"),
               "it says what a good PNG is, and the limits, in one line that fits: " + advice.toStdString());
        check (p != nullptr && press (*p, "Remove icon") && iconOf (jungle).empty(), "the picture can be taken away: the standard one is back");
        if (p != nullptr) (void) press (*p, "Done");
    });
    rest();

    // ---- menu: duplicate, copy to, delete
    on ([&]
    {
        before = stored();
        click (rowAt (breaks), right);
        snap ("groups-11-menu.png");
        check (pick ("Duplicate") && kids (jungle).size() == 3, "Duplicate from the menu");
        m->undo();
        click (rowAt (amen), right);
        check (pick (u8 ("Move to\xE2\x80\xA6")), "Move to... from the menu");
        type ("drums"); key (juce::KeyPress::returnKey);
    });
    rest();
    on ([&]
    {
        check (kids (drums).size() == 2 && kids (breaks).empty(), "the place is found by typing, and the folder goes there");
        m->undo();
        click (rowAt (breaks), right);
        check (pick ("Delete folder"), "Delete from the menu");
        auto* d = open<OrgDialog>();
        check (d != nullptr && stored() == before, "it asks first");
        if (d != nullptr) (void) press (*d, "Delete folder");
        check (kids (jungle) == Ids { pads }, "deleted with what was in it");
        m->undo();
        check (stored() == before, "Undo brings everything back exactly");
    });
    rest();
    on ([&]
    {
        int there = 0;
        for (auto id : s) if (fs::exists (m->absolutePath (id))) ++there;
        check (there == 24, "every audio file is where it was");
    });
    on ([&] { main->setPanelLayout (PanelLayout()); main->setSize (std::min (1600, selftest::usableDisplay().getWidth()), 1180); });     // the collections, all pressed on below, lie in its upper part
    collections (jungle, s[8], variation);
    for (const auto& [w, h] : { std::pair { 1280, 800 }, { 1440, 900 }, { 1920, 1200 } })
        for (const int percent : { 100, 150 })
        {
            on ([&, w = w, h = h] { main->setSize (w * 100 / percent, h * 100 / percent); (void) tree().scrollToRow (jungle); });
            rest (120);
            on ([&, w = w, h = h]
            {
                const auto name = std::to_string (w) + "x" + std::to_string (h) + "-" + std::to_string (percent);
                snap ("groups-" + name + ".png", (float) percent / 100.0f);
                check (tree().treeArea().getHeight() >= 60 && tree().getWidth() >= 170 && tree().partsApart(), "at " + name + " %: the tree has room, and in each row name, count, plus and dots do not touch (" + std::to_string (tree().getWidth()) + " x " + std::to_string (tree().treeArea().getHeight()) + ")");
            });
        }
}

/** Stands where the editor's tile is: a drag with the tile's own data, begun by the mouse and carried by the window as the editor's is. */
struct TileStandIn final : juce::Component
{
    juce::var data;
    void paint (juce::Graphics& g) override { g.fillAll (theme().colour (C::raised)); }
    void mouseDrag (const juce::MouseEvent&) override
    {
        if (auto* c = juce::DragAndDropContainer::findParentDragContainerFor (this); c != nullptr && ! c->isDragAndDropActive())
            c->startDragging (data, this, juce::ScaledImage (juce::Image (juce::Image::ARGB, 8, 8, true)), true);
    }
};

/** D-62 item 3: closed dividers and folders open while something is held over them, whatever is dragged. */
void GroupsSelfTest::Impl::springs (std::int64_t jungle, std::int64_t breaks, std::int64_t pads, std::int64_t next, std::int64_t drums, std::int64_t edited, std::int64_t variation)
{
    using Kind = virt::ItemRef::Kind;
    auto listRow = [&] (ListId l, int row) { auto& b = l == ListId::groups ? main->groupsBrowser() : main->browser(); return in (b, b.boundsOfRow (row).getCentre()); };
    std::string before;
    auto shut = [&] { for (auto n : { next, drums, jungle }) (void) m->organisation().setCollapsed (virt::NodeId { n }, true); m->rebuildTree(); };
    /** Held over the closed divider, then over the closed folder in it, nothing let go. Says how long each took. */
    auto wayIn = [&] (const std::string& what, const std::function<void (juce::Point<float>)>& to)
    {
        double at = 0;
        on ([&] { to (rowAt (next)); at = nowMs(); });
        rest (450);
        check (ask ([&] { return ! shown (drums); }), what + " held over a closed divider: still closed after 0.45 s, so that passing over it opens nothing");
        const bool first = until ([&] { return shown (drums); }, 3000);
        const double one = nowMs() - at;
        on ([&] { to (rowAt (drums)); at = nowMs(); });
        const bool second = until ([&] { return shown (edited); }, 3000);
        const double two = nowMs() - at;
        check (first && second && one >= 700 && two >= 700, what + ": the divider opens, then the closed folder in it (" + std::to_string ((int) one) + " and " + std::to_string ((int) two) + " ms)");
        check (ask ([&] { return closed (next) && closed (drums); }), "(for the drag only)");
    };
    auto held1 = [&] (juce::Point<float> p) { glide (p, left); };
    auto after = [&] (const std::string& what, const std::function<bool()>& there)
    {
        check (until (there, 2000), what + ", let go in the folder inside: it is there");
        on ([&]
        {
            check (! closed (next) && ! closed (drums) && shown (edited) && closed (jungle), "the way there stays open; the other divider stays closed");
            while (stored() != before && m->canUndo()) m->undo();
            check (stored() == before, "(one step back)");
        });
        settle();
        rest (300);                                                        // JUCE keeps the image of the last drag for a moment
    };

    // several samples of the library
    std::vector<std::int64_t> two;
    on ([&]
    {
        before = stored();
        main->browser().setScrollPosition (0);
        click (listRow (ListId::library, 1));
        event (listRow (ListId::library, 0), cmd); event (hand, left | cmd); event (hand, cmd); event (hand, 0);
    });
    settle();
    on ([&] { shut(); { const AppModel::ListScope l (*m, ListId::library); for (const auto& r : m->selection().items()) two.push_back (r.id); } check (two.size() == 2, "(two samples selected)"); event (listRow (ListId::library, 1), 0); event (hand, left); });
    wayIn ("two samples", held1);
    on ([&] { glide (rowAt (edited), left); });
    rest (80);
    on ([&] { check (tree().dropText().startsWith ("Add 2 samples to Edited"), "the words say where: " + tree().dropText().toStdString()); snap ("groups-14-opened-two.png"); event (hand, 0); });
    after ("two samples", [&] { const auto r = refs (edited); int n = 0; for (auto id : two) for (const auto& x : r) n += x == virt::ItemRef { Kind::sample, id }; return n == 2; });

    // an edited sample, from a Groups folder
    on ([&] { click (rowAt (jungle)); if (closed (jungle)) click (in (tree(), tree().chevronOf (jungle).toFloat())); click (rowAt (breaks)); });
    settle();
    on ([&] { click (listRow (ListId::groups, 2)); });
    settle();
    on ([&] { shut(); event (listRow (ListId::groups, 2), 0); event (hand, left); });
    wayIn ("an edited sample", held1);
    on ([&] { glide (rowAt (edited), left); });
    rest (80);
    on ([&] { event (hand, 0); });
    after ("the edited sample", [&] { const auto r = refs (edited); return std::find (r.begin(), r.end(), virt::ItemRef { Kind::virtualSample, variation }) != r.end(); });

    // the editor's tile
    TileStandIn tile;
    std::int64_t token = 0, where = 0;
    const auto was = tree().onEditorTileDropped;
    const auto wasTo = tree().onEditorTileTo;
    on ([&]
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("sonicVaultEditorTile", 7); o->setProperty ("virtualId", (juce::int64) 0); o->setProperty ("name", "Amen up 3"); o->setProperty ("unsaved", true);
        tile.data = juce::var (o);
        tree().onEditorTileTo = nullptr;
        tree().onEditorTileDropped = [&] (std::int64_t a, std::int64_t b) { token = a; where = b; };
        shut();
        const auto b = main->getLocalArea (&main->browser(), main->browser().getLocalBounds());
        tile.setBounds (b.getCentreX() - 60, b.getCentreY() - 20, 120, 40);
        main->addAndMakeVisible (tile);
        event (tile.getBounds().toFloat().getCentre(), 0); event (hand, left);
    });
    wayIn ("the editor's tile", held1);
    on ([&] { glide (rowAt (edited), left); });
    rest (80);
    on ([&] { event (hand, 0); });
    after ("the tile", [&] { return token == 7 && where == edited; });
    on ([&] { main->removeChildComponent (&tile); tree().onEditorTileDropped = was; tree().onEditorTileTo = wasTo; });

    // a folder of the tree
    on ([&]
    {
        shut();
        (void) m->organisation().setCollapsed (virt::NodeId { jungle }, false); m->rebuildTree();
        event (rowAt (pads), 0); event (hand, left);
    });
    wayIn ("a folder", held1);
    on ([&] { glide (rowAt (edited), left); event (hand, 0); (void) m->organisation().setCollapsed (virt::NodeId { jungle }, true); m->rebuildTree(); });
    after ("the folder", [&] { return kids (edited) == std::vector<std::int64_t> { pads }; });

    // opened on the way and not used: closed again; and Escape
    on ([&]
    {
        shut();
        (void) m->organisation().setCollapsed (virt::NodeId { jungle }, false); m->rebuildTree();
        event (rowAt (pads), 0); event (hand, left); glide (rowAt (next), left);
    });
    (void) until ([&] { return shown (drums); }, 3000);
    on ([&] { glide (rowAt (breaks), left); event (hand, 0); });
    rest();
    on ([&]
    {
        check (kids (breaks).back() == pads && closed (next) && ! shown (drums), "let go in another folder: the divider opened on the way closes again");
        m->undo();
        shut();
        (void) m->organisation().setCollapsed (virt::NodeId { jungle }, false); m->rebuildTree();
        event (rowAt (pads), 0); event (hand, left); glide (rowAt (next), left);
    });
    (void) until ([&] { return shown (drums); }, 3000);
    on ([&] { key (juce::KeyPress::escapeKey); event (hand, 0); check (! shown (drums) && closed (next) && stored() == before, "Escape: it closes, and nothing has moved"); });

    // slowly, a pixel at a time: the next one opens as well
    on ([&] { shut(); (void) m->organisation().setCollapsed (virt::NodeId { jungle }, false); m->rebuildTree(); event (rowAt (pads), 0); event (hand, left); glide (rowAt (next), left); });
    (void) until ([&] { return shown (drums); }, 3000);
    on ([&] { const auto to = rowAt (drums); while (hand.y < to.y) event (hand.translated (0, 1), left); });
    check (until ([&] { return shown (edited); }, 3000), "moved on slowly, one point at a time: the folder below opens as well");
    on ([&]
    {
        key (juce::KeyPress::escapeKey); event (hand, 0);
        for (auto n : { jungle, next, drums }) (void) m->organisation().setCollapsed (virt::NodeId { n }, false);
        m->rebuildTree();
        check (stored() == before, "(nothing has moved)");
        click (rowAt (breaks));
    });
    settle();
}

/** D-62 item 1: the plus of every divider and folder. */
void GroupsSelfTest::Impl::pluses (std::int64_t jungle, std::int64_t breaks, std::int64_t amen, std::int64_t pads, std::int64_t next, std::int64_t drums)
{
    using K = virt::NodeKind;
    const auto plus = [&] (std::int64_t n) { (void) tree().scrollToRow (n); return in (tree(), tree().plusOf (n).toFloat()); };
    std::string before;
    std::size_t steps = 0;
    std::int64_t held = 0;
    on ([&]
    {
        held = node (K::collection, "Best of June", jungle);
        m->rebuildTree();
        bool all = true;
        for (auto n : { jungle, breaks, amen, pads, next, drums }) { (void) tree().scrollToRow (n); all = all && tree().plusOf (n) != juce::Point<int>() && tree().rowBounds (n).contains (tree().plusOf (n)); }
        (void) tree().scrollToRow (held);
        check (all && shown (held) && tree().plusOf (held) == juce::Point<int>(), "every divider and folder has a plus on its row; a collection, which holds no folders, has none");
        check (tree().partsApart(), "and the plus touches neither the name, the count nor the dots");
        m->undo();
        before = stored(); steps = m->organisation().undoCount();
        click (rowAt (pads));                                              // something else is chosen
        event (plus (next), 0);
    });
    settle();
    on ([&]
    {
        snap ("groups-13-plus.png");
        check (tree().tipAt (tree().plusOf (next)) == u8 ("New folder in \xE2\x80\x9CNext Track\xE2\x80\x9D") && tree().tipAt (tree().plusOf (pads)) == u8 ("New folder in \xE2\x80\x9CPads\xE2\x80\x9D (\xE2\x87\xA7\xE2\x8C\x98N)"),
               "the tooltip names the place, and for the chosen row the keys (" + tree().tipAt (tree().plusOf (pads)).toStdString() + ")");
        click (plus (next));
        check (tree().renameField() != nullptr && kids (next).size() == 2 && kids (pads).empty(), "a click on a divider's plus makes a folder in that divider, not in what is chosen, and asks for its name");
        type ("Tops"); key (juce::KeyPress::returnKey);
    });
    rest();
    on ([&]
    {
        const auto k = kids (next);
        check (k.size() == 2 && nameOf (k[1]) == "Tops" && tree().chosen() == k[1] && shown (k[1]), "named, shown and chosen");
        check (m->organisation().undoCount() == steps + 1, "making and naming it are one undo step");
        m->undo();
        check (stored() == before, "one Undo takes it back, name and all");
        m->redo();
        check (kids (next).size() == 2 && nameOf (kids (next)[1]) == "Tops", "Redo brings it back with its name");
        m->undo();
        // a folder in a closed folder in a closed divider: the way to it opens
        (void) m->organisation().setCollapsed (virt::NodeId { drums }, true);
        m->rebuildTree();
    });
    rest();
    const auto edited = ask ([&] { return kids (drums).size() == 1; });
    on ([&]
    {
        check (edited && closed (drums), "(a closed folder)");
        click (plus (drums));
        type ("Kicks"); key (juce::KeyPress::returnKey);
    });
    rest();
    on ([&]
    {
        const auto k = kids (drums);
        check (k.size() == 2 && nameOf (k[1]) == "Kicks" && ! closed (drums) && shown (k[1]), "a closed folder's plus opens it and makes the folder inside");
        m->undo();
        click (plus (amen));
        key (juce::KeyPress::escapeKey);
    });
    rest();
    on ([&]
    {
        const auto k = kids (amen);
        check (k.size() == 1 && nameOf (k[0]) == "New folder", "deeper too; Escape keeps the first name");
        m->undo();
        check (stored() == before, "(and Undo)");
        event (plus (pads), 0); event (hand, left); glide (rowAt (next), left); event (hand, 0);
        check (stored() == before && ! tree().dropText().isNotEmpty(), "pressed and let go elsewhere, the plus makes nothing and drags nothing");
        click (plus (pads), left, 2);
        check (kids (pads).size() == 1 && tree().renameField() != nullptr, "a double-click makes one folder, not two, and its name is asked for");
        type ("Warm"); key (juce::KeyPress::returnKey);
    });
    rest();
    on ([&]
    {
        check (kids (pads).size() == 1 && nameOf (kids (pads)[0]) == "Warm", "(named)");
        while (stored() != before && m->canUndo()) m->undo();
        check (stored() == before, "(and back)");
        click (plus (jungle), right);                                      // the other button anywhere on the row is the menu
        check (open<OrgMenu>() != nullptr && stored() == before, "the right button on the plus is the row's menu");
        key (juce::KeyPress::escapeKey);
        click (rowAt (breaks));
    });
    settle();
}

/** The Collections tab: everything that is not a divider's folder, also what is inside dividers. */
void GroupsSelfTest::Impl::collections (std::int64_t jungle, std::int64_t sample, std::int64_t variation)
{
    using K = virt::NodeKind;
    std::int64_t dropAt = 0, best = 0, rainy = 0, song = 0, pack = 0, loose = 0, smart = 0, made = 0;
    auto bar = [&]() -> CollectionsBar& { return *main->collectionsBar(); };
    auto tileAt = [&] (std::int64_t n) { (void) bar().scrollToRow (n); return in (bar(), bar().rowBounds (n).toFloat().getCentre()); };
    on ([&]
    {
        best = node (K::collection, "Best of June", jungle);
        rainy = node (K::collection, "Rainy pads", {});
        song = node (K::songProject, "Dub plate", jungle);
        pack = node (K::packProject, "TG Jungle Vol. 1", {});
        loose = node (K::folder, "Loose ends", {});
        search::SmartQuery q; q.text = "break";
        std::string error;
        if (const auto id = m->createSmartFolder ("All breaks", std::nullopt, q, std::nullopt, error)) smart = *id;
        main->selectTab (1);
    });
    settle();
    on ([&]
    {
        check (main->collectionsBar() != nullptr, "the Collections tab has its bar");
        if (main->collectionsBar() == nullptr) return;
        bool all = true;
        for (auto n : { best, rainy, song, pack, loose, smart }) { all = all && bar().scrollToRow (n) && ! bar().rowBounds (n).isEmpty(); }
        check (all && bar().rowCount() == 6, "it offers collections, smart folders, song and pack projects and loose folders, those inside a divider too, and no divider or its folders (" + std::to_string (bar().rowCount()) + ")");
        check (tree().isVisible() && main->sidebarView().isVisible(), "Libraries and Groups stay in view");
        click (tileAt (rainy));
        const AppModel::ListScope l (*m, ListId::library);
        check (bar().chosen() == rainy && m->source().nodeId == rainy, "a click shows it in the upper list");
        snap ("groups-10-collections.png");
        const juce::StringArray f { juce::String::fromUTF8 (pathToUtf8 (m->absolutePath (sample)).c_str()) };
        juce::ComponentPeer::DragInfo i; i.files = f; i.position = tileAt (rainy).toInt();
        (void) main->getPeer()->handleDragMove (i); (void) main->getPeer()->handleDragDrop (i);
    });
    rest();
    if (! ask ([&] { return main->collectionsBar() != nullptr; })) return;
    on ([&]
    {
        check (refs (rainy) == std::vector<virt::ItemRef> { { virt::ItemRef::Kind::sample, sample } }, "a sample dropped on a collection is in it");
        put (rainy, { { virt::ItemRef::Kind::virtualSample, variation } });
        click (tileAt (rainy), right);
        check (pick ("Rename") && bar().renameField() != nullptr, "the row menu, Rename in place");
        key ('A', cmd, 'a'); type ("Rainy days"); key (juce::KeyPress::returnKey);
    });
    rest();
    on ([&]
    {
        check (nameOf (rainy) == "Rainy days", "renamed");
        const auto before = kids ({});
        event (tileAt (loose), 0); event (hand, left);
        const auto r = bar().rowBounds (rainy).toFloat();
        glide (in (bar(), { r.getX() + 6, r.getCentreY() }), left); event (hand, 0);
        const auto after = kids ({});
        check (after != before && std::find (after.begin(), after.end(), loose) < std::find (after.begin(), after.end(), rainy), "dragged before another one, it is there");
        m->undo();
        check (kids ({}) == before, "and Undo puts it back");
        if (const auto id = bar().create (std::nullopt, K::collection)) made = *id;
        type ("Set opener"); key (juce::KeyPress::returnKey);
    });
    rest();
    on ([&]
    {
        check (made > 0 && nameOf (made) == "Set opener" && bar().chosen() == made && refs (made).empty(), "a new collection, named where it is");
        m->undo(); m->undo();
        click (tileAt (rainy));
    });
    settle();
    // From a collection onto a Groups folder: added, not moved.
    rest (300);
    on ([&]
    {
        { const AppModel::ListScope l (*m, ListId::library); m->setView (View::list); }
        main->browser().updateFromModel();
        auto& b = main->browser();
        const auto from = in (b, b.boundsOfRow (1).getCentre());
        std::int64_t target = kids (jungle).front();
        for (auto n : kids (jungle)) if (nameOf (n) == "Pads") target = n;
        dropAt = target;
        event (from, 0); event (from, left); glide (rowAt (target), left);
    });
    rest (80);
    on ([&]
    {
        const auto target = dropAt;
        const auto said = tree().dropText();
        event (hand, 0);
        check (said.startsWith ("Add 1 sample to Pads") && refs (rainy).size() == 2,
               "from a collection outside Groups the words say Add, and nothing leaves the collection (" + said.toStdString() + ")");
        bool there = false;
        for (const auto& ref : refs (target)) there = there || ref == virt::ItemRef { virt::ItemRef::Kind::virtualSample, variation };
        check (there, "the edited sample is in the Groups folder as well");
        main->selectTab (0);
    });
    settle();
    on ([&] { check (main->collectionsBar() == nullptr, "Browse has no bar"); });
}

void GroupsSelfTest::Impl::large()
{
    std::int64_t firstDivider = 0, last = 0;
    on ([&]
    {
        start ("large", false);
        auto& db = m->database();
        db::Transaction tx (db);
        const char* words[] = { "Breaks", "Bass", "Pads", "FX", "Reese", "Amen", "Hats", "Vocals" };
        for (int i = 1; i <= 5000; ++i)
        {
            const int group = (i - 1) / 100 * 100 + 1;                     // 50 dividers with 99 folders each, up to 10 deep
            auto st = db.prepare ("INSERT INTO collection_nodes (id, uuid, parent_id, kind, name, sort_key, created_at, updated_at) VALUES (?1, ?2, ?3, ?4, ?5, ?6, 'x', 'x')");
            st.bind (1, i).bind (2, "u" + std::to_string (i));
            if (i == group) st.bindNull (3); else st.bind (3, i % 10 == 2 ? group : i - 1);
            char order[16]; std::snprintf (order, sizeof order, "a%05d", i);
            st.bind (4, i == group ? "group" : "folder").bind (5, std::string (words[i % 8]) + " " + std::to_string (i)).bind (6, order).exec();
        }
        tx.commit();
        m->rebuildTree();
        firstDivider = 1; last = 5000;
        main->setSize (1440, 900);
    });
    keyboard();
    settle();
    double first = 0, scrolled = 0, worst = 0;
    int n = 0;
    on ([&]
    {
        auto& t = tree();
        m->rebuildTree();
        first = drawn (t);
        check (t.rowCount() == 5000, "5,000 folders, all open: every one is in the list");
        for (double y = 0; y < t.scrollBar().getMaximumRangeLimit(); y += 2711) { t.scrollBar().setCurrentRangeStart (y, juce::sendNotificationSync); const double d = drawn (t); scrolled += d; worst = std::max (worst, d); ++n; }
        m->rebuildTree();
        check (t.scrollToRow (last) && shown (last), "the last one can be reached");
        t.scrollBar().setCurrentRangeStart (700, juce::sendNotificationSync);                                                    // inside the first divider
        const auto held1 = t.rowBounds (firstDivider);
        check (held1.getY() == t.treeArea().getY() && held1.getHeight() > 0, "the divider in view stays at the top (" + held1.toString().toStdString() + " in " + t.treeArea().toString().toStdString() + ")");
        check (t.scrollBar().isVisible(), "with more than fits, there is a scroll bar");
        snap ("groups-9-large.png");
        for (const int width : { 174, 200, 248, 420 })
        {
            const auto was = t.getBounds();
            t.setBounds (was.withWidth (width));
            const bool apart = t.partsApart();
            if (width == 174) { juce::Image img (juce::Image::ARGB, t.getWidth(), t.getHeight(), true); { juce::Graphics g (img); t.paintEntireComponent (g, true); }
                                juce::File file (juce::String::fromUTF8 (pathToUtf8 (out / "groups-narrow.png").c_str())); file.deleteFile(); juce::FileOutputStream f (file); juce::PNGImageFormat().writeImageToStream (img, f); }
            t.setBounds (was);
            check (apart, "5,000 rows up to 10 deep at a width of " + std::to_string (width) + ": name, count, plus and dots do not touch");
        }
    });
    // D-62: a closed folder at the lower edge opens, the rows move, and what was aimed at stays the target; then the edges scroll.
    std::int64_t low = 0;
    float scrolledTo = 0;
    std::string whole;
    on ([&]
    {
        auto& t = tree();
        (void) m->organisation().setCollapsed (virt::NodeId { 102 }, true);
        m->rebuildTree();
        (void) t.scrollToRow (103); (void) t.scrollToRow (112);
        t.scrollBar().setCurrentRangeStart (0, juce::sendNotificationSync);
        // the closed folder (with nine in it) as the last row that is wholly in view
        const auto a = t.treeArea();
        while (t.rowBounds (102).isEmpty()) t.scrollBar().setCurrentRangeStart (t.scrollBar().getCurrentRangeStart() + 20, juce::sendNotificationSync);
        t.scrollBar().setCurrentRangeStart (t.scrollBar().getCurrentRangeStart() + t.rowBounds (102).getBottom() - a.getBottom() + 24, juce::sendNotificationSync);
        whole = stored();
        const auto r = t.rowBounds (102), from = t.rowBounds (100);
        check (! r.isEmpty() && ! from.isEmpty() && r.getBottom() <= a.getBottom() - 22, "(a closed folder near the lower edge)");
        event (in (t, from.toFloat().getCentre()), 0); event (hand, left); glide (in (t, r.toFloat().getCentre()), left);
        scrolledTo = (float) t.scrollBar().getCurrentRangeStart();
        low = 102;
    });
    check (until ([&] { return tree().rowCount() == 5000; }, 3000), "it opens");
    rest (200);
    on ([&]
    {
        auto& t = tree();
        const auto r = t.rowBounds (low);
        check (t.scrollBar().getCurrentRangeStart() > scrolledTo + 20 && shown (105), "and the rows move up to show what is in it");
        check (! r.contains (t.getLocalPoint (main.get(), hand).toInt()), "(the pointer is over another row now)");
        check (t.dropText().contains (juce::String (nameOf (low))), "what a drop does has not changed: " + t.dropText().toStdString());
        snap ("groups-15-rows-moved.png");
        event (hand, 0);
        const auto parent = m->organisation().node (virt::NodeId { 100 })->parent;
        check (parent && parent->value == low, "let go without moving: it is in the folder that was aimed at (" + (parent ? nameOf (parent->value) : std::string ("top")) + ")");
        m->undo();
        check (stored() == whole, "(and back)");
        t.scrollBar().setCurrentRangeStart (4000, juce::sendNotificationSync);
        const auto a = t.treeArea();
        event (in (t, a.toFloat().getCentre()), 0); event (hand, left);
        glide (in (t, { a.getCentreX() * 1.0f, a.getBottom() - 6.0f }), left);
    });
    rest (600);
    double down = 0;
    on ([&]
    {
        auto& t = tree();
        down = t.scrollBar().getCurrentRangeStart();
        check (down > 4030, "held at the lower edge, the list scrolls down (" + std::to_string ((int) down - 4000) + " points in 0.6 s)");
        const auto a = t.treeArea();
        glide (in (t, { a.getCentreX() * 1.0f, a.getY() + 6.0f }), left);
    });
    rest (600);
    on ([&]
    {
        check (tree().scrollBar().getCurrentRangeStart() < down - 30, "and at the upper edge up");
        key (juce::KeyPress::escapeKey); event (hand, 0);
        check (stored() == whole, "Escape: nothing has moved");
    });
    bring ([&] { return selftest::Target { main.get(), rowAt (55) }; });
    on ([&]
    {
        auto& t = tree();
        double dragWorst = 0, dragSum = 0;
        event (rowAt (55), 0); event (hand, left);
        const auto from = hand;
        for (int i = 1; i <= 40; ++i) { const auto a = nowMs(); event (from.translated ((float) (i % 7), (float) (i * 5 % 180) - 90), left); (void) drawn (t); const double d = nowMs() - a; dragSum += d; dragWorst = std::max (dragWorst, d); }
        key (juce::KeyPress::escapeKey); event (hand, 0);
        t.findField().setText ("reese 12", false);
        const auto a = nowMs();
        t.findField().onTextChange();
        const double find = nowMs() - a + drawn (t);
        check (t.foundText() != "" && t.rowCount() < 5000, "(found: " + t.foundText().toStdString() + ")");
        t.findField().setText ({}, false);
        t.findField().onTextChange();
        std::printf ("5,000 folders (development workspace, software drawing, not a benchmark): first drawing with reading the tree %.1f ms; scrolling, one drawing %.1f ms on average, %.1f at most (%d places); "
                     "one step of a drag with its drawing %.1f ms on average, %.1f at most; a letter typed in Find %.1f ms\n", first, scrolled / n, worst, n, dragSum / 40, dragWorst, find);
        check (first < 50 && worst < 50 && dragWorst < 50 && find < 50, "none of these holds the window for 50 ms");
    });
}

GroupsSelfTest::GroupsSelfTest (fs::path out, std::function<void (int)> done) : impl (new Impl)
{
    impl->out = fs::absolute (std::move (out));
    fs::create_directories (impl->out);
    impl->done = std::move (done);
    impl->worker = std::thread ([p = impl.get()]
    {
        try { p->steps(); if (! p->stopping) p->large(); }
        catch (const selftest::NoKeyboard& no) { p->on ([p, no] { std::printf ("FAIL  %s\n", no.why.c_str()); ++p->checks; ++p->failures; }); }
        if (p->stopping) return;
        std::fprintf (stdout, "%d of %d check(s) failed\n", p->failures, p->checks);
        std::fflush (stdout);
        juce::MessageManager::callAsync ([d = p->done, rc = p->failures > 0 ? 1 : 0] { d (rc); });
    });
}

GroupsSelfTest::~GroupsSelfTest()
{
    impl->stopping = true;
    if (impl->worker.joinable()) impl->worker.join();
    impl->main.reset();
    impl->m.reset();
}

} // namespace sv::gui
