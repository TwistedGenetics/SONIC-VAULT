#include "SavedStateSelfTest.h"
#include "GroupsPanel.h"
#include "Organisation.h"
#include "Panels.h"
#include "SelfTestWindow.h"
#include "sv/core/Hash.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include "sv/editor/RecipeStore.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/virtual/VirtualSamples.h"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <thread>
#include <typeinfo>

// SQLite's C API, its exact signature (sqlite3.h is private to sv_db): the library made unreadable for a moment.
struct sqlite3;
extern "C" int sqlite3_set_authorizer (sqlite3*, int (*) (void*, int, const char*, const char*, const char*, const char*), void*);

namespace sv::gui {
namespace fs = std::filesystem;
using W = editor::gui::EditorWindowA;

namespace {
void writeSound (const fs::path& file, double hz)
{
    constexpr std::uint32_t frames = 88200;
    std::string data;
    auto put = [&] (std::uint32_t v, int n) { for (int i = 0; i < n; ++i) data += (char) (v >> (8 * i) & 255); };
    data += "RIFF"; put (36 + frames * 4, 4); data += "WAVEfmt "; put (16, 4); put (1, 2); put (2, 2); put (44100, 4); put (44100 * 4, 4); put (4, 2); put (16, 2);
    data += "data"; put (frames * 4, 4);
    for (std::uint32_t i = 0; i < frames; ++i)
        for (const double k : { 1.0, 1.5 }) put ((std::uint32_t) (std::int16_t) std::lround (9000 * std::sin (6.283185307179586 * hz * k * i / 44100)), 2);
    fs::create_directories (file.parent_path());
    std::ofstream (file, std::ios::binary) << data;
}
std::string bytesOf (const fs::path& p) { std::ifstream f (p, std::ios::binary); return { std::istreambuf_iterator<char> (f), std::istreambuf_iterator<char>() }; }
int noEditedSamples (void*, int action, const char* table, const char*, const char*, const char*)
{
    return action == 20 && table != nullptr && std::strcmp (table, "virtual_samples") == 0 ? 1 : 0;      // SQLITE_READ: SQLITE_DENY
}
constexpr const char* amen = "Amen_170.wav";
constexpr const char* think = "Think_172.wav";
} // namespace

struct SavedStateSelfTest::Impl
{
    fs::path out;
    MakeWindow make;
    std::function<void (int)> done;
    std::unique_ptr<AppModel> m;
    SaveAndAddSelfTest::Window w;
    int checks = 0, failures = 0, notRun = 0;
    std::atomic<bool> stopping { false };
    std::thread worker;
    selftest::HeldWindows system;
    selftest::Hand mouse;
    bool stepRunning = false;
    std::unique_ptr<selftest::WindowOrder> order;
    int lost = 0;                                                // presses that reached nothing without being meant to
    juce::int64 clock = 0;
    std::string where;
    using Answer = std::shared_ptr<int>;                         // -1: none yet; 0: stay; 1: quit

    // ---- the worker's side, as in SaveAndAddSelfTest -----------------------------------------------------------------------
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
    bool pressed = false, meant = false, kept = false;
    std::optional<std::string> pressedOn;                        // the library, when a press reached nothing
    static std::string hashOf (const std::string& t) { return xxh3_128 (t.data(), t.size()).hex(); }
    static constexpr int left = juce::ModifierKeys::leftButtonModifier;
    void event (juce::Component& c, juce::Point<float> p, int mods)
    {
        clock = std::max (clock + 12, juce::Time::currentTimeMillis());
        auto* top = c.getTopLevelComponent();
        const bool down = juce::ModifierKeys (mods).isAnyMouseButtonDown(), hits = selftest::reached (*top, top->getLocalPoint (&c, p));
        // A press meant for a window that another one covers belongs to the one in front, there as on any desktop. It is not given to the covered one.
        if (down && ! pressed) kept = meant && ! hits;
        const bool goes = mouse.goes (*top, top->getLocalPoint (&c, p), down) && ! kept;
        if (! down) kept = false;
        if (down && ! pressed && ! hits)
        {
            if (! meant) ++lost;
            auto* modal = juce::Component::getCurrentlyModalComponent();
            auto* has = juce::Component::getCurrentlyFocusedComponent();
            std::printf ("      modal: %s; the keyboard: %s in \"%s\"; library %s\n%s", modal != nullptr ? modal->getName().toRawUTF8() : "none", has != nullptr ? typeid (*has).name() : "nowhere",
                         has != nullptr ? has->getTopLevelComponent()->getName().toRawUTF8() : "", hashOf (stored()).c_str(), order != nullptr && ! meant ? order->text().c_str() : "");
            std::fflush (stdout);
            pressedOn = stored();
        }
        if (std::exchange (pressed, down) && ! down && pressedOn)
        {
            check (stored() == *pressedOn, "(a press that reached nothing wrote nothing to the library)");
            pressedOn.reset();
        }
        if (auto* peer = top->getPeer(); peer != nullptr && goes)
            peer->handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, top->getLocalPoint (&c, p), juce::ModifierKeys (mods),
                                    juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation, clock);
    }
    void click (juce::Component& c, juce::Point<float> p, int times = 1)
    {
        clock = std::max (clock, juce::Time::currentTimeMillis()) + 1000;
        juce::Component::SafePointer<juce::Component> safe (&c);
        for (int i = 0; i < times && safe != nullptr; ++i) { event (c, p, 0); event (c, p, left); if (safe != nullptr) event (c, p, 0); }
    }
    void click (juce::Component& c) { click (c, selftest::placeOn (c).value_or (c.getLocalBounds().toFloat().getCentre())); }
    void picture (juce::Component& c, const std::string& name)
    {
        const auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
        juce::File file (juce::String::fromUTF8 (pathToUtf8 (out / name).c_str()));
        file.deleteFile();
        juce::FileOutputStream f (file);
        std::printf ("%s %s\n", f.openedOk() && juce::PNGImageFormat().writeImageToStream (img, f) ? "rendered" : "COULD NOT RENDER", name.c_str());
    }

    // ---- the app
    std::vector<EditorHost*> open() { return w.editors(); }
    std::int64_t number (const std::string& sql) { return m->database().scalarInt (sql.c_str()); }
    std::int64_t live() { return number ("SELECT count(*) FROM virtual_samples WHERE trashed_at IS NULL"); }
    std::int64_t all() { return number ("SELECT count(*) FROM virtual_samples"); }
    std::int64_t node (const std::string& name) { return number ("SELECT COALESCE(max(id), 0) FROM collection_nodes WHERE name = '" + name + "' AND trashed_at IS NULL"); }
    std::int64_t items() { return number ("SELECT count(*) FROM collection_items"); }
    /** Everything an edited sample consists of, row by row: name, there or deleted, its recipe, its saved versions, its markers. */
    std::string stored()
    {
        std::string s;
        for (const char* q : { "SELECT v.id || ' ' || v.name || ' ' || 'deleted ' || (v.trashed_at IS NOT NULL) || ' ' || hex(r.hash) || ' versions ' || (SELECT group_concat(hex(x.hash)) FROM virtual_recipe_history h JOIN recipes x ON x.id = h.recipe_id"
                               " WHERE h.virtual_id = v.id) FROM virtual_samples v JOIN recipes r ON r.id = v.recipe_id ORDER BY v.id",
                               "SELECT virtual_id || ' ' || start_frame || ' ' || detector || ' ' || COALESCE(strength, '-') FROM virtual_slices ORDER BY virtual_id, start_frame",
                               "SELECT id || ' ' || name || ' ' || (trashed_at IS NOT NULL) FROM collection_nodes ORDER BY id",
                               "SELECT id || ' ' || node_id || ' ' || COALESCE(virtual_id, 0) || ' ' || COALESCE(sample_id, 0) FROM collection_items ORDER BY id" })
        {
            auto st = m->database().prepare (q);
            while (st.step()) s += st.text (0) + "\n";
            s += "--\n";
        }
        return s;
    }
    /** What an editor holds. */
    static std::string held (EditorHost& e)
    {
        const auto& s = e.document().controller().session();
        std::string t = s.recipeHash();
        for (const auto& k : s.sliceMarkers()) t += " " + std::to_string (k.frame) + k.detector;
        return t;
    }
    static std::string hash (EditorHost& e) { return e.document().controller().session().recipeHash(); }
    std::int64_t liveWith (const std::string& recipe) { return number ("SELECT count(*) FROM virtual_samples v JOIN recipes r ON r.id = v.recipe_id WHERE v.trashed_at IS NULL AND lower(hex(r.hash)) = '" + recipe + "'"); }
    static bool says (EditorHost& e) { return e.getName().contains ("Edited"); }              // the title's mark
    juce::AlertWindow* question()
    {
        auto* a = dynamic_cast<juce::AlertWindow*> (juce::ModalComponentManager::getInstance()->getModalComponent (0));
        return a != nullptr && a->isCurrentlyModal() ? a : nullptr;
    }
    /** As MainWindow::requestQuit, in this same message. */
    Answer quitNow()
    {
        auto a = std::make_shared<int> (-1);
        std::vector<juce::Component::SafePointer<EditorHost>> list;
        for (auto* e : open()) list.emplace_back (e);
        EditorHost::confirmQuit (std::move (list), [a] (bool q) { *a = q ? 1 : 0; }, m.get());
        return a;
    }
    bool asks (const Answer& a) { return *a == -1 && question() != nullptr && (question()->getName() == "Save changes?" || question()->getName() == "Undone slices"); }
    bool aboutUndone() { return question() != nullptr && question()->getName() == "Undone slices"; }
    bool quits (const Answer& a) { return *a == 1 && question() == nullptr; }
    /** A click on a button of the question. False when there is none. */
    bool press (const juce::String& text)
    {
        auto b = std::make_shared<juce::Component::SafePointer<juce::Button>>();
        on ([this, b, text] { if (auto* q = question()) for (auto* c : q->getChildren()) if (auto* k = dynamic_cast<juce::Button*> (c); k != nullptr && k->getButtonText() == text) *b = k; });
        if (*b == nullptr) return false;
        bring ([b] { return selftest::Target { b->getComponent() }; });
        auto was = std::make_shared<juce::AlertWindow*> (nullptr);
        on ([this, b, was] { *was = question(); if (*b != nullptr) click (**b); });
        return until ([this, b] { return *b == nullptr; }, "the question to close");
    }
    /** Quits at once after `first`, in one message, and expects the question or none. The answer given: `button`. */
    void quitAfter (const std::string& what, const std::function<void()>& first, bool asked, const juce::String& button = "Cancel")
    {
        auto a = std::make_shared<Answer>();
        on ([&, a] { if (first) first(); *a = quitNow(); check (asked ? asks (*a) : quits (*a), what + (asked ? ": it asks" : ": no question") + (asks (*a) ? " (asked: " + question()->getName().toStdString() + ": " + question()->getDescription().replace ("\n", " ").toStdString() + ")" : quits (*a) ? " (it quits)" : " (neither)")); });
        if (! press (button)) { if (asked) check (false, what + ": no question to answer with " + button.toStdString()); return; }
        (void) until ([a] { return **a != -1; }, "the answer");
        on ([&, a] { check (**a == (button == "Cancel" ? 0 : 1), what + ": " + button.toStdString() + (button == "Cancel" ? " keeps the app" : " lets it quit")); });
    }

