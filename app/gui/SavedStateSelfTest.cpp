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
    juce::int64 clock = 0;
    std::string where;
    using Answer = std::shared_ptr<int>;                         // -1: none yet; 0: stay; 1: quit

    // ---- the worker's side, as in SaveAndAddSelfTest -----------------------------------------------------------------------
    void on (std::function<void()> f)
    {
        if (stopping) return;
        auto ready = std::make_shared<juce::WaitableEvent>();
        juce::MessageManager::callAsync ([this, f = std::move (f), ready] { { const selftest::OneStep one (stepRunning); if (one.alone()) f(); else check (false, one.fault); } ready->signal(); });
        while (! ready->wait (50)) if (stopping) return;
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
        const bool goes = mouse.goes (*top, top->getLocalPoint (&c, p), juce::ModifierKeys (mods).isAnyMouseButtonDown());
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
        EditorHost::confirmQuit (std::move (list), [a] (bool q) { *a = q ? 1 : 0; });
        return a;
    }
    bool asks (const Answer& a) { return *a == -1 && question() != nullptr && question()->getName() == "Save changes?"; }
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
        on ([&, a] { if (first) first(); *a = quitNow(); check (asked ? asks (*a) : quits (*a), what + (asked ? ": it asks" : ": no question") + (asks (*a) ? " (asked)" : quits (*a) ? " (it quits)" : " (neither)")); });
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
    void markers();
    void unreadable();
    void libraryGoes();
    void steps();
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
    quitAfter ("another version again, Quit at once", [&] { save (9); alike = liveWith (hash (*e)); }, true, "Save");
    on ([&]
    {
        check (number ("SELECT count(*) FROM virtual_recipe_history WHERE virtual_id = " + std::to_string (id)) == 5 && liveWith (hash (*e)) == alike + 1, "Save adds a version with this edit; all the others stay in the list of versions");
    });
    quitAfter ("saved, Quit", {}, false);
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
    quitAfter ("and it still asks", {}, true, "Save");
    on ([&] { check (held (*e) == edit && count() == 4, "Save writes them: " + std::to_string (count())); });
    quitAfter ("saved, Quit", {}, false);
    quitAfter ("undone and redone, Quit at once", [&] { m->undo(); m->redo(); }, false);
    quitAfter ("undone, Quit at once", [&] { m->undo(); before = stored(); }, true, "Don't Save");
    on ([&] { check (stored() == before && held (*e) == edit, "Don't Save writes nothing"); });
    closeAll();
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
        markers();
        unreadable();
        libraryGoes();
    }
    where.clear();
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