    // ---- steps
    int rowOf (const std::string& part)
    {
        const AppModel::ListScope here (*m, ListId::library);
        for (int i = 0; i < (int) m->resultCount(); ++i) if (const auto* r = m->row (i); r != nullptr && r->id > 0 && r->filename.find (part) != std::string::npos) return i;
        return -1;
    }
    EditorHost* openSample (const std::string& part)
    {
        auto e = std::make_shared<EditorHost*> (nullptr);
        std::size_t was = 0;
        if (! until ([&] { return rowOf (part) >= 0 && w.main->browser().isShowing(); }, "the row " + part)) return nullptr;
        on ([&] { was = open().size(); w.window->toFront (true); });
        auto place = [this, part] { auto& b = w.main->browser(); return b.boundsOfRow (rowOf (part)).toFloat().getIntersection (b.getLocalBounds().toFloat()).getCentre(); };
        bring ([&] { return selftest::Target { &w.main->browser(), place() }; });
        on ([&] { click (w.main->browser(), place(), 2); });
        if (! until ([&] { return open().size() == was + 1; }, "the editor on " + part)) return nullptr;
        on ([&, e] { *e = open().back(); });
        pause (150);
        return *e;
    }
    /** "Open Original" in an editor: another edit of the same file. */
    EditorHost* another (EditorHost* from)
    {
        auto e = std::make_shared<EditorHost*> (nullptr);
        std::size_t was = 0;
        on ([&] { was = open().size(); from->bringForward(); });
        bring ([&] { return selftest::Target { from->editorWindow().button ("Open Original") }; });
        on ([&] { click (*from->editorWindow().button ("Open Original")); });
        if (! until ([&] { return open().size() == was + 1; }, "another editor")) return nullptr;
        on ([&, e] { *e = open().back(); });
        pause (150);
        return *e;
    }
    void pitch (EditorHost* e, int semitones)
    {
        on ([&] { e->bringForward(); });
        auto at = [e] { return e->editorWindow().pitchBoxBounds (0).toFloat().getCentre(); };
        bring ([&] { return selftest::Target { &e->editorWindow(), at() }; });
        on ([&]
        {
            auto& c = e->editorWindow();
            const int was = e->document().controller().recipe().pitch.transposeSemitones;
            const auto from = at();
            clock = std::max (clock, juce::Time::currentTimeMillis()) + 1000;
            event (c, from, 0); event (c, from, left);
            for (int i = 1; i <= 8; ++i) event (c, from.translated (0, (float) (-semitones * i)), left);
            event (c, from.translated (0, (float) (-semitones * 8)), 0);
            check (e->document().controller().recipe().pitch.transposeSemitones == was + semitones, "(the pitch box dragged by " + std::to_string (semitones) + " semitones)");
        });
        pause (200);
    }
    /** Save & Add with the mouse, into Breaks. */
    void saveAndAdd (EditorHost* e, const std::string& name)
    {
        on ([&] { e->bringForward(); e->choosePlace (node ("Breaks")); e->editorWindow().saveAndAdd().setName (name); });
        pause (250);
        bring ([&] { return selftest::Target { &e->editorWindow().saveAndAdd().saveButton() }; });
        std::int64_t was = 0;
        on ([&] { was = live(); click (e->editorWindow().saveAndAdd().saveButton()); check (live() == was + 1 && ! e->unsaved(), "(Save & Add: \"" + name + "\" is in Breaks)"); });
    }
    void closeAll()
    {
        on ([&] { if (auto* q = question()) q->exitModalState (0); });
        pause (50);
        on ([&] { for (auto* e : open()) { e->giveUpDock(); e->onClosed (e); } });
        (void) until ([&] { return open().empty(); }, "the editors to close");
    }
    void start()
    {
        AppModel::Options o;
        o.database = out / "data" / "library.sqlite"; o.peaks = out / "data" / "peaks.sqlite";
        o.audio = false; o.simulatedAudio = true; o.watchFolders = false; o.autoUpdate = false;
#ifdef SV_SCHEMA11_SELFTEST
        o.schema11 = true;                                           // this test's own library only; never in a build for anybody
#endif
        m = std::make_unique<AppModel> (o);
        m->setOrganisationSidebar (true);
        m->setIconFolder (out / "data" / "icons");
        w = make (*m, juce::File (juce::String::fromUTF8 (pathToUtf8 (out / "data" / "settings.xml").c_str())));
        w.window->setTopLeftPosition (selftest::usableDisplay().getPosition()); w.window->setSize (1720, 1040); selftest::HeldWindows::hold (*w.window);
    }
    void stop() { w = {}; m.reset(); }

    void undoAndQuit();
    enum class Way { quit, close, undoButton, version };
    void sameStepAgain (Way way);
    bool isOpen (EditorHost* e) { for (auto* o : open()) if (o == e) return true; return false; }
    void several();
    void deleted();
    void otherVersion();
    void twoEditors();
    void markers();
    void slicesTakenBack();
    void restart();
    void manyEditors();
    void changedSource (const fs::path& file);
    void sliceOfLaterVersion();
    void fittedSlice();
    void unreadable();
    void libraryGoes();
    void spaceBar (bool docked);
    void windowMenu();
    void questions();
    void steps();
    // ---- keys, for whatever has the keyboard in that window
    void key (juce::Component& in, juce::KeyPress k) { if (auto* p = in.getTopLevelComponent()->getPeer()) (void) p->handleKeyPress (k); }
    static juce::KeyPress space() { return juce::KeyPress (juce::KeyPress::spaceKey, juce::ModifierKeys::noModifiers, ' '); }
    void keyboard (std::function<juce::Component*()> c) { selftest::needKeyboard ([this] (std::function<void()> f) { on (std::move (f)); }, std::move (c), stopping); }
};

/** Save & Add, undone in the main window, then Quit in the same moment. */
void SavedStateSelfTest::Impl::undoAndQuit()
{
    auto* e = openSample (amen);
    if (e == nullptr) return;
    quitAfter ("nothing edited, Quit", {}, false);
    pitch (e, 3);
    quitAfter ("an edit that was never saved, Quit", {}, true);
    std::string before, edit;
    std::int64_t liveBefore = 0, allBefore = 0, itemsBefore = 0;
    on ([&] { edit = held (*e); before = stored(); liveBefore = live(); });
    saveAndAdd (e, "Amen one");
    quitAfter ("Save & Add, Quit", {}, false);

    quitAfter ("Save & Add undone, Quit at once", [&] { m->undo(); allBefore = all(); itemsBefore = items(); before = stored(); }, true);
    on ([&]
    {
        check (open().size() == 1 && held (*e) == edit && stored() == before && live() == liveBefore, "after Cancel the edit is still in the editor, and nothing was written");
        check (e->unsaved(), "and the editor says that it is not saved");
    });
    (void) until ([&] { return says (*e); }, "the title's mark for an edit that is not saved");
    quitAfter ("redone, Quit at once", [&] { m->redo(); }, false);
    (void) until ([&] { return ! says (*e); }, "the title without that mark: it is saved again");
    quitAfter ("undone and redone twice, Quit at once", [&] { m->undo(); m->redo(); m->undo(); m->redo(); }, false);
    quitAfter ("undone, redone and undone, Quit at once", [&] { m->undo(); m->redo(); m->undo(); before = stored(); }, true, "Don't Save");
    on ([&] { check (stored() == before && live() == liveBefore && all() == allBefore, "Don't Save writes nothing: " + std::to_string (live()) + " edited samples, " + std::to_string (all()) + " with the deleted ones"); });
    pause (1300);                                                // more than two of the editor's own looks
    quitAfter ("the same a second later", {}, true);
    // closed instead of quit
    auto closed = std::make_shared<bool> (false);
    on ([&, closed] { m->redo(); m->undo(); e->askToSave ([closed] (bool go) { *closed = go; }); check (question() != nullptr && ! *closed, "undone, then the editor's Close at once: it asks"); });
    (void) press ("Cancel");
    // a click on Save
    std::int64_t alike = 0;                                      // with this recipe, from earlier parts of this test
    quitAfter ("undone, Quit at once", [&] { m->redo(); m->undo(); alike = liveWith (hash (*e)); }, true, "Save");
    on ([&]
    {
        check (live() == liveBefore + 1 && all() == allBefore + 1 && liveWith (hash (*e)) == alike + 1 && items() == itemsBefore, "Save writes one edited sample with exactly this recipe, and nothing else: " + std::to_string (live()) + ", " + std::to_string (all()));
        before = stored();
    });
    quitAfter ("saved, Quit", {}, false);
    quitAfter ("the earlier one redone beside it, Quit at once", [&] { m->redo(); }, false);
    on ([&] { check (live() == liveBefore + 2, "both are there"); });
    // the editor's own Undo and Redo
    pitch (e, 1);
    quitAfter ("edited after saving, Quit", {}, true);
    on ([&] { e->editorWindow().onEvent ({ "undo" }); });
    quitAfter ("taken back in the editor, Quit", {}, false);
    closeAll();

    // what Save & Add saved first is still there when the editor goes back to it
    e = openSample (amen);
    if (e == nullptr) return;
    pitch (e, 2);
    saveAndAdd (e, "Amen early");
    pitch (e, 2);
    saveAndAdd (e, "Amen late");
    on ([&] { e->editorWindow().onEvent ({ "undo" }); });
    quitAfter ("two saved, back at the first of them, Quit", {}, false);
    saveAndAdd (e, "Amen early once more");
    quitAfter ("the same edit saved a second time, that one undone, Quit at once", [&] { m->undo(); }, true);
    quitAfter ("and redone, Quit at once", [&] { m->redo(); }, false);
    on ([&] { m->undo(); });
    on ([&] { e->editorWindow().onEvent ({ "redo" }); });
    quitAfter ("at the second, that one undone, Quit at once", [&] { m->undo(); }, true);
    closeAll();
}

/** The number of an undone step is given again; name, folder and label are the same, the edit is another. */
void SavedStateSelfTest::Impl::sameStepAgain (Way way)
{
    auto* a = openSample (amen);
    if (a == nullptr) return;
    pitch (a, 3);
    auto* b = another (a);
    if (b == nullptr) return;
    pitch (b, 5);
    saveAndAdd (a, "Amen two");
    std::string mine;
    std::int64_t theirs = 0;
    auto replaced = [&]
    {
        const auto step = m->organisation().undoTopId();
        const auto label = m->undoLabel();
        m->undo();
        b->choosePlace (node ("Breaks"));
        b->editorWindow().saveAndAdd().setName ("Amen two");
        const auto why = b->saveAndAddNow();
        check (! why && m->organisation().undoTopId() == step && m->undoLabel() == label, "(undone, and the other editor's edit saved under the same name: step " + std::to_string (step.value_or (0)) + " again, " + m->undoLabel() + ")");
        theirs = number ("SELECT max(id) FROM virtual_samples");
    };
    on ([&] { mine = held (*a); });
    if (way == Way::quit)
    {
        quitAfter ("the same step number and label for another edit, Quit at once", replaced, true, "Don't Save");       // one question: the other editor's is saved
        pause (1300);
        quitAfter ("the same a second later", {}, true);
        on ([&] { check (held (*a) == mine && open().size() == 2, "Cancel keeps both editors"); check (a->unsaved() && ! b->unsaved(), "only the one whose step was undone is not saved"); });
    }
    if (way == Way::close)
    {
        on ([&] { replaced(); a->closeButtonPressed(); check (question() != nullptr, "the same step number and label for another edit, Close at once: it asks"); });
        (void) press ("Cancel");
        pause (200);
        on ([&] { check (isOpen (a) && held (*a) == mine, "and after Cancel the editor is open with its edit"); });
    }
    if (way == Way::undoButton)
    {
        on ([&] { replaced(); });
        pause (700);
        on ([&]
        {
            auto& s = a->editorWindow().saveAndAdd();
            const auto was = stored();
            if (s.undoButton().isShowing()) click (s.undoButton());
            check (stored() == was, "Undo in its Save & Add section never takes back the other editor's step");
        });
    }
    if (way == Way::version)
    {
        // what a click on that version's name above the waveform calls; on the old code the line still had the undone one
        on ([&] { replaced(); a->editorWindow().onOpenVariation (theirs); });
        (void) until ([&] { for (auto* e : open()) if (e->openedVirtualId() == theirs) return true; return false; }, "the other version's editor");
        on ([&] { check (isOpen (a) && held (*a) == mine && open().size() == 3, "another version opened from it: it stays, with what is not saved (" + std::to_string (open().size()) + " editors)"); });
    }
    closeAll();
}

/** Three editors, one saved for good, one saved and undone, one never saved. */
void SavedStateSelfTest::Impl::several()
{
    auto* a = openSample (amen);
    if (a == nullptr) return;
    pitch (a, 1);
    saveAndAdd (a, "Amen kept");
    auto* b = another (a);
    if (b == nullptr) return;
    pitch (b, 2);
    auto* c = another (b);
    if (c == nullptr) return;
    pitch (c, 4);
    saveAndAdd (b, "Amen undone");
    std::vector<std::string> edits;
    std::string before;
    auto now = [&] { std::vector<std::string> v; for (auto* e : open()) v.push_back (held (*e)); return v; };
    on ([&] { edits = now(); });
    Answer answer;
    on ([&] { m->undo(); before = stored(); answer = quitNow(); check (asks (answer), "three editors, one of them just undone, Quit at once: it asks"); });
    if (press ("Don't Save"))
    {
        check (until ([&] { return asks (answer) || *answer != -1; }, "the next question"), "(and goes on)");
        on ([&] { check (asks (answer), "Don't Save in the first: the second is asked for too"); });
        (void) press ("Cancel");
        (void) until ([&] { return *answer != -1; }, "the answer");
        on ([&] { check (*answer == 0 && now() == edits && stored() == before, "Cancel in the second: the app stays, all three editors keep their edits, the first one's too, and nothing was written"); });
    }
    std::int64_t was = 0;
    std::vector<std::int64_t> alike;
    auto counts = [&] { return std::vector<std::int64_t> { liveWith (hash (*a)), liveWith (hash (*b)), liveWith (hash (*c)) }; };
    on ([&] { was = live(); alike = counts(); answer = quitNow(); check (asks (answer), "Quit again asks again"); });
    if (press ("Save"))
    {
        (void) until ([&] { return asks (answer) || *answer != -1; }, "the next question");
        if (press ("Save")) (void) until ([&] { return *answer != -1; }, "the answer");
        on ([&]
        {
            check (*answer == 1 && live() == was + 2, "Save and Save: two more edited samples, and the app may quit");
            check (now() == edits && counts() == std::vector<std::int64_t> { alike[0], alike[1] + 1, alike[2] + 1 }, "each of the two is in the library once more, with its own recipe; the one saved before is not saved again");
        });
        quitAfter ("three editors, all saved, Quit", {}, false);
    }
    closeAll();
}

/** An edited sample with its own editor, deleted in the main window. */
void SavedStateSelfTest::Impl::deleted()
{
    auto* e = openSample (think);
    if (e == nullptr) return;
    pitch (e, -2);
    std::int64_t id = 0;
    std::string recipe;
    on ([&] { e->editorWindow().onEvent ({ "save" }); check (e->document().virtualSample().has_value(), "(saved with Save)"); if (e->document().virtualSample()) id = e->document().virtualSample()->id; recipe = hash (*e); });
    quitAfter ("saved with Save, Quit", {}, false);
    auto remove = [&] { check (m->organise ("Could not delete it", [&] { return virt::moveVirtualSamplesToRecentlyDeleted (m->organisation(), {}, { id }); }), "(moved to Recently Deleted in the main window)"); };
    quitAfter ("the open edited sample deleted, Quit at once", remove, true);
    quitAfter ("the deletion undone, Quit at once", [&] { m->undo(); }, false);
    std::int64_t was = 0, alike = 0;
    quitAfter ("deleted again, Quit at once", [&] { m->redo(); was = live(); alike = liveWith (recipe); }, true, "Save");
    on ([&]
    {
        check (live() == was + 1 && liveWith (recipe) == alike + 1 && number ("SELECT count(*) FROM virtual_samples WHERE trashed_at IS NOT NULL AND id = " + std::to_string (id)) == 1,
               "Save keeps the edit as an edited sample that is there; the deleted one stays in Recently Deleted");
    });
    quitAfter ("saved again, Quit", {}, false);
    on ([&] { m->undo(); check (live() == was + 2, "the deletion can still be undone"); });
    // deleted for good
    on ([&]
    {
        const auto now = e->document().virtualSample()->id;
        const bool gone = m->organise ("x", [&] { return virt::moveVirtualSamplesToRecentlyDeleted (m->organisation(), {}, { now }); }) && virt::deleteVirtualSamplesNow (m->organisation(), {}, { now }).ok();
        check (gone, "(deleted for good)");
        was = live();
        alike = liveWith (recipe);
    });
    quitAfter ("deleted for good, Quit", {}, true, "Save");
    on ([&] { check (live() == was + 1 && liveWith (recipe) == alike + 1, "Save makes it again (" + std::to_string (live()) + ", " + std::to_string (liveWith (recipe)) + " with this recipe)"); });
    closeAll();
}

/** The sample in this editor got another version from somewhere else, as a slice does from its break's editor. */
void SavedStateSelfTest::Impl::otherVersion()
{
    auto* e = openSample (think);
    if (e == nullptr) return;
    pitch (e, 4);
    std::int64_t id = 0;
    on ([&] { e->editorWindow().onEvent ({ "save" }); if (e->document().virtualSample()) id = e->document().virtualSample()->id; });
    auto save = [&] (int semitones) { auto r = e->document().controller().recipe(); r.pitch.transposeSemitones = semitones; check (editor::RecipeStore (m->database()).save (id, r, "from elsewhere").ok(), "(another version saved elsewhere)"); };
    quitAfter ("another version of the open sample saved elsewhere, Quit at once", [&] { save (7); }, true);
    quitAfter ("this version saved again elsewhere, Quit at once", [&] { save (4); }, false);
    std::int64_t alike = 0;
    // Review 07, 3: Save says that there is a newer one, and never makes this edit the current one without that being chosen
    auto current = [&] { return number ("SELECT recipe_id FROM virtual_samples WHERE id = " + std::to_string (id)); };
    auto versions = [&] { return number ("SELECT count(*) FROM virtual_recipe_history WHERE virtual_id = " + std::to_string (id)); };
    std::int64_t newer = 0, had = 0;
    on ([&] { save (8); newer = current(); had = versions(); e->editorWindow().onEvent ({ "save" }); check (question() != nullptr && question()->getName() == "A newer version was saved elsewhere" && current() == newer, "Save with a newer version elsewhere asks first; the newer one is still the current one"); });
    if (press ("Cancel")) on ([&] { check (current() == newer && versions() == had && hash (*e) != "", "Cancel: the newer version stays the current one, and this edit is still here"); });
    on ([&] { check (e->unsaved(), "and it still counts as not saved"); e->editorWindow().onEvent ({ "save" }); });
    const auto samples = live();
    std::string mine;
    on ([&] { mine = hash (*e); });
    if (press ("Save as New Sample")) on ([&] { check (current() == newer && versions() == had && live() == samples + 1 && e->document().virtualSample() && e->document().virtualSample()->id != id && hash (*e) == mine && ! e->unsaved(), "Save as New Sample: the newer version is untouched, this edit is a sample of its own"); });
    // back to the first sample, in a second editor: both open at once
    closeAll();
    e = openSample (think);
    if (e == nullptr) return;
    pitch (e, 4);
    on ([&] { e->editorWindow().onEvent ({ "save" }); if (e->document().virtualSample()) id = e->document().virtualSample()->id; });
    on ([&] { save (7); save (4); });
    quitAfter ("another version again, Quit at once", [&] { save (9); alike = liveWith (hash (*e)); }, true, "Save as Newest");
    on ([&]
    {
        check (number ("SELECT count(*) FROM virtual_recipe_history WHERE virtual_id = " + std::to_string (id)) == 5 && liveWith (hash (*e)) == alike + 1, "Save as Newest adds a version with this edit; all the others stay in the list of versions");
    });
    quitAfter ("saved, Quit", {}, false);
    closeAll();
}

/** Review 07, 3, with two real editors: a slice is open and changed in its own editor, and the break's editor saves a new version of that slice. */
void SavedStateSelfTest::Impl::twoEditors()
{
    auto* whole = openSample (think);
    if (whole == nullptr) return;
    std::int64_t slice = 0;
    on ([&]
    {
        whole->editorWindow().onEvent ({ "slices-detected", 4, 2, "50" });
        std::size_t made = 0;
        const auto why = whole->makeSlicesNow (made);
        check (! why && made == 4, "(four slices made in the break's editor)" + (why ? ": " + *why : std::string()));
        if (whole->document().virtualSample()) slice = number ("SELECT coalesce(max(slice_virtual_id), 0) FROM virtual_slices WHERE start_frame = " + std::to_string (whole->document().controller().session().slices()[0]) + " AND virtual_id = " + std::to_string (whole->document().virtualSample()->id));
        check (slice > 0, "(the second slice)");
        w.openEdited (whole->sampleId(), slice);
    });
    if (slice == 0 || ! until ([&] { return open().size() == 2; }, "the slice's own editor beside the break's")) return;
    EditorHost* own = nullptr;
    on ([&] { own = open().back(); });
    pitch (own, 3);
    auto current = [&] { return number ("SELECT recipe_id FROM virtual_samples WHERE id = " + std::to_string (slice)); };
    auto versions = [&] { return number ("SELECT count(*) FROM virtual_recipe_history WHERE virtual_id = " + std::to_string (slice)); };
    std::int64_t first = 0, second = 0, count = 0;
    std::string mine;
    auto moveAndSave = [&] (std::int64_t by)
    {
        on ([&]
        {
            mine = held (*own); first = current(); count = versions();
            whole->bringForward();
            auto& s = whole->document().controller().session();
            check (s.moveSlice (0, s.slices()[0] + by).ok(), "(the slice's marker moved in the break's editor)");
            whole->editorWindow().onEvent ({ "save" });
        });
        check (press ("Save New Versions"), "(the question about the moved slices is answered)");
        on ([&] { second = current(); check (second != first && versions() == count + 1 && ! whole->unsaved(), "the break's editor saved a new version of the slice (" + std::to_string (versions() - count) + " more)"); check (held (*own) == mine && own->unsaved(), "the slice's own editor still holds its edit"); own->bringForward(); });
    };
    moveAndSave (441);
    on ([&] { own->editorWindow().onEvent ({ "save" }); check (question() != nullptr && question()->getName() == "A newer version was saved elsewhere" && current() == second, "Save there: it asks, and the break's version stays the current one"); });
    (void) press ("Cancel");
    on ([&] { check (current() == second && versions() == count + 1 && held (*own) == mine && own->unsaved(), "Cancel: both are as they were"); });
    quitAfter ("Quit with the two open", {}, true, "Save as Newest");
    on ([&]
    {
        check (current() != second && versions() == count + 2 && held (*own) == mine && ! own->unsaved(), "Save as Newest: this edit is the current version");
        const auto kept = [&] (std::int64_t recipe) { return number ("SELECT count(*) FROM virtual_recipe_history WHERE virtual_id = " + std::to_string (slice) + " AND recipe_id = " + std::to_string (recipe)) > 0; };
        check (kept (first) && kept (second) && kept (current()), "the first version, the break's and this one are all in the list of versions");
    });
    pitch (own, -1);
    moveAndSave (441);
    std::int64_t samples = 0;
    on ([&] { samples = live(); });
    quitAfter ("a newer one again, Quit", {}, true, "Save as New Sample");
    on ([&] { check (current() == second && versions() == count + 1 && live() == samples + 1 && held (*own) == mine && ! own->unsaved(), "Save as New Sample: the slice keeps the break's version, this edit is a sample of its own"); });
    closeAll();
}

/** Slice markers: saving them is a step of the main window's Undo. */
void SavedStateSelfTest::Impl::markers()
{
    auto* e = openSample (think);
    if (e == nullptr) return;
    pitch (e, 5);
    std::int64_t id = 0;
    std::string edit, before;
    on ([&] { e->editorWindow().onEvent ({ "slices-detected", 4, 2, "50" }); check (e->document().controller().session().sliceMarkers().size() == 3, "(four equal slices)"); });
    quitAfter ("slice markers that are not saved, Quit", {}, true);
    on ([&] { e->editorWindow().onEvent ({ "save" }); if (e->document().virtualSample()) id = e->document().virtualSample()->id; edit = held (*e); });
    auto count = [&] { return number ("SELECT count(*) FROM virtual_slices WHERE virtual_id = " + std::to_string (id)); };
    on ([&] { check (count() == 4, "(saved with four markers)"); });
    quitAfter ("markers saved, Quit", {}, false);
    quitAfter ("the saved markers undone, Quit at once", [&] { m->undo(); check (count() == 0, "(none in the library)"); before = stored(); }, true);
    pause (1300);
    on ([&] { check (held (*e) == edit && stored() == before, "Cancel keeps the markers in the editor, also a second later"); });
    quitAfter ("and it still asks", {}, true, "Restore slices and quit");       // Review 08: words and actions of its own
    on ([&] { check (held (*e) == edit && count() == 4, "Restore brings them back: " + std::to_string (count())); });
    quitAfter ("saved, Quit", {}, false);
    quitAfter ("undone and redone, Quit at once", [&] { m->undo(); m->redo(); }, false);
    quitAfter ("undone, Quit at once", [&] { m->undo(); before = stored(); }, true, "Quit keeping Undo");
    on ([&] { check (stored() == before && held (*e) == edit, "Quit keeping Undo writes nothing"); });
    // Review 07, 2. Saved again, then undone; a look at the editor before Quit. Nothing of its own is unsaved: it follows the library, back and forth
    on ([&] { e->editorWindow().onEvent ({ "save" }); });
    auto lookAtIt = [&]
    {
        pause (1300);
        bring ([&] { return selftest::Target { &e->editorWindow(), e->editorWindow().pitchBoxBounds (0).toFloat().getCentre() }; });
        on ([&] { w.window->toFront (true); });
        pause (150);
        on ([&] { e->bringForward(); e->refreshSliceLinks(); });
        pause (150);
    };
    auto shown = [&] { return e->document().controller().session().sliceMarkers().size(); };
    on ([&] { check (count() == 4 && ! e->unsaved(), "(saved again)"); m->undo(); });
    lookAtIt();
    on ([&] { check (count() == 0 && shown() == 0, "undone in the main window, then looked at: an editor with nothing unsaved shows the markers as the library has them"); });
    quitAfter ("and Quit", {}, true);           // SV-ENG-047 (owner, 28 December): the slices are gone for good when the app closes
    on ([&] { m->redo(); });
    lookAtIt();
    on ([&] { check (count() == 4 && held (*e) == edit, "Redo brings them back, in the library and in the editor"); });
    quitAfter ("and Quit then", {}, false);
    // with markers of its own that are not saved it keeps them, and says that there are two states
    std::string own;
    on ([&] { e->editorWindow().onEvent ({ "slices-detected", 8, 2, "50" }); own = held (*e); check (shown() == 7 && e->unsaved(), "(eight slices, not saved)"); m->undo(); });
    lookAtIt();
    on ([&] { check (count() == 0 && held (*e) == own && e->unsaved(), "undone in the main window: the editor keeps its own unsaved markers"); });
    on ([&] { check (e->unsavedText().find ("also changed in the main window") != std::string::npos, "and the question says so: " + e->unsavedText()); });
    quitAfter ("and Quit asks", {}, true);
    lookAtIt();
    on ([&] { check (held (*e) == own, "Cancel, and looked at again: they are still there"); });
    quitAfter ("and once more", {}, true, "Save");
    on ([&] { check (held (*e) == own && count() == 8, "Save writes them (" + std::to_string (count()) + ")"); });
    closeAll();
}

/** SV-ENG-047, found by the owner: slices saved, Command-Z in the main window, Command-Q. A hand needs a few tenths of a second between the two, and an
    editor inside the main window follows the library twice a second: it had followed, nothing was unsaved, and the app closed without a word. The
    slices were gone: Redo does not outlive the app. */
void SavedStateSelfTest::Impl::slicesTakenBack()
{
    auto* e = openSample (think);
    if (e == nullptr) return;
    std::int64_t id = 0;
    std::string edit;
    on ([&] { e->editorWindow().onEvent ({ "slices-detected", 4, 2, "50" }); e->editorWindow().onEvent ({ "save" }); if (e->document().virtualSample()) id = e->document().virtualSample()->id; edit = held (*e); });
    auto count = [&] { return number ("SELECT count(*) FROM virtual_slices WHERE virtual_id = " + std::to_string (id)); };
    auto shown = [&] { return e->document().controller().session().sliceMarkers().size(); };
    const juce::KeyPress undo ('z', juce::ModifierKeys::commandModifier, 0), redo ('z', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 0);
    // as a person does it: the keyboard is in the main window's lists; the window is changed when the editor has its own
    auto keys = [&] (juce::KeyPress k)
    {
        on ([&] { w.window->toFront (true); w.main->sidebarView().grabKeyboardFocus(); });
        keyboard ([this]() -> juce::Component* { return w.window.get(); });
        on ([&] { w.main->sidebarView().grabKeyboardFocus(); key (*w.main, k); });
    };
    on ([&] { check (count() == 4 && ! e->unsaved(), "(four slices saved)"); });
    for (const int ms : { 0, 150, 400, 700, 1500 })
    {
        const auto when = "Command-Z in the lists, " + std::to_string (ms) + " ms, Command-Q";
        keys (undo);
        on ([&] { check (count() == 0, "(undone: none in the library)"); });
        pause (ms);
        quitAfter (when, {}, true);
        keys (redo);
        pause (1300);
        on ([&] { check (count() == 4, "(redone)"); });
        quitAfter ("redone, Command-Q", {}, false);
    }
    const juce::String restore = "Restore slices and quit", keep = "Quit keeping Undo";
    keys (undo);
    pause (1300);
    on ([&]
    {
        auto a = quitNow();
        check (asks (a) && aboutUndone(), "after a second it is the question about undone slices");
        const auto* q = dynamic_cast<juce::AlertWindow*> (question());
        check (q != nullptr && q->getDescription().contains ("After quitting SONIC-VAULT, Redo cannot bring them back.") && q->getDescription().contains ("4 slice markers"), "its words: " + (q != nullptr ? q->getDescription().replace ("\n", " / ").toStdString() : std::string()));
    });
    (void) press ("Cancel");
    on ([&] { check (count() == 0 && m->canRedo(), "Cancel changes nothing, and Redo is still there"); });
    quitAfter ("undone, more than a second, Command-Q", {}, true, restore);
    on ([&] { check (count() == 4, "Restore puts the slices back: " + std::to_string (count())); });
    pause (1300);
    on ([&] { check (shown() == 3 && held (*e) == edit && ! e->unsaved(), "and the editor shows them"); });
    quitAfter ("put back, Command-Q", {}, false);
    keys (undo);
    pause (1300);
    std::string before;
    on ([&] { before = stored(); });
    quitAfter ("undone once more, Command-Q", {}, true, keep);
    on ([&] { check (stored() == before && count() == 0, "Quit keeping Undo writes nothing"); });
    // closing the editor: the app goes on, so the words are others
    auto closing = [&] { on ([&] { e->closeButtonPressed(); const auto* q = dynamic_cast<juce::AlertWindow*> (question()); check (aboutUndone() && q != nullptr && q->getDescription().contains ("until you quit SONIC-VAULT"), "the editor's Close asks, in words of its own"); }); };
    closing();
    (void) press ("Cancel");
    on ([&] { check (open().size() == 1 && count() == 0, "Cancel: the editor stays open"); });
    keys (redo);
    pause (1300);
    // two steps back and one forward
    on ([&] { e->editorWindow().onEvent ({ "slices-detected", 8, 2, "50" }); e->editorWindow().onEvent ({ "save" }); check (count() == 8, "(eight slices saved)"); });
    keys (undo);
    pause (1300);
    quitAfter ("back to four of eight, Command-Q", {}, true);
    keys (undo);
    pause (1300);
    keys (redo);
    pause (1300);
    quitAfter ("back to none, then four again, Command-Q", {}, true, restore);
    on ([&] { check (count() == 8, "Restore puts all eight back: " + std::to_string (count())); });
    // markers changed by hand are no Undo: saved with fewer slices, nothing is asked
    pause (1300);
    on ([&] { e->editorWindow().onEvent ({ "slices-detected", 2, 2, "50" }); e->editorWindow().onEvent ({ "save" }); check (count() == 2, "(saved again with two)"); });
    quitAfter ("fewer slices saved by hand, Command-Q", {}, false);
    // an unrelated change undone too: it stays undone, the slices alone come back
    std::string named;
    on ([&] { named = m->database().scalarText ("SELECT name FROM virtual_samples WHERE id = " + std::to_string (id)); });
    virt::NodeId folder;
    on ([&] { check (m->organise ("make a group", [&]() -> Result<void> { virt::NewNode n; n.kind = virt::NodeKind::group; n.name = "Undone group"; auto r = m->organisation().create (n); if (! r) return r.error(); folder = *r; return {}; }), "(an unrelated group made after the slices)"); });
    on ([&] { e->editorWindow().onEvent ({ "slices-detected", 4, 2, "50" }); e->editorWindow().onEvent ({ "save" }); check (count() == 4, "(four slices saved after it)"); });
    auto groups = [&] { return number ("SELECT count(*) FROM collection_nodes WHERE name = 'Undone group'"); };
    keys (undo); keys (undo); keys (undo);
    pause (1300);
    on ([&] { check (count() == 8 && groups() == 0, "(three steps back: eight slices as before, no group)"); });
    keys (redo);
    pause (1300);
    on ([&] { check (count() == 2 && groups() == 0, "(one forward: two)"); });
    quitAfter ("four slices behind an unrelated undone change, Command-Q", {}, true, restore);
    on ([&] { check (count() == 4 && groups() == 0, "the four slices are back, the unrelated group stays undone"); });
    // the editor is closed: the slices are asked about all the same
    pause (1300);
    keys (undo);
    pause (1300);
    closing();
    (void) press ("Close keeping Undo");
    (void) until ([&] { return open().empty(); }, "the editor to close");
    on ([&] { check (count() == 2, "Close keeping Undo leaves them undone"); });
    quitAfter ("no editor open, Command-Q", {}, true, restore);
    on ([&] { check (count() == 4, "restored without an editor"); });
    quitAfter ("a clean Quit with no editor", {}, false);
    closeAll();
}

/** Package B's gate: a slice that a later version of the app has saved with a recipe this one cannot read. Saving the break, or making its slices, leaves that slice as it is.
    Review 10: a Save that would write the damaged link again is refused as a whole; the break's own version is not saved alone. */
void SavedStateSelfTest::Impl::sliceOfLaterVersion()
{
    auto* e = openSample (think);
    if (e == nullptr) return;
    std::int64_t slice = 0, later = 0;
    on ([&]
    {
        e->editorWindow().onEvent ({ "slices-detected", 4, 2, "50" });
        std::size_t made = 0;
        const auto why = e->makeSlicesNow (made);
        check (! why && made == 4, "(four slices made)");
        slice = number ("SELECT max(id) FROM virtual_samples");
        auto& db = m->database();
        db.exec ("INSERT INTO recipes (hash, schema_version, render_version, json, created_at) SELECT randomblob(32), '1.9.0', '9.0.0', replace(replace(json, '\"schema_version\":\"1.0.0\"', '\"schema_version\":\"1.9.0\"'), "
                 "'\"time\":{', '\"time\":{\"of_a_later_version\":1,'), 'now' FROM recipes WHERE id = (SELECT recipe_id FROM virtual_samples WHERE id = " + std::to_string (slice) + ")");
        later = db.lastInsertId();
        const auto put = "UPDATE virtual_samples SET recipe_id = " + std::to_string (later) + " WHERE id = " + std::to_string (slice);
        bool refused = false;
        try { db.exec (put); } catch (const db::Error&) { refused = true; }
        check (refused, "this app's own connection refuses to put such a recipe on a slice");
        db::unguardSliceLinks (db);                                   // as the later version would have left it
        db.exec (put);
        db::guardSliceLinks (db);
        check (! editor::RecipeStore (db).recipe (later), "(its recipe cannot be read here)");
    });
    auto current = [&] { return number ("SELECT recipe_id FROM virtual_samples WHERE id = " + std::to_string (slice)); };
    on ([&] { e->editorWindow().onEvent ({ "save" }); check (question() == nullptr && current() == later, "Save asks nothing about it and leaves it"); });
    pitch (e, 2);
    on ([&] { e->editorWindow().onEvent ({ "save" }); check (question() == nullptr && current() == later && ! e->unsaved(), "Save after an edit of the break: the same"); });
    on ([&] { std::size_t made = 0; (void) e->makeSlicesNow (made); check (current() == later, "Make slices leaves it"); });
    // an edit of the break and a new marker: the markers are refused, so the edit is not saved either
    pitch (e, 1);
    std::string before, mine;
    on ([&]
    {
        auto& s = e->document().controller().session();
        check (s.addSlice (s.slices()[0] + 3000).ok(), "(one more marker in the break)");
        before = stored(); mine = held (*e);
        const auto why = e->saveNow();
        check (why.has_value() && stored() == before && held (*e) == mine && e->unsaved(), "with a new marker nothing at all is saved, and the editor still says so" + (why ? ": " + *why : std::string()));
    });
    quitAfter ("then Quit", {}, true);
    on ([&] { check (stored() == before && held (*e) == mine, "after Cancel all is as it was"); });
    closeAll();
}

/** ADR-0041: a slice fitted to a tempo, in its own editor, saved with the mouse. The question, then a sample of its own; the slice, its marker and its break stay as they are.
    1.1 is off in the app: there the last step is refused, and nothing is written. A build with SV_SCHEMA11_SELFTEST goes to the end. */
void SavedStateSelfTest::Impl::fittedSlice()
{
    auto* whole = openSample (amen);
    if (whole == nullptr) return;
    std::int64_t slice = 0;
    on ([&]
    {
        whole->editorWindow().onEvent ({ "slices-detected", 4, 2, "50" });
        std::size_t made = 0;
        const auto why = whole->makeSlicesNow (made);
        check (! why && made > 0, "(slices made)" + (why ? ": " + *why : std::string()));
        slice = number ("SELECT coalesce(max(slice_virtual_id), 0) FROM virtual_slices");
        w.openEdited (whole->sampleId(), slice);
    });
    if (slice == 0 || ! until ([&] { return open().size() == 2; }, "the slice's own editor")) return;
    EditorHost* own = nullptr;
    std::string before, fit;
    const auto rows = [&] { return m->database().scalarText ("SELECT group_concat(id || ':' || recipe_id) FROM (SELECT id, recipe_id FROM virtual_samples WHERE id <= " + std::to_string (slice) + " ORDER BY id)")
                                   + m->database().scalarText ("SELECT group_concat(virtual_id || ':' || start_frame || ':' || coalesce(slice_virtual_id, 0)) FROM virtual_slices"); };
    std::string rowsBefore;
    const auto fitIt = [&] (double bpm)
    {
        auto r = own->document().controller().recipe();
        const auto a = r.region.startFrame, b = r.region.endFrame;
        recipe::setSlices (r, { a, (a + b) / 2 }, 170, bpm);
        const auto done = own->document().controller().openRecipe (r, "Fit to tempo");
        check (done.kind != editor::Applied::Kind::refused, "(the slice is fitted to " + std::to_string ((int) bpm) + " BPM)");
        fit = hash (*own); before = stored(); rowsBefore = rows();
    };
    const auto save = [&] { bring ([&] { return selftest::Target { own->editorWindow().button ("Save") }; }); on ([&] { click (*own->editorWindow().button ("Save")); }); };
    pause (200);
    on ([&] { own = open().back(); own->bringForward(); fitIt (140); });
    save();
    (void) until ([&] { return question() != nullptr; }, "the question");
    on ([&] { check (question() != nullptr && question()->getName() == "Save as a new sample?" && question()->getDescription().contains ("break to tempo by slices"), "Save asks: Save as a new sample?"); });
    check (press ("Cancel"), "(Cancel)");
    on ([&] { check (stored() == before && own->unsaved() && hash (*own) == fit, "Cancel writes nothing; the edit is still there"); });
    save();
    (void) until ([&] { return question() != nullptr; }, "the question again");
    check (press ("Save as New Sample"), "(Save as New Sample)");
    if (! m->schema11())
    {
        (void) until ([&] { return question() != nullptr; }, "the refusal");
        on ([&]
        {
            check (question() != nullptr && question()->getName() == "Could not save" && stored() == before && own->unsaved(), "1.1 is off in this app: it is refused with a reason and nothing is written");
            check (number ("SELECT count(*) FROM recipes WHERE schema_version = '1.1.0'") == 0, "no recipe of schema 1.1 is in the library");
        });
        closeAll();
        return;
    }
    on ([&]
    {
        const auto fresh = number ("SELECT max(id) FROM virtual_samples");
        check (question() == nullptr && fresh > slice && liveWith (fit) == 1 && ! own->unsaved() && own->document().virtualSample()->id == fresh, "the fitted slice is a sample of its own, and the editor goes on with it");
        check (rows() == rowsBefore, "no other sample's edit and no marker or link changed");
        check (number ("SELECT count(*) FROM virtual_slices WHERE slice_virtual_id = " + std::to_string (fresh)) == 0, "no marker points to it");
        fitIt (150);
    });
    save();
    on ([&] { check (question() == nullptr && ! own->unsaved() && liveWith (fit) == 1, "its next Save asks nothing: another version of the new sample"); });
    quitAfter ("then Quit", {}, false);
    closeAll();
}

/** SV-ENG-049: three editors of the same size, one over the other. Another one comes in front between the look and the press: the press reaches nothing, and the app must neither
    write, nor take the wrong editor, nor think it saved. Then each save by the mouse: the right recipe, the right place, nothing else. */
void SavedStateSelfTest::Impl::manyEditors()
{
    std::vector<EditorHost*> e;
    for (const char* f : { amen, think }) if (auto* x = openSample (f)) e.push_back (x);
    if (e.size() == 2) { pitch (e[0], 5); if (auto* x = another (e[0])) e.push_back (x); }
    if (e.size() != 3) { check (false, "(three editors)"); closeAll(); return; }
    pitch (e[1], 6);
    pitch (e[2], 7);
    auto save = [&] (EditorHost* x) -> juce::Component& { return x->editorWindow().saveAndAdd().saveButton(); };
    for (std::size_t i = 0; i < 3; ++i)
    {
        auto* mine = e[i];
        auto* other = e[(i + 1) % 3];
        const auto name = "editor " + std::to_string (i + 1);
        std::string before, recipe, others;
        on ([&] { mine->bringForward(); mine->choosePlace (node ("Breaks")); mine->editorWindow().saveAndAdd().setName ("Many " + std::to_string (i + 1)); });
        bring ([&] { return selftest::Target { &save (mine) }; });
        on ([&]
        {
            before = stored(); recipe = hash (*mine); others = held (*other);
            other->toFront (true);
        });
        selftest::systemHasSpoken ([this] (std::function<void()> f) { on (std::move (f)); }, stopping);      // macOS does it later (run 286)
        on ([&]
        {
            check (! selftest::placeOn (save (mine)).has_value(), name + ": (another editor lies over it)");
            meant = true; click (save (mine)); meant = false;
            check (stored() == before && mine->unsaved() && other->unsaved() == (i < 2) && held (*other) == others && question() == nullptr, name + ": a press meant for it while another lies over it: nothing written, nothing taken for saved");
        });
        quitAfter (name + ": not saved, Quit", {}, true);
        on ([&] { check (stored() == before && open().size() == 3 && mine->unsaved(), name + ": after Cancel nothing is written or closed"); });
        // the window opened last is moved a little, as a late message of the system does: it must not come in front
        on ([&] { mine->bringForward(); });
        on ([&] { auto b = e[2]->getBounds(); e[2]->setBounds (b.translated (0, 3)); });
        pause (200);
        on ([&]
        {
            const bool front = mine == e[2] || selftest::placeOn (save (mine)).has_value();
            if (! front) std::printf ("%s", order->text().c_str());
            check (front, name + ": a moved window behind it stays behind it");
        });
        on ([&] { auto b = e[2]->getBounds(); e[2]->setBounds (b.translated (0, -3)); });
        pause (200);
        bring ([&] { return selftest::Target { &save (mine) }; });
        std::int64_t samples = 0, places = 0, last = 0;
        on ([&] { samples = all(); places = items(); last = number ("SELECT max(id) FROM virtual_samples"); click (save (mine)); });
        on ([&]
        {
            const auto made = number ("SELECT max(id) FROM virtual_samples");
            check (all() == samples + 1 && made > last && items() == places + 1 && ! mine->unsaved(), name + ": Save & Add saves one edited sample and one place");
            check (number ("SELECT count(*) FROM virtual_samples v JOIN recipes r ON r.id = v.recipe_id WHERE v.id = " + std::to_string (made) + " AND lower(hex(r.hash)) = '" + recipe + "'") == 1
                       && number ("SELECT count(*) FROM collection_items WHERE virtual_id = " + std::to_string (made) + " AND node_id = " + std::to_string (node ("Breaks"))) == 1
                       && number ("SELECT count(*) FROM collection_items WHERE virtual_id = " + std::to_string (made)) == 1, name + ": with its own recipe, in the place chosen for it, and nowhere else");
            check (stored().size() > before.size() && held (*other) == others && other->unsaved() == (i < 2), name + ": the other editor is as it was");
        });
    }
    std::string before;
    on ([&] { before = stored(); });
    quitAfter ("all three saved, Quit", {}, false);
    pitch (e[1], 1);
    quitAfter ("one of three edited again, Quit", {}, true, "Don't Save");
    on ([&] { check (stored() == before, "Don't Save and a clean Quit write nothing"); });
    closeAll();
}

/** Review 09, section 2: slices undone, and meanwhile the original on disk is another sound, or gone. The slices are restored or refused; the file is only looked at. */
void SavedStateSelfTest::Impl::changedSource (const fs::path& file)
{
    const auto original = bytesOf (file);
    for (const bool gone : { false, true })
    {
        const std::string what = gone ? "gone" : "changed";
        auto* e = openSample (think);
        if (e == nullptr) return;
        std::string saved, undone, other;
        on ([&] { e->editorWindow().onEvent ({ "slices-detected", 4, 2, "50" }); e->editorWindow().onEvent ({ "save" }); saved = stored(); m->undo(); undone = stored(); check (undone != saved, "(four slices saved, and undone)"); });
        pause (1300);
        if (gone) { std::error_code ec; fs::remove (file, ec); }
        else writeSound (file, 311);
        other = bytesOf (file);
        on ([&] { m->rescan (false); });
        (void) until ([&] { return ! m->scanRunning() && ! m->countsBusy(); }, "the library after the scan", 60000);
        on ([&] { check (stored() == undone, "original " + what + ": the scan alone changes no edited sample, slice or folder"); });
        quitAfter ("original " + what + ", Command-Q", {}, true);
        on ([&] { check (stored() == undone, "original " + what + ": Cancel writes nothing"); });
        // somebody else saved slices meanwhile: refused, and nothing written over them
        std::int64_t id = 0;
        std::string theirs;
        on ([&]
        {
            id = e->document().virtualSample() ? e->document().virtualSample()->id : 0;
            m->database().exec ("INSERT INTO virtual_slices (virtual_id, seq, start_frame, detector, created_at) VALUES (" + std::to_string (id) + ", 0, 777, 'user', 'now')");
            theirs = stored();
            const auto why = m->restoreUndoneSlices();
            check (why && stored() == theirs, "original " + what + ": slices saved elsewhere meanwhile: refused, nothing written (" + why.value_or ("NOT refused") + ")");
            m->database().exec ("DELETE FROM virtual_slices WHERE virtual_id = " + std::to_string (id) + " AND start_frame = 777");
            check (stored() == undone, "(theirs taken away again)");
        });
        quitAfter ("original " + what + ", Command-Q", {}, true, "Restore slices and quit");
        on ([&] { check (stored() == saved, "original " + what + ": exactly the slices are back, and nothing else is written"); });
        check (bytesOf (file) == other && fs::exists (file) == ! gone, "original " + what + ": the file is as it was found");
        quitAfter ("a clean Quit after it", {}, false);
        on ([&] { m->undo(); });
        pause (1300);
        quitAfter ("undone, seen by the editor, redone, Quit at once", [&] { m->redo(); }, false);
        on ([&] { check (stored() == saved, "original " + what + ": nothing written by that"); });
        closeAll();
        { std::ofstream (file, std::ios::binary) << original; }
        on ([&] { m->rescan (false); });
        (void) until ([&] { return ! m->scanRunning() && ! m->countsBusy(); }, "the library after the scan", 60000);
    }
}

/** Why SV-ENG-047 matters: Redo does not outlive the app. What was restored does, and what was left undone stays undone. */
void SavedStateSelfTest::Impl::restart()
{
    auto* e = openSample (think);
    if (e == nullptr) return;
    std::int64_t id = 0;
    on ([&] { e->editorWindow().onEvent ({ "slices-detected", 4, 2, "50" }); e->editorWindow().onEvent ({ "save" }); if (e->document().virtualSample()) id = e->document().virtualSample()->id; });
    auto count = [&] { return number ("SELECT count(*) FROM virtual_slices WHERE virtual_id = " + std::to_string (id)); };
    auto again = [&]
    {
        closeAll();
        on ([&] { stop(); start(); });
        keyboard ([this]() -> juce::Component* { return w.window.get(); });
        (void) until ([&] { return ! m->scanRunning() && ! m->countsBusy(); }, "the library after a restart", 60000);
    };
    on ([&] { check (count() == 4, "(four slices saved)"); m->undo(); });
    pause (1300);
    quitAfter ("undone, Command-Q", {}, true, "Restore slices and quit");
    again();
    on ([&] { check (count() == 4, "restored at Quit: there after a restart"); });
    quitAfter ("after the restart, Command-Q", {}, false);
    if ((e = openSample (think)) == nullptr) return;
    on ([&] { e->editorWindow().onEvent ({ "slices-detected", 4, 2, "50" }); e->editorWindow().onEvent ({ "save" }); if (e->document().virtualSample()) id = e->document().virtualSample()->id; check (count() == 4, "(four more)"); m->undo(); });
    pause (1300);
    quitAfter ("undone, Command-Q", {}, true, "Quit keeping Undo");
    again();
    on ([&] { check (count() == 0 && ! m->canRedo(), "left undone at Quit: still undone after a restart, and Redo is not offered"); });
    quitAfter ("nothing of this session is undone, Command-Q", {}, false);
}

/** What cannot be read is not taken for saved. */
void SavedStateSelfTest::Impl::unreadable()
{
    auto* e = openSample (think);
    if (e == nullptr) return;
    pitch (e, 6);
    on ([&] { e->editorWindow().onEvent ({ "save" }); });
    Answer answer;
    on ([&]
    {
        sqlite3_set_authorizer (m->database().handle(), noEditedSamples, nullptr);
        answer = quitNow();
        sqlite3_set_authorizer (m->database().handle(), nullptr, nullptr);
        check (asks (answer), "the library cannot be read, Quit: it asks");
    });
    (void) press ("Cancel");
    quitAfter ("it can be read again, Quit", {}, false);
    closeAll();
}

/** R06-01: Space plays and stops the edit; whatever uses it itself keeps it. */
void SavedStateSelfTest::Impl::spaceBar (bool docked)
{
    auto* e = openSample (amen);
    if (e == nullptr) return;
    pitch (e, 2);
    auto& ew = e->editorWindow();
    auto top = [&ew]() -> juce::Component* { return ew.getTopLevelComponent(); };
    // as a real key: when it is not held, letting it go is an event too
    auto pressSpace = [&] (juce::Component& in) { on ([&] { key (in, space()); if (! ew.keyIsDown (juce::KeyPress::spaceKey)) if (auto* peer = in.getTopLevelComponent()->getPeer()) peer->handleKeyUpOrDown (false); }); };
    auto plays = [&] { return e->transportPlaying(); };
    keyboard (top);
    on ([&] { ew.grabKeyboardFocus(); m->setLoop (true); });
    pressSpace (ew);
    (void) until (plays, "Space to play the edit");
    on ([&] { check (plays() && ! e->transportPlaysOriginal(), "Space plays the edit"); });
    pause (100);
    pressSpace (ew);
    pause (200);
    on ([&] { check (! plays() && ! m->playing(), "Space again stops it"); });
    // held down: the system sends the key again and again
    on ([&] { ew.keyIsDown = [] (int code) { return code == juce::KeyPress::spaceKey; }; });
    pressSpace (ew);
    (void) until (plays, "it to play");
    for (int i = 0; i < 7; ++i) { pressSpace (ew); pause (40); }
    on ([&] { check (plays(), "held down it plays on: the repeated key does nothing"); ew.keyIsDown = [] (int code) { return juce::KeyPress::isKeyCurrentlyDown (code); }; });
    pause (100);
    pressSpace (ew);
    pause (200);
    on ([&] { check (! m->playing(), "let go and pressed again it stops"); });
    // SV-ENG-042: two quick presses while the app is busy. They come one after the other, with no timer in between
    auto release = [&] { ew.keyIsDown = [] (int) { return false; }; if (auto* peer = ew.getPeer()) peer->handleKeyUpOrDown (false); };
    auto down = [&] { ew.keyIsDown = [] (int code) { return code == juce::KeyPress::spaceKey; }; };
    on ([&] { ew.grabKeyboardFocus(); down(); key (ew, space()); key (ew, space()); release(); down(); key (ew, space()); key (ew, space()); release(); });
    pause (600);
    on ([&] { check (! plays() && ! m->playing(), "two quick presses, each held for a moment, in one breath: play and stop"); });
    on ([&] { for (int i = 0; i < 3; ++i) { down(); key (ew, space()); release(); } });
    (void) until (plays, "three quick presses to play");
    on ([&] { check (plays(), "three quick presses: it plays"); down(); key (ew, space()); release(); ew.keyIsDown = [] (int code) { return juce::KeyPress::isKeyCurrentlyDown (code); }; });
    pause (300);
    on ([&] { check (! m->playing(), "and one more stops it"); });
    // a button of the editor clicked last
    bring ([&] { return selftest::Target { &ew.saveAndAdd().placeField() }; });
    on ([&] { click (ew.saveAndAdd().placeField()); check (ew.placePicker().isVisible() && ew.placePicker().searchField().hasKeyboardFocus (true), "(the list of places is open, the keyboard in its search field)"); });
    pressSpace (ew);
    pause (200);
    on ([&] { check (! m->playing() && ew.placePicker().searchField().getText() == " ", "in the search field of the list of places Space is typed, and nothing plays"); ew.placePicker().dismiss(); });
    pause (100);
    bring ([&] { return selftest::Target { &ew.saveAndAdd().nameEditor() }; });
    on ([&] { auto& t = ew.saveAndAdd().nameEditor(); click (t); t.setText ("Up", false); t.moveCaretToEnd(); });
    pressSpace (ew);
    pause (200);
    on ([&] { check (! m->playing() && ew.saveAndAdd().nameEditor().getText() == "Up ", "in the name field Space is typed, and nothing plays"); });
    // the way back: the editor clicked
    bring ([&] { return selftest::Target { &ew, ew.pitchBoxBounds (0).toFloat().getCentre() }; });
    on ([&] { click (ew, ew.pitchBoxBounds (0).toFloat().getCentre()); });
    pressSpace (ew);
    (void) until (plays, "Space after a click in the editor");
    // a question over the editor
    on ([&] { e->editorWindow().onEvent ({ "save-as" }); });
    if (until ([&] { return question() != nullptr; }, "the Save As question"))
    {
        on ([&] { key (*question(), space()); key (ew, space()); });
        pause (200);
        on ([&] { check (plays() && question() != nullptr, "with a question open, Space neither stops the sound nor answers the question"); });
        (void) press ("Cancel");
    }
    pause (150);
    on ([&] { ew.grabKeyboardFocus(); });
    pressSpace (ew);
    pause (200);
    on ([&] { check (! m->playing(), "the question answered: Space stops it"); });
    // every sound is ended and Play is pressed in the same moment, before the button has gone off: that is Play, not Stop
    for (const bool withSpace : { false, true })
    {
        on ([&] { if (! plays()) ew.transportView().onPlay (true); });
        (void) until ([&] { return plays() && ew.transportView().isPlaying(); }, "it to play");
        pause (100);
        bring ([&] { return selftest::Target { &ew.transportView(), juce::Point<float> (23.f, 21.f) }; });
        on ([&] { e->enter(); if (withSpace) { ew.grabKeyboardFocus(); key (ew, space()); } else click (ew.transportView(), { 23.f, 21.f }); });
        pause (900);
        on ([&] { check (plays(), std::string (withSpace ? "Space" : "a click on Play") + " in the moment in which every sound was ended plays"); });
    }
    on ([&] { e->stopPlaying(); });
    pause (150);
    if (docked)
    {
        on ([&] { w.main->sidebarView().grabKeyboardFocus(); key (*w.main, space()); });
        (void) until (plays, "Space from the folder lists to play the docked editor");
        on ([&] { check (! e->transportPlaysOriginal(), "with the keyboard in the folder lists Space plays the docked editor"); ew.keyIsDown = [] (int code) { return code == juce::KeyPress::spaceKey; }; });
        pause (100);
        on ([&] { key (*w.main, space()); });
        for (int i = 0; i < 5; ++i) { pause (40); on ([&] { key (*w.main, space()); }); }
        on ([&] { check (! m->playing(), "held down there, it stops once and does not start again"); });
        // SV-ENG-044: the window's own frame has the keyboard, as after a slow change of windows
        on ([&] { release(); w.window->grabKeyboardFocus(); check (w.window->hasKeyboardFocus (false), "(the main window's frame has the keyboard)"); down(); key (*w.main, space()); release(); });
        (void) until (plays, "Space with the keyboard at the window's frame to play the docked editor");
        on ([&] { check (plays(), "with the keyboard at the window's frame Space plays the docked editor"); down(); key (*w.main, space()); release(); });
        pause (300);
        on ([&] { check (! m->playing(), "and Space again stops it"); });
        // SV-ENG-042 from the folder lists: the main window tells the editor that the key was let go
        on ([&] { release(); w.main->sidebarView().grabKeyboardFocus(); });
        pause (300);
        on ([&] { for (int i = 0; i < 3; ++i) { down(); key (*w.main, space()); release(); } });
        (void) until (plays, "three quick presses in the folder lists to play");
        on ([&] { check (plays(), "three quick presses with the keyboard in the folder lists: the editor plays"); down(); key (*w.main, space()); release(); ew.keyIsDown = [] (int code) { return juce::KeyPress::isKeyCurrentlyDown (code); }; });
        pause (300);
        on ([&] { check (! m->playing(), "and one more stops it"); });
    }
    else
    {
        keyboard ([this]() -> juce::Component* { return w.window.get(); });
        on ([&] { const AppModel::ListScope here (*m, ListId::library); m->select (rowOf (think), false); w.main->browser().grabKeyboardFocus(); key (*w.main, space()); });
        (void) until ([&] { return m->playing(); }, "Space in the list");
        on ([&] { check (! e->transportPlaying(), "in the main window Space still plays the list's sample, not the editor in the other window"); m->stop(); });
    }
    on ([&] { m->setLoop (false); });
    closeAll();
}

/** R06-02: the open editors in the Window menu. */
void SavedStateSelfTest::Impl::windowMenu()
{
    struct Entry { std::string text; int id; bool on, tick; };
    auto* bar = dynamic_cast<juce::MenuBarModel*> (w.window.get());
    int at = -1;
    auto menu = [&]
    {
        std::vector<Entry> v;
        at = bar->getMenuBarNames().indexOf ("Window");
        if (at < 0) return v;
        auto shown = bar->getMenuForIndex (at, "Window");                      // the iterator keeps a reference
        for (juce::PopupMenu::MenuItemIterator it (shown); it.next();) v.push_back ({ it.getItem().text.toStdString(), it.getItem().itemID, it.getItem().isEnabled, it.getItem().isTicked });
        return v;
    };
    auto said = [&] { std::string t; for (const auto& i : menu()) t += "[" + i.text + (i.tick ? ", ticked" : "") + "]"; return t; };
    const std::string edited = " \u2014 Edited";
    on ([&] { const auto v = menu(); check (at >= 0 && v.size() == 1 && ! v[0].on, "the Window menu with no editor open says so: " + said()); });
    if (at < 0) return;
    auto* a = openSample (amen);
    if (a == nullptr) return;
    pitch (a, 1);
    auto* b = another (a);
    if (b == nullptr) return;
    on ([&]
    {
        const auto v = menu();
        check (v.size() == 2 && v[0].text == "Amen_170" + edited && v[1].text == "Amen_170 (2)" && v[1].tick && ! v[0].tick, "it names both editors, tells them apart, marks what is not saved and ticks the one used last: " + said());
    });
    pitch (b, 4);
    // the first asked for while the second plays
    std::string mine, theirs;
    std::size_t depth = 0;
    on ([&] { mine = held (*a); theirs = held (*b); depth = a->document().controller().session().undoDepth(); b->editorWindow().transportView().onPlay (true); });
    (void) until ([&] { return b->transportPlaying(); }, "the second editor to play");
    on ([&] { const auto v = menu(); if (! v.empty()) bar->menuItemSelected (v[0].id, at); });
    (void) until ([&] { auto* p = a->editorWindow().getPeer(); return p != nullptr && p->isFocused() && selftest::placeOn (a->editorWindow()).has_value(); }, "the first editor in front, with the keyboard");
    pause (200);                                                 // the engine stops at its next block
    on ([&]
    {
        check (! m->playing(), "choosing an editor brings it forward, and the other one's sound ends");
        check (held (*a) == mine && held (*b) == theirs && a->unsaved() && b->unsaved() && a->document().controller().session().undoDepth() == depth && open().size() == 2, "both keep their edits and their steps to undo");
        check (menu()[0].tick, "the one chosen is ticked: " + said());
    });
    // named, renamed, and saved
    on ([&]
    {
        check (! a->saveAsNow ("Amen up", false), "(saved as Amen up)");
        check (menu()[0].text == "Amen up", "saved under a name: " + said());
        virt::VirtualSampleEdit x; x.name = "Amen higher";
        check (m->organise ("x", [&] { return virt::editVirtualSample (m->organisation(), {}, a->document().virtualSample()->id, x); }), "(renamed in the main window)");
    });
    (void) until ([&] { return menu()[0].text == "Amen higher"; }, "the new name in the Window menu", 3000);
    on ([&] { check (a->getName().contains ("Amen higher") && ! a->unsaved(), "renamed in the main window: the menu and the editor's title follow, and nothing is unsaved: " + said() + " " + a->getName().toStdString()); });
    // chosen from a menu that is older than the editors
    int old = 0;
    on ([&] { old = menu()[0].id; a->giveUpDock(); a->onClosed (a); });
    (void) until ([&] { return open().size() == 1; }, "the first editor to close");
    on ([&]
    {
        bar->menuItemSelected (old, at);
        check (open().size() == 1 && held (*b) == theirs, "an editor closed meanwhile: choosing it does nothing");
        const auto v = menu();
        check (v.size() == 1 && v[0].text == "Amen_170" + edited, "the menu names the one that is left: " + said());
    });
    closeAll();
    on ([&] { check (menu().size() == 1 && ! menu()[0].on, "all closed: " + said()); });
}

/** Review 06, finding 5: a question's field keeps the keyboard only while it is the one in front, and never takes it back from where the person put it. */
void SavedStateSelfTest::Impl::questions()
{
    keyboard ([this]() -> juce::Component* { return w.window.get(); });
    int cancelled = 0;
    juce::String confirmed;
    auto ask = [&] (const char* title)
    {
        OrgDialog::Setup s;
        s.title = title; s.message = "A name for it."; s.confirm = "Create"; s.textField = true; s.text = "Fills and rolls";
        s.onCancel = [&] { ++cancelled; };
        s.onConfirm = [&] (const juce::String& t) { confirmed = t; };
        return juce::Component::SafePointer<OrgDialog> (OrgDialog::show (*w.main, std::move (s)));
    };
    auto field = [] (OrgDialog* d) { for (auto* c : d->getChildren()) if (auto* t = dynamic_cast<juce::TextEditor*> (c)) return t; return (juce::TextEditor*) nullptr; };
    auto has = [] { return juce::Component::getCurrentlyFocusedComponent(); };
    auto who = [&] { auto* c = has(); return c == nullptr ? std::string ("nothing") : std::string (typeid (*c).name()) + " " + c->getName().toStdString(); };
    juce::Component::SafePointer<OrgDialog> d;
    const juce::KeyPress tab (juce::KeyPress::tabKey), back (juce::KeyPress::tabKey, juce::ModifierKeys::shiftModifier, 0);
    on ([&] { d = ask ("New folder"); });
    pause (150);
    on ([&] { check (field (d)->hasKeyboardFocus (true), "a question opens with the keyboard in its field"); field (d)->setHighlightedRegion ({ 2, 7 }); w.window->grabKeyboardFocus(); });
    pause (200);
    on ([&] { check (field (d)->hasKeyboardFocus (true) && field (d)->getHighlightedRegion() == juce::Range<int> (2, 7), "the window told late that it is in front: the field has it again, with the same text selected"); });
    // Tab and Shift-Tab, as often as one likes: never out of the question, never back by itself
    std::string went;
    bool inside = true, moved = false;
    for (int i = 0; i < 7; ++i)
    {
        on ([&] { key (*w.main, i < 4 ? tab : back); });
        pause (150);
        on ([&] { auto* c = has(); inside = inside && c != nullptr && d->isParentOf (c); moved = moved || (c != nullptr && dynamic_cast<juce::Button*> (c) != nullptr); went += (i ? ", " : "") + who(); });
    }
    on ([&] { check (inside && moved, "Tab and Shift-Tab go through the field and the two buttons and stay in the question: " + went); });
    // on a button, and left there
    on ([&] { field (d)->grabKeyboardFocus(); field (d)->setCaretPosition (5); key (*w.main, tab); });
    pause (400);
    on ([&] { auto* b = dynamic_cast<juce::Button*> (has()); check (b != nullptr && d->isParentOf (b), "Tab from the field: the keyboard stays on the button, the field does not take it back: " + who()); picture (*w.main, "question-tab.png"); });
    on ([&] { key (*w.main, juce::KeyPress (juce::KeyPress::escapeKey)); });
    (void) until ([&] { return d == nullptr; }, "Escape from a button to close it");
    check (cancelled == 1 && confirmed.isEmpty(), "Escape from a button cancels, once");
    // a second question over the first
    juce::Component::SafePointer<OrgDialog> second;
    on ([&] { d = ask ("First"); });
    pause (150);
    on ([&] { second = ask ("Second"); });
    pause (200);
    on ([&] { check (field (second)->hasKeyboardFocus (true), "a second question over it has the keyboard"); w.window->grabKeyboardFocus(); });
    pause (250);
    on ([&] { check (field (second)->hasKeyboardFocus (true) && ! field (d)->hasKeyboardFocus (true), "told late again: it is the second's, not the first's: " + who()); });
    on ([&] { field (d)->grabKeyboardFocus(); w.window->grabKeyboardFocus(); });     // whatever gave it to the one behind
    pause (250);
    on ([&] { check (! field (d)->hasKeyboardFocus (true), "the one behind never takes it from the window: " + who()); });
    on ([&] { second->close(); d->close(); });
    (void) until ([&] { return d == nullptr && second == nullptr; }, "both to close");
    // a question of the system's kind over it
    on ([&] { d = ask ("Under an alert"); });
    pause (150);
    on ([&] { auto* a = new juce::AlertWindow ("Another question", "It is in front.", juce::MessageBoxIconType::QuestionIcon, w.main); a->addButton ("OK", 0); a->enterModalState (true, nullptr, true); });
    pause (200);
    on ([&] { w.window->grabKeyboardFocus(); });
    pause (250);
    on ([&] { check (question() != nullptr && ! field (d)->hasKeyboardFocus (true), "under another question the field leaves the keyboard alone: " + who()); });
    (void) press ("OK");
    keyboard ([this]() -> juce::Component* { return w.window.get(); });
    // SV-ENG-046: on a Mac the other question's window may come up without the keyboard. The field below had it still, and macOS gives typed text
    // to the field that has the keyboard, whatever lies over it
    (void) until ([&] { return field (d)->hasKeyboardFocus (true); }, "the field to have the keyboard again", 3000);
    // inside the same window, so that it is the same on every system: a window of its own takes the keyboard under Xvfb
    auto over = std::make_shared<juce::Component>();
    on ([&] { over->setBounds (0, 0, 40, 40); w.main->addAndMakeVisible (*over); over->enterModalState (false); check (field (d)->hasKeyboardFocus (true), "(the field still has the keyboard in that moment)");
        // at once, before any timer: typed text does not reach it, by the way macOS takes nor by a key
        const auto was = field (d)->getText();
        check (w.window->getPeer()->findCurrentTextInputTarget() == nullptr, "covered, the field is no place for typed text, at once");
        field (d)->insertTextAtCaret ("leak");
        key (*w.main, juce::KeyPress ('x', juce::ModifierKeys(), 'x'));
        check (field (d)->getText() == was, "text typed at once does not reach the covered field: \"" + field (d)->getText().toStdString() + "\""); });
    pause (400);
    on ([&] { check (over->isCurrentlyModal (false) && ! field (d)->hasKeyboardFocus (true), "under a question that did not take the keyboard the field gives it up: " + who()); });
    on ([&] { over->exitModalState (0); w.main->removeChildComponent (over.get()); });
    (void) until ([&] { return field (d)->hasKeyboardFocus (true); }, "the field to have it again when that is answered", 3000);
    keyboard ([this]() -> juce::Component* { return w.window.get(); });
    pause (200);
    // Return confirms what was typed
    on ([&] { field (d)->grabKeyboardFocus(); field (d)->setCaretPosition (5); key (*w.main, space()); key (*w.main, juce::KeyPress (juce::KeyPress::returnKey)); });
    (void) until ([&] { return d == nullptr; }, "Return to close it");
    check (confirmed == "Fills  and rolls" && cancelled == 1, "Space is typed in the field, Return takes the text: \"" + confirmed.toStdString() + "\"");
}

/** Remove Library, once the person has confirmed it (Panels.cpp calls this): an edit of one of its samples could not be saved afterwards. */
void SavedStateSelfTest::Impl::libraryGoes()
{
    auto* e = openSample (amen);
    if (e == nullptr) return;
    const auto answer = std::make_shared<int> (-1);
    std::int64_t library = 0;
    std::string edit;
    auto leave = [&] (std::int64_t which) { *answer = -1; m->beforeLibraryGoes (which, [answer] (bool go) { *answer = go ? 1 : 0; }); };
    on ([&] { library = number ("SELECT library_id FROM sample_files WHERE id = " + std::to_string (e->sampleId())); leave (library); check (*answer == 1 && question() == nullptr, "its library is to be removed, nothing edited: no question"); });
    pitch (e, 3);
    on ([&] { edit = held (*e); leave (library + 1); check (*answer == 1 && question() == nullptr, "another library is to be removed: no question"); });
    on ([&] { leave (library); check (*answer == -1 && question() != nullptr, "its library is to be removed, the edit not saved: it asks"); });
    (void) press ("Cancel");
    (void) until ([&] { return *answer != -1; }, "the answer");
    on ([&] { check (*answer == 0 && isOpen (e) && held (*e) == edit, "Cancel: the library is not removed, and the edit stays"); });
    closeAll();
}

void SavedStateSelfTest::Impl::steps()
{
    const fs::path lib = out / "library";
    std::map<std::string, std::string> before;
    bool docks = false;
    on ([&]
    {
        std::error_code ec;
        for (const char* d : { "library", "data" }) fs::remove_all (out / d, ec);
        fs::create_directories (out / "data");
        writeSound (lib / "Breaks" / amen, 220); writeSound (lib / "Breaks" / think, 330);
        for (const char* f : { amen, think }) before[f] = bytesOf (lib / "Breaks" / f);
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
            auto& org = m->organisation();
            return org.batch ("a folder", [&]() -> Result<void>
            {
                virt::NewNode g; g.kind = virt::NodeKind::group; g.name = "Next Track";
                auto divider = org.create (g);
                if (! divider) return divider.error();
                virt::NewNode f; f.kind = virt::NodeKind::folder; f.name = "Breaks"; f.parent = *divider;
                if (auto r = org.create (f); ! r) return r.error();
                return {};
            });
        }), "(Next Track > Breaks)");
        m->rebuildTree();
    });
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
        undoAndQuit();
        for (const auto way : { Way::quit, Way::close, Way::undoButton, Way::version }) sameStepAgain (way);
        several();
        deleted();
        otherVersion();
        twoEditors();
        markers();
        slicesTakenBack();
        unreadable();
        libraryGoes();
        spaceBar (docked);
        windowMenu();
    }
    where = "questions: ";
    questions();
    where = "a later version: ";
    sliceOfLaterVersion();
    where = "a fitted slice: ";
    fittedSlice();
    where = "many editors: ";
    manyEditors();
    where = "restart: ";
    restart();
    where = "changed source: ";
    changedSource (lib / "Breaks" / think);
    where.clear();
    on ([&] { check (lost == 0, "every press of this test reached what it was meant for" + (lost > 0 ? ": " + std::to_string (lost) + " did not" : std::string())); });
    on ([&] { check (m->database().checkIntegrity (false).ok, "the library is whole"); });
    on ([&] { stop(); for (const auto& [f, b] : before) check (bytesOf (lib / "Breaks" / f) == b, "the original is unchanged, byte for byte: " + f + ", " + xxh3_128 (b.data(), b.size()).hex()); });
}

SavedStateSelfTest::SavedStateSelfTest (fs::path out, MakeWindow make, std::function<void (int)> done) : impl (std::make_unique<Impl>())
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

SavedStateSelfTest::~SavedStateSelfTest()
{
    impl->stopping = true;
    if (impl->worker.joinable()) impl->worker.join();
    impl->stop();
}

} // namespace sv::gui
