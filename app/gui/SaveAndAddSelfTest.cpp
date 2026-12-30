#include "SaveAndAddSelfTest.h"
#include "GroupsPanel.h"
#include "Organisation.h"
#include "SelfTestWindow.h"
#include "sv/core/Util.h"
#include "sv/virtual/Icons.h"
#include "sv/db/Database.h"
#include "sv/contracts/PcmAccess.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/editor/RecipeStore.h"
#include "ListPath.h"
#include "Panels.h"
#include "Widgets.h"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <set>
#include <typeinfo>
#include <thread>

namespace sv::gui {
namespace fs = std::filesystem;
using W = editor::gui::EditorWindowA;
using Picker = editor::gui::DestinationPicker;

namespace {
constexpr int rate = 44100;
constexpr std::int64_t beat = 15000, bar = 4 * beat;        // 176.4 BPM: whole frames

/** Four bars, 16-bit stereo: a kick on every beat, each bar with a tone of its own. */
void writeBreak (const fs::path& file, double toneHz)
{
    std::string data;
    auto put = [&] (std::uint32_t v, int n) { for (int i = 0; i < n; ++i) data += (char) (v >> (8 * i) & 255); };
    const std::uint32_t bytes = (std::uint32_t) (4 * bar * 4);
    data += "RIFF"; put (36 + bytes, 4); data += "WAVEfmt "; put (16, 4); put (1, 2); put (2, 2); put (rate, 4); put (rate * 4, 4); put (4, 2); put (16, 2);
    data += "data"; put (bytes, 4);
    for (std::int64_t i = 0; i < 4 * bar; ++i)
    {
        const double t = (double) (i % beat) / rate, hz = toneHz * (1.0 + 0.2 * (double) (i / bar)), pi = 3.14159265358979323846;
        const double v = 0.5 * std::sin (2 * pi * 55 * t) * std::exp (-t / 0.05) + 0.15 * std::sin (2 * pi * hz * (double) i / rate);
        for (int ch = 0; ch < 2; ++ch) put ((std::uint32_t) (std::int16_t) std::lround (v * (ch == 0 ? 32000 : 28000)), 2);
    }
    fs::create_directories (file.parent_path());
    std::ofstream (file, std::ios::binary) << data;
}
std::string bytesOf (const fs::path& p) { std::ifstream f (p, std::ios::binary); return { std::istreambuf_iterator<char> (f), std::istreambuf_iterator<char>() }; }
/** Frames, channels and the peak of a 16- or 24-bit WAV, read here. */
struct Heard { std::int64_t frames = 0; int channels = 0, sampleRate = 0; double peak = 0; std::vector<std::vector<float>> x; };
Heard readWav (const std::string& b)
{
    auto le = [&] (std::size_t at, int n) { std::uint32_t v = 0; for (int i = 0; i < n; ++i) v |= (std::uint32_t) (unsigned char) b[at + (std::size_t) i] << (8 * i); return v; };
    Heard h;
    int bits = 0;
    for (std::size_t at = 12; at + 8 <= b.size();)
    {
        const auto size = (std::size_t) le (at + 4, 4);
        if (b.compare (at, 4, "fmt ") == 0) { h.channels = (int) le (at + 10, 2); h.sampleRate = (int) le (at + 12, 4); bits = (int) le (at + 22, 2); }
        if (b.compare (at, 4, "data") == 0 && bits > 0 && h.channels > 0)
        {
            const std::size_t step = (std::size_t) bits / 8;
            h.frames = (std::int64_t) (size / step) / h.channels;
            for (std::size_t i = at + 8; i + step <= std::min (at + 8 + size, b.size()); i += step)
            {
                const auto raw = (std::int64_t) le (i, (int) step);
                const double v = (double) (raw >= (1ll << (bits - 1)) ? raw - (1ll << bits) : raw) / (double) (1ll << (bits - 1));
                h.peak = std::max (h.peak, std::abs (v));
                if (h.x.empty()) h.x.resize ((std::size_t) h.channels);
                h.x[((i - at - 8) / step) % (std::size_t) h.channels].push_back ((float) v);
            }
        }
        at += 8 + size + (size & 1);
    }
    return h;
}
} // namespace

namespace {
/** How many of `columns` drawn columns do not show the file's own peaks: the waveform is drawn as the strip draws it, two lanes, and the
    topmost and lowest lit pixel of each column are compared with the largest and smallest sample of that stretch of the file. */
int wrongColumns (const waveform::Levels& levels, const Heard& file, double& worst)
{
    constexpr int columns = 700, height = 404;
    if (levels.frames != file.frames || levels.channels != file.channels || file.channels != 2) return -1;
    juce::Image image (juce::Image::ARGB, columns, height, true, juce::SoftwareImageType());
    { juce::Graphics g (image); drawWaveform (g, { 0, 0, (float) columns, (float) height }, &levels, WaveDetail::large, col (C::categoryInk).withAlpha (1.0f), juce::Colour()); }
    const juce::Image::BitmapData px (image, juce::Image::BitmapData::readOnly);
    const float lane = 200.0f, amp = lane * 0.48f;
    const std::int64_t block = levels.levelFor ((double) levels.frames / columns).blockFrames;
    int wrong = 0;
    worst = 0;
    for (int ch = 0; ch < 2; ++ch)
        for (int c = 30; c < columns; ++c)                                  // the first are under the lane's letter
        {
            const auto a = file.frames * c / columns, b = std::max (a + 1, file.frames * (c + 1) / columns);
            float lo = 1, hi = -1, loWide = 1, hiWide = -1;                 // of the column; and of it with the neighbouring block, which may count too
            for (auto i = std::max<std::int64_t> (0, a - block); i < std::min (file.frames, b + block); ++i)
            {
                const float v = file.x[(std::size_t) ch][(std::size_t) i];
                loWide = std::min (loWide, v); hiWide = std::max (hiWide, v);
                if (i >= a && i < b) { lo = std::min (lo, v); hi = std::max (hi, v); }
            }
            const int top = ch == 0 ? 0 : 204, bottom = top + 200;
            int first = -1, last = -1;
            for (int y = top; y < bottom; ++y) if (px.getPixelColour (c, y).getAlpha() > 127) { if (first < 0) first = y; last = y; }
            const float mid = (float) top + lane / 2;
            const float up = (mid - (float) first) / amp, down = (mid - (float) (last + 1)) / amp, pixel = 1.6f / amp;
            const float off = std::max ({ hi - up, up - hiWide, down - lo, loWide - down });
            worst = std::max (worst, (double) off * amp);
            if (first < 0 || off > pixel) ++wrong;
        }
    return wrong;
}
} // namespace

struct SaveAndAddSelfTest::Impl
{
    fs::path out;
    MakeWindow make;
    std::function<void (int)> done;
    std::unique_ptr<AppModel> m;
    Window w;
    int checks = 0, failures = 0, notRun = 0;
    std::atomic<bool> stopping { false };
    std::thread worker;
    selftest::HeldWindows system;
    selftest::Hand mouse;
    bool docks = true;                       // the main window can be made large enough here to hold the editor
    /** The keyboard for the main window, or for the one the editor is in; or the self-test ends. */
    /** Brings a target under the mouse, in a step of its own, waited for by the app's own messages. */
    void bring (std::function<selftest::Target()> t)
    {
        const auto leftover = selftest::bringThere ([this] (std::function<void()> f) { on (std::move (f)); }, t, stopping);
        if (! leftover.empty()) on ([&] { check (false, leftover); });
    }
    bool stepRunning = false;
    void keyboard (bool forEditor)
    {
        // Another window of ours may lie over it, also when it has the keyboard already: a person clicks on it, and it comes forward.
        on ([this, forEditor] { if (! forEditor && editor() != nullptr && ! editor()->docked()) w.window->toFront (true); });
        selftest::needKeyboard ([this] (std::function<void()> f) { on (std::move (f)); },
                                [this, forEditor]() -> juce::Component* { return forEditor && editor() != nullptr ? ew().getTopLevelComponent() : w.window.get(); }, stopping);
    }

    // ---- the worker's side: every f runs on the message thread, the app's own loop between them ----------------------------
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
        check (false, "waited " + std::to_string (ms / 1000) + " s for " + what);
        return false;
    }
    void check (bool ok, const std::string& what)
    {
        std::fprintf (stdout, "%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
        std::fflush (stdout);
        ++checks;
        if (! ok) ++failures;
    }
    /** Something this display is too small for: said and counted, never as ok. Only what `anywhere` names may be left out on a laptop's display. */
    void cannotRun (const std::string& what, const std::string& needs, bool anywhere = false)
    {
        const auto d = selftest::wholeDisplay();
        if (! anywhere && d.getWidth() >= 1512 && d.getHeight() >= 982) { check (false, what + " (this display has room for it)"); return; }
        std::fprintf (stdout, "not run: the display is %d x %d, this needs %s: %s\n", d.getWidth(), d.getHeight(), needs.c_str(), what.c_str());
        std::fflush (stdout);
        ++notRun;
    }
    /** f is true and stays so for 300 ms, as long as a person needs at least to see it and act: a system tells a window in messages of its own
        that it has the keyboard, on Linux also some time after it has it. */
    bool steady (const std::function<bool()>& f, const std::string& what)
    {
        for (int tries = 0; tries < 20; ++tries)
        {
            if (! until (f, what)) return false;
            bool held = true;
            for (int i = 0; i < 20 && held; ++i) { juce::Thread::sleep (15); auto ok = std::make_shared<bool> (false); on ([f, ok] { *ok = f(); }); held = *ok; }
            if (held) return true;
        }
        check (false, "not for 300 ms without a break: " + what);
        return false;
    }
    void settle() { (void) until ([this] { return ! m->scanRunning() && ! m->countsBusy(); }, "the counts", 60000); juce::Thread::sleep (60); }

    // ---- hands ------------------------------------------------------------------------------------------------------------
    juce::int64 clock = 0;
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
    juce::Point<float> hold (juce::Component& c) { return selftest::placeOn (c).value_or (c.getLocalBounds().toFloat().getCentre()); }
    void click (juce::Component& c, int times = 1) { click (c, hold (c), times); }
    void drag (juce::Component& c, juce::Point<float> from, juce::Point<float> to)
    {
        clock = std::max (clock, juce::Time::currentTimeMillis()) + 1000;
        event (c, from, 0);
        event (c, from, left);
        for (int i = 1; i <= 10; ++i) event (c, from + (to - from) * ((float) i / 10.0f), left);
        event (c, to, 0);
    }
    /** The editor's tile taken to a place on the display. In a window of its own the editor may cover that place, or its tile lie beyond
        the display: it is moved aside before, the shortest way that leaves both in view. False if there is no such way. */
    bool aside (juce::Point<float> to)
    {
        if (editor()->docked()) return true;
        const auto e = editor()->getScreenBounds();
        const auto free = selftest::usableDisplay().toFloat().reduced (4);
        const auto b = editor()->getLocalArea (&ew().wavTile(), ew().wavTile().getLocalBounds()).toFloat();
        auto good = [&] (juce::Point<int> p)
        {
            const auto seen = (b + p.toFloat()).getIntersection (free);
            return free.contains (to) && seen.getWidth() >= 20 && seen.getHeight() >= 6 && ! e.withPosition (p).expanded (4).toFloat().contains (to);
        };
        if (good (e.getPosition())) return true;
        std::optional<juce::Point<int>> best;
        const auto area = selftest::usableDisplay();
        for (int x = area.getX() - e.getWidth() + 200; x <= area.getRight() - 200; x += 10)
            for (int y = area.getY() + selftest::titleBar + 1; y <= area.getBottom() - 60; y += 10)
                if (const juce::Point<int> p (x, y); good (p) && (! best || p.getDistanceFrom (e.getPosition()) < best->getDistanceFrom (e.getPosition()))) best = p;
        if (! best)
        {
            std::printf ("no room: the place is at %d,%d, the editor %s, its tile %s in it, the display %s\n", (int) to.x, (int) to.y, e.toString().toRawUTF8(), b.toNearestInt().toString().toRawUTF8(), area.toString().toRawUTF8());
            return false;
        }
        editor()->setTopLeftPosition (editor()->getPosition() + (*best - e.getPosition()));
        std::printf ("the editor's window is moved aside, from %d,%d to %d,%d\n", e.getX(), e.getY(), best->x, best->y);
        return true;
    }
    void dragTile (juce::Point<float> to) { auto& tile = ew().wavTile(); drag (tile, hold (tile), tile.getLocalPoint (nullptr, to)); }
    void key (juce::Component& in, juce::KeyPress k) { if (auto* p = in.getTopLevelComponent()->getPeer()) (void) p->handleKeyPress (k); }
    void type (juce::TextEditor& t, const juce::String& text)
    {
        click (t);
        key (t, juce::KeyPress ('a', juce::ModifierKeys::commandModifier, 0));
        for (int i = 0; i < text.length(); ++i) key (t, juce::KeyPress (text[i], juce::ModifierKeys::noModifiers, text[i]));
    }
    void snap (const std::string& name)
    {
        picture (*w.main, name);
        if (editor() != nullptr && ! editor()->docked()) picture (ew(), name.substr (0, name.size() - 4) + "-editor.png");
    }
    void picture (juce::Component& c, const std::string& name)
    {
        const auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
        juce::File file (juce::String::fromUTF8 (pathToUtf8 (out / name).c_str()));
        file.deleteFile();
        juce::FileOutputStream f (file);
        std::fprintf (stdout, "%s %s\n", f.openedOk() && juce::PNGImageFormat().writeImageToStream (img, f) ? "rendered" : "COULD NOT RENDER", name.c_str());
    }

    // ---- the app --------------------------------------------------------------------------------------------------------------
    EditorHost* editor() { auto v = w.editors(); return v.empty() ? nullptr : v.back(); }
    W& ew() { return editor()->editorWindow(); }
    std::int64_t number (const std::string& sql) { return m->database().scalarInt (sql.c_str()); }
    std::int64_t nodeId (const std::string& name) { return number ("SELECT COALESCE(max(id), 0) FROM collection_nodes WHERE name = '" + name + "' AND trashed_at IS NULL"); }
    std::int64_t itemsIn (const std::string& name) { return number ("SELECT count(*) FROM collection_items WHERE node_id = " + std::to_string (nodeId (name))); }
    void start()
    {
        AppModel::Options o;
        o.database = out / "data" / "library.sqlite"; o.peaks = out / "data" / "peaks.sqlite";
        o.audio = false; o.simulatedAudio = true; o.watchFolders = false; o.autoUpdate = false;
        m = std::make_unique<AppModel> (o);
        m->setOrganisationSidebar (true);
        m->setIconFolder (out / "data" / "icons");
        w = make (*m, juce::File (juce::String::fromUTF8 (pathToUtf8 (out / "data" / "settings.xml").c_str())));
    }
    void stop() { w = {}; m.reset(); }
    /** The place chosen as from the list. */
    void choose (const std::string& folder) { editor()->choosePlace (nodeId (folder)); }
    /** A row of the list as it is now. */
    search::Row rowOf (ListId l, const std::string& part, bool edited)
    {
        const int i = rowNamed (l, part, edited);
        const AppModel::ListScope here (*m, l);
        const auto* r = i < 0 ? nullptr : m->row (i);
        return r != nullptr ? *r : search::Row();
    }
    /** What the list draws for it: from memory, as painting does. */
    AppModel::EditedWave waveOf (ListId l, const std::string& part) { const auto r = rowOf (l, part, true); return r.id < 0 ? m->editedWaveform (r, 1) : AppModel::EditedWave { nullptr, "(no such row)" }; }
    int rowNamed (ListId l, const std::string& part, bool edited)
    {
        const AppModel::ListScope here (*m, l);
        for (int i = 0; i < (int) m->resultCount(); ++i)
        {
            const auto r = m->identityAt (i);
            const auto* row = m->row (i);
            if (r && row && (r->kind == RowKind::virtualSample) == edited && row->filename.find (part) != std::string::npos) return i;
        }
        return -1;
    }
    Browser& list (ListId l) { return l == ListId::groups ? w.main->groupsBrowser() : w.main->browser(); }
    /** The middle of the part of a row that its list shows. */
    static juce::Point<float> inView (Browser& b, int row) { return b.boundsOfRow (row).toFloat().getIntersection (b.getLocalBounds().toFloat()).getCentre(); }
    /** Nothing lies over the middle of it: the mouse there is in its window. */
    static bool inFront (juce::Component& c) { auto* top = c.getTopLevelComponent(); return top->contains (top->getLocalPoint (&c, c.getLocalBounds().getCentre())); }
    juce::TextEditor* questionField() { if (auto* q = folderQuestion()) for (auto* k : q->getChildren()) if (auto* t = dynamic_cast<juce::TextEditor*> (k)) return t; return nullptr; }
    void doubleClickRow (ListId l, int row) { click (list (l), inView (list (l), row), 2); }
    OrgDialog* folderQuestion()
    {
        for (int i = w.main->getNumChildComponents(); --i >= 0;)
            if (auto* d = dynamic_cast<OrgDialog*> (w.main->getChildComponent (i)); d != nullptr && d->isVisible()) return d;
        return nullptr;
    }
    bool press (juce::Component& c, const juce::String& text)
    {
        for (auto* k : c.getChildren())
            if (auto* b = dynamic_cast<juce::Button*> (k); b != nullptr && b->isVisible() && b->getButtonText() == text) { click (*b); return true; }
        return false;
    }
    /** Every row Save & Add may touch, as text. */
    std::string rows()
    {
        std::string s;
        for (const char* q : { "SELECT group_concat(id || name || COALESCE(trashed_at, '-'), ';') FROM virtual_samples", "SELECT group_concat(id || name, ';') FROM collection_nodes",
                               "SELECT group_concat(id || ':' || node_id, ';') FROM collection_items", "SELECT count(*) FROM command_journal WHERE undone = 0" })
            s += m->database().scalarText (q) + "\n";
        return s;
    }
    /** Every table Save & Add writes in, row by row, those marked as removed too. After Undo a version stays in Recently deleted (D-59), so
        what is there for the person is told apart by `live`. */
    std::string everything (bool live = false)
    {
        std::string s = rows();
        if (live)
            s = m->database().scalarText ("SELECT group_concat(id || name, ';') FROM virtual_samples WHERE trashed_at IS NULL") + "\n" + m->database().scalarText ("SELECT group_concat(id || name, ';') FROM collection_nodes WHERE trashed_at IS NULL")
                + "\n" + m->database().scalarText ("SELECT group_concat(id || ':' || node_id, ';') FROM collection_items") + "\n" + m->database().scalarText ("SELECT count(*) FROM command_journal WHERE undone = 0");
        else for (const char* t : { "virtual_samples", "collection_nodes", "collection_items", "recipes", "virtual_slices", "command_journal", "app_meta" }) s += std::string (t) + " " + std::to_string (number (std::string ("SELECT count(*) FROM ") + t)) + "\n";
        return s;
    }
    /** A press of the mouse on a part of the chooser, brought under it first, as a step of its own. */
    void onChooser (const std::function<juce::Rectangle<int> (Picker&)>& part, int times = 1)
    {
        on ([&] { auto& p = ew().placePicker(); const auto r = part (p); check (! r.isEmpty() && p.getLocalBounds().contains (r), "(that part of the chooser is there)"); });
        bring ([&] { auto& p = ew().placePicker(); return selftest::Target { &p, part (p).toFloat().getCentre() }; });
        on ([&] { auto& p = ew().placePicker(); click (p, part (p).toFloat().getCentre(), times); });
    }
    void onButton (const std::function<juce::Component&()>& b)
    {
        bring ([&] { return selftest::Target { &b() }; });
        on ([&] { click (b()); });
    }
    /** The row of that name in the tree (not the one under "Recently used"), scrolled into view. */
    int inTree (const std::string& name)
    {
        auto& p = ew().placePicker();
        for (int i = 0; i < (int) p.rows().size(); ++i)
            if (const auto& r = p.rows()[(std::size_t) i]; r.kind == Picker::Row::Kind::place && r.depth > 0 && r.text == name) { p.scrollTo (i); return i; }
        return -1;
    }
    void typeKeys (juce::Component& in, const std::string& text) { for (const char c : text) key (in, juce::KeyPress (c, juce::ModifierKeys::noModifiers, (juce::juce_wchar) c)); }
    void chooserSteps (const std::string& where);
    juce::AlertWindow* question() { return dynamic_cast<juce::AlertWindow*> (juce::ModalComponentManager::getInstance()->getModalComponent (0)); }
    /** The main window as large as the scenario has it, or as the system allows. */
    void largest() { w.window->setTopLeftPosition (selftest::usableDisplay().getPosition()); w.window->setSize (1720, 1040); selftest::HeldWindows::hold (*w.window); }
    void steps();
};

/** D-62: the chooser as the tree of Groups, folders that are only planned, and nothing left behind; as a person does it, with the mouse and
    with the keyboard, in the place the editor has now. */
void SaveAndAddSelfTest::Impl::chooserSteps (const std::string& where)
{
    const auto arrow = std::string (" \u203a ");
    const juce::ModifierKeys newFolder (juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier);
    std::string start, startLive, recent;
    std::optional<std::int64_t> placeWas;
    const std::string tag = where.substr (0, where.find (':')) == "docked" ? "docked" : "window";
    // A folder of its own look, closed in Groups, with two levels in it; a collection and a pack project
    on ([&]
    {
        placeWas = editor()->place() && editor()->place()->node ? std::optional (editor()->place()->node->value) : std::nullopt;
        const bool made = m->organise ("self-test", [&]() -> Result<void>
        {
            auto& org = m->organisation();
            return org.batch ("a tree to choose in", [&]() -> Result<void>
            {
                auto add = [&] (virt::NodeKind kind, const char* name, std::optional<virt::NodeId> parent) { virt::NewNode n; n.kind = kind; n.name = name; n.parent = parent; return org.create (n); };
                auto drums = add (virt::NodeKind::folder, "Drums", virt::NodeId { nodeId ("Next Track") });
                if (! drums) return drums.error();
                auto tops = add (virt::NodeKind::folder, "Tops and hats", *drums);
                if (! tops) return tops.error();
                if (auto r = add (virt::NodeKind::folder, "Shakers", *tops); ! r) return r.error();
                if (auto r = add (virt::NodeKind::collection, "Best of 1994", std::nullopt); ! r) return r.error();
                if (auto r = add (virt::NodeKind::packProject, "Jungle Volume 1", std::nullopt); ! r) return r.error();
                // a picture of the person's own: a square in one colour, 512 x 512
                juce::Image pink (juce::Image::ARGB, 512, 512, true, juce::SoftwareImageType());
                { juce::Graphics g (pink); g.setColour (col (C::coral)); g.fillRect (40, 40, 432, 432); }
                const auto png = out / "data" / "own.png";
                { juce::File f (juce::String::fromUTF8 (pathToUtf8 (png).c_str())); f.deleteFile(); juce::FileOutputStream to (f); (void) juce::PNGImageFormat().writeImageToStream (pink, to); }
                if (auto r = virt::assignIcon (org, *tops, png, out / "data" / "icons"); ! r) return r.error();
                if (auto r = org.setColour (*drums, "#" + col (C::amber).toDisplayString (false).toStdString()); ! r) return r.error();
                return org.setCollapsed (*drums, true);
            });
        });
        check (made, "(a folder closed in Groups, with two levels in it, a collection and a pack project)");
        m->rebuildTree();
        start = everything();
        startLive = everything (true);
        ew().saveAndAdd().setName ("Chosen in the tree");
    });

    // it looks for what was undone in the main window twice a second, less often while these steps hold the message thread
    const auto undone = juce::Time::getMillisecondCounter();
    (void) until ([&] { return editor()->unsaved(); }, "the editor to know that its last Save & Add was undone");
    std::printf ("the editor knew it after %u ms\n", (unsigned) (juce::Time::getMillisecondCounter() - undone));

    // ---- with the mouse: the tree as Groups has it
    onButton ([&]() -> juce::Component& { return ew().saveAndAdd().placeField(); });
    on ([&]
    {
        auto& p = ew().placePicker();
        const auto& tree = m->areaRows (virt::Area::groups);
        std::string groups, chooser;
        int closed = 1 << 30;
        for (const auto& r : tree) { if (r.depth > closed) continue; closed = r.collapsed ? r.depth : 1 << 30; groups += std::to_string (r.depth) + r.name + (r.depth == 1 ? "/" : ",");  }
        for (const auto& r : p.rows()) { if (r.kind == Picker::Row::Kind::createDivider) break; if (r.depth > 0) chooser += std::to_string (r.depth) + r.text + (r.divider ? "/" : ","); }
        check (p.isVisible() && ! groups.empty() && groups == chooser, where + "the chooser has the tree of Groups, its dividers, order, levels and closed folders: " + chooser);
        check (p.searchField().hasKeyboardFocus (true), where + "the keyboard is in its search field");
        const auto area = selftest::usableDisplay();
        const auto seen = p.getScreenBounds();
        std::printf ("the chooser is %d x %d at %d,%d; the display's free part %s\n", seen.getWidth(), seen.getHeight(), seen.getX(), seen.getY(), area.toString().toRawUTF8());
        check (ew().getLocalBounds().contains (p.getBounds()) && p.listArea().getHeight() >= 150, where + "it lies inside the editor, with room for its list");
        check (area.contains (seen), where + "and inside the display, also where the editor is larger than that");
        check (inTree ("Tops and hats") < 0 && inTree ("Drums") >= 0, where + "a folder closed in Groups opens closed");
    });
    onChooser ([&] (Picker& p) { return p.chevronBounds (inTree ("Drums")); });
    on ([&]
    {
        check (inTree ("Tops and hats") == inTree ("Drums") + 1 && inTree ("Shakers") == inTree ("Tops and hats") + 1, where + "its chevron opens it");
        {
            auto& p = ew().placePicker();
            const auto img = p.createComponentSnapshot (p.getLocalBounds(), true, 1.0f);
            const auto near = [&] (int row, juce::Colour c)              // how many points of the row's left half have that colour
            {
                int n = 0;
                const auto b = p.rowBounds (row).withWidth (110);
                for (int y = b.getY(); y < b.getBottom(); ++y) for (int x = b.getX(); x < b.getRight(); ++x)
                { const auto q = img.getPixelAt (x, y); if (std::abs (q.getRed() - c.getRed()) + std::abs (q.getGreen() - c.getGreen()) + std::abs (q.getBlue() - c.getBlue()) < 60) ++n; }
                return n;
            };
            const int own = near (inTree ("Tops and hats"), col (C::coral)), tinted = near (inTree ("Drums"), col (C::amber)), neither = near (inTree ("Shakers"), col (C::coral));
            check (own > 200 && tinted > 20 && neither == 0, where + "a folder's own picture and a folder's colour are drawn (" + std::to_string (own) + " and " + std::to_string (tinted) + " points)");
        }
        check (number ("SELECT collapsed FROM collection_nodes WHERE name = 'Drums' AND trashed_at IS NULL") == 1, where + "Groups keeps it closed: the chooser writes nothing");
    });
    onChooser ([&] (Picker& p) { return p.rowBounds (inTree ("Tops and hats")); });
    on ([&]
    {
        auto& p = ew().placePicker();
        const auto now = editor()->place() && editor()->place()->node ? std::optional (editor()->place()->node->value) : std::nullopt;
        check (p.isVisible() && p.isChosen (p.rows()[(std::size_t) inTree ("Tops and hats")]) && p.chosenPath() == "Next Track" + arrow + "Drums" + arrow + "Tops and hats", where + "a click highlights a folder and shows its whole path: " + p.chosenPath());
        check (now == placeWas && everything() == start, where + "and changes neither the section nor the library");
        snap ("save-add-d62-tree-" + tag + ".png");
    });
    // ---- a new folder with its plus, and one in it: names, nothing made
    onChooser ([&] (Picker& p) { return p.plusBounds (inTree ("Tops and hats")); });
    on ([&]
    {
        auto& p = ew().placePicker();
        check (p.asksForName() && p.folderNameField().hasKeyboardFocus (true), where + "the plus of a nested folder asks for the new folder's name");
        typeKeys (p, "Ghost hats");
        snap ("save-add-d62-name-" + tag + ".png");
    });
    onButton ([&]() -> juce::Component& { return ew().placePicker().createButton(); });
    onChooser ([&] (Picker& p) { return p.plusBounds (inTree ("Ghost hats")); });
    on ([&] { typeKeys (ew().placePicker(), "Rolls"); key (ew().placePicker(), juce::KeyPress (juce::KeyPress::returnKey)); });
    on ([&]
    {
        auto& p = ew().placePicker();
        check (inTree ("Ghost hats") == inTree ("Shakers") + 1 && inTree ("Rolls") == inTree ("Ghost hats") + 1 && p.chosenPath() == "Next Track" + arrow + "Drums" + arrow + "Tops and hats" + arrow + "Ghost hats" + arrow + "Rolls",
               where + "both are in the tree where they will be, the last one highlighted: " + p.chosenPath());
        check (everything() == start, where + "nothing is made yet");
        snap ("save-add-d62-planned-" + tag + ".png");
    });
    onButton ([&]() -> juce::Component& { return ew().placePicker().cancelButton(); });
    on ([&]
    {
        const auto now = editor()->place() && editor()->place()->node ? std::optional (editor()->place()->node->value) : std::nullopt;
        check (! ew().placePicker().isVisible() && now == placeWas && everything() == start, where + "Cancel: the place is the one it was, no folder, no edited sample, no reference, no step");
    });
    // ---- planned again and left by a click beside the chooser
    onButton ([&]() -> juce::Component& { return ew().saveAndAdd().placeField(); });
    onChooser ([&] (Picker& p) { return p.plusBounds (inTree ("Drums")); });
    on ([&] { typeKeys (ew().placePicker(), "Left"); key (ew().placePicker(), juce::KeyPress (juce::KeyPress::returnKey)); check (inTree ("Left") >= 0, where + "(planned in a closed folder, which opens)"); });
    on ([&] { auto& e = ew(); auto& p = e.placePicker(); const int x = p.getX() > 30 ? p.getX() - 15 : p.getRight() + 15; click (e, juce::Point<int> (x, p.getY() + 20).toFloat()); });
    on ([&] { check (! ew().placePicker().isVisible() && everything() == start, where + "a click beside the chooser closes it and leaves nothing"); });
    // The click only closes it: what lies there is not pressed. Undo, of all things, lies there (found on 1024 x 768, D-63: the edit went a step back)
    std::string edit;
    onButton ([&]() -> juce::Component& { return ew().saveAndAdd().placeField(); });
    on ([&]
    {
        edit = editor()->document().controller().session().recipeHash();
        editor::gui::UiButton* undo = nullptr;
        for (auto* c : ew().getChildren()) if (auto* b = dynamic_cast<editor::gui::UiButton*> (c); b != nullptr && b->isVisible() && juce::String::fromUTF8 (std::string (b->getText()).c_str()).contains ("Undo")) undo = b;
        const auto& p = ew().placePicker();
        const bool there = undo != nullptr && undo->isAvailable() && p.isVisible() && undo->getRight() - 12 > p.getRight();
        check (there, where + "(the chooser is open, and Undo is beside it and could be pressed)");
        if (there) click (ew(), juce::Point<int> (undo->getRight() - 12, undo->getBounds().getCentreY()).toFloat());
    });
    on ([&] { check (! ew().placePicker().isVisible() && everything() == start && editor()->document().controller().session().recipeHash() == edit, where + "a click on Undo beside the open chooser closes it and undoes nothing"); });

    // ---- all of it with the keyboard: opened, searched, two folders planned, chosen
    on ([&]
    {
        ew().saveAndAdd().placeField().grabKeyboardFocus();
        key (ew(), juce::KeyPress (juce::KeyPress::returnKey));
        auto& p = ew().placePicker();
        check (p.isVisible() && p.searchField().hasKeyboardFocus (true), where + "Return on \"Add to\" opens the chooser");
        typeKeys (p, "hats tops");
        key (p, juce::KeyPress ('N', newFolder, 0));
        check (p.asksForName(), where + "typed words find a folder; Shift-Command-N asks for a new one in it");
        typeKeys (p, "Ghost hats");
        key (p, juce::KeyPress (juce::KeyPress::returnKey));
        key (p, juce::KeyPress ('N', newFolder, 0));
        typeKeys (p, "Rolls");
        key (p, juce::KeyPress (juce::KeyPress::returnKey));
        check (p.isVisible() && p.searchField().hasKeyboardFocus (true) && p.chosenPath() == "Next Track" + arrow + "Drums" + arrow + "Tops and hats" + arrow + "Ghost hats" + arrow + "Rolls", where + "named with the keyboard, a folder in a folder: " + p.chosenPath());
        const int at = p.cursor();
        key (p, juce::KeyPress (juce::KeyPress::upKey));
        check (p.cursor() == at - 1 && p.chosenPath().find ("Rolls") == std::string::npos, where + "the arrow keys go from row to row");
        key (p, juce::KeyPress (juce::KeyPress::downKey));
        key (p, juce::KeyPress (juce::KeyPress::returnKey));
        const auto& s = ew().saveAndAdd().state();
        check (! p.isVisible() && s.place && s.place->isNew && s.place->name == "Rolls" && s.place->path == "Next Track" + arrow + "Drums" + arrow + "Tops and hats" + arrow + "Ghost hats" && everything() == start,
               where + "Return hands it to the section, with its path; nothing is made or saved yet");
        snap ("save-add-d62-section-" + tag + ".png");
    });

    // ---- the save fails at its last write: everything it did before that is taken back, and the plan is kept
    on ([&] { m->database().exec ("CREATE TEMP TRIGGER selftest_refuses BEFORE INSERT ON collection_items BEGIN SELECT RAISE (ABORT, 'refused by the self-test'); END"); });
    onButton ([&]() -> juce::Component& { return ew().saveAndAdd().saveButton(); });
    on ([&]
    {
        const auto& s = ew().saveAndAdd().state();
        check (s.done && s.done->error && everything() == start, where + "a save that fails leaves no folder, no edited sample, no recipe, no reference and no step, and says so: " + (s.done ? s.done->text : std::string ("nothing said")));
        check (editor()->place() && editor()->place()->create && editor()->unsaved(), where + "the edit and the planned folders are still here");
        m->database().exec ("DROP TRIGGER selftest_refuses");
    });

    // ---- saved: two folders, one version, one reference, one step; one Undo takes away all of it
    onButton ([&]() -> juce::Component& { return ew().saveAndAdd().saveButton(); });
    on ([&]
    {
        const auto& s = ew().saveAndAdd().state();
        auto count = [&] (const char* sql) { return number (sql); };
        check (s.done && ! s.done->error && itemsIn ("Rolls") == 1 && nodeId ("Ghost hats") != 0 && everything (true) != startLive, where + "Save & Add makes both folders and saves into the last: " + (s.done ? s.done->text : std::string ("no result")));
        check (count ("SELECT n.name = 'Ghost hats' FROM collection_nodes c JOIN collection_nodes n ON n.id = c.parent_id WHERE c.name = 'Rolls' AND c.trashed_at IS NULL") == 1, where + "one inside the other");
        m->undo();
        const auto now = everything (true);
        check (now == startLive, where + "one Undo takes away the folders, the edited sample and the reference");
        if (now != startLive) std::printf ("before:\n%s\nafter:\n%s\n", startLive.c_str(), now.c_str());
        m->undo();                                      // the tree made for these steps
        check (nodeId ("Drums") == 0 && nodeId ("Best of 1994") == 0, "(the tree for these steps is taken away again)");
        if (placeWas) editor()->choosePlace (*placeWas); else editor()->clearPlace();
        m->rebuildTree();
    });
    juce::Thread::sleep (600);                          // the editor looks for changes in the main window twice a second
}

void SaveAndAddSelfTest::Impl::steps()
{
    const auto L = ListId::library, G = ListId::groups;
    const fs::path file = out / "library" / "Breaks" / "Amen_170.wav", other = out / "library" / "Breaks" / "Think_172.wav";
    std::string before, otherBefore, savedHash;
    on ([&]
    {
        std::error_code ec;
        fs::remove_all (out / "library", ec); fs::remove_all (out / "data", ec); fs::remove_all (out / "exports", ec);
        fs::create_directories (out / "data"); fs::create_directories (out / "exports");
        writeBreak (file, 500);
        writeBreak (other, 610);
        before = bytesOf (file);
        otherBefore = bytesOf (other);
        if (selftest::pretended()) Picker::displayForSelfTest = selftest::usableDisplay();
        start();
        largest();
        docks = w.main->editorArea().getWidth() >= W::dockedMinimumWidth && w.main->editorArea().getHeight() >= W::dockedMinimumHeight;
        (void) m->addLibraries ({ out / "library" });
    });
    keyboard (false);
    settle();
    if (! until ([&] { return rowNamed (L, "Amen_170", false) >= 0; }, "the library's rows")) return;

    // ---- 1. a double-click on the original edits it, inside the window; both folder lists stay ------------------------------------
    bring ([&] { return selftest::Target { &list (L), inView (list (L), rowNamed (L, "Amen_170", false)) }; });
    on ([&] { doubleClickRow (L, rowNamed (L, "Amen_170", false)); });
    if (! until ([&] { return editor() != nullptr; }, "the editor")) return;
    on ([&]
    {
        const auto a = w.main->editorArea();
        std::printf ("the editor's area in a window of %d x %d: %d x %d\n", w.window->getWidth(), w.window->getHeight(), a.getWidth(), a.getHeight());
        if (! docks)
        {
            const auto e = w.main->editorArea();
            cannotRun ("the editor inside the main window: opened there with both folder lists in view, \"Separate window\" and \"Main window\", narrower lists at 1512, its own window when the main one is made small, docked at 1920 x 1170, a folder chosen behind it",
                       "a main window whose editor area is " + std::to_string (W::dockedMinimumWidth) + " x " + std::to_string (W::dockedMinimumHeight) + " (here " + std::to_string (e.getWidth()) + " x " + std::to_string (e.getHeight()) + ")");
            check (! editor()->docked() && editor()->isVisible() && ew().isShowing() && ew().getTopLevelComponent() == editor(), "a double-click on an original edits it, here in a window of its own");
            check (w.main->sidebarView().isShowing() && w.main->groupsPanel()->isShowing() && w.main->browser().isShowing() && w.main->groupsBrowser().isShowing(), "the main window keeps its folder lists and its sample lists");
        }
        else check (editor()->docked() && ! editor()->isVisible() && ew().isShowing() && ew().getTopLevelComponent() == w.window.get(), "a double-click on an original edits it inside the main window");
        if (docks) check (w.main->sidebarView().isShowing() && w.main->groupsPanel()->isShowing() && ! w.main->browser().isShowing() && ! w.main->groupsBrowser().isShowing(),
               "both folder lists stay in view; the sample lists lie under the editor");
        check (! editor()->document().virtualSample() && ew().content().variations.empty() && ! ew().saveAndAdd().saveButton().isAvailable(),
               "it is a new edit of the original; with nothing edited there is nothing to save");
        snap ("save-add-1-opened.png");
    });

    keyboard (true);
    // ---- 2. repitched, cropped to two bars, named -------------------------------------------------------------------------------------
    on ([&] { const auto p = ew().pitchBoxBounds (0).getCentre(); drag (ew(), p, p.translated (0, -24)); });
    on ([&]
    {
        auto& v = ew().waveform();
        const float y = (float) v.getHeight() / 2;
        drag (v, { v.xAtFrame ((double) (4 * bar)) - 2, y }, { v.xAtFrame ((double) (2 * bar)), y });
    });
    on ([&]
    {
        const auto& r = editor()->document().controller().recipe();
        check (r.pitch.transposeSemitones == 3, "the pitch box dragged up by 24 pixels: +" + std::to_string (r.pitch.transposeSemitones) + " semitones");
        check (r.region.startFrame == 0 && std::abs (r.region.endFrame - 2 * bar) < 1200, "End dragged to bar 3: the sound is cropped to " + std::to_string (r.region.endFrame) + " of 240000 frames");
        type (ew().saveAndAdd().nameEditor(), "Amen 2 bars up 3");
    });
    juce::Thread::sleep (250);                                   // the section follows the edit once it stands still
    on ([&] { check (ew().saveAndAdd().name() == "Amen 2 bars up 3" && ew().saveAndAdd().saveButton().getText() == "Save as new sample" && ew().saveAndAdd().saveButton().isAvailable(),
                     "a name is typed; without a folder the button says \"Save as new sample\""); });

    // ---- 3. a new divider with a folder, made from the editor; nothing is saved by choosing it -------------------------------------------
    on ([&] { click (ew().saveAndAdd().placeField()); });
    on ([&]
    {
        auto& p = ew().placePicker();
        check (p.isVisible() && p.searchField().hasKeyboardFocus (true), "a click on \"Add to\" opens the list with the keyboard on its search field");
        snap ("save-add-2-places-empty.png");
        for (int i = 0; i < (int) p.rows().size(); ++i)
            if (p.rows()[(std::size_t) i].kind == Picker::Row::Kind::createDivider) { p.scrollTo (i); break; }
    });
    onChooser ([&] (Picker& p)
    {
        for (int i = 0; i < (int) p.rows().size(); ++i) if (p.rows()[(std::size_t) i].kind == Picker::Row::Kind::createDivider) return p.rowBounds (i);
        return juce::Rectangle<int>();
    });
    on ([&]
    {
        auto& p = ew().placePicker();
        type (p.dividerNameField(), "Next Track");
        type (p.folderNameField(), "Breaks");
    });
    onButton ([&]() -> juce::Component& { return ew().placePicker().createButton(); });
    on ([&]
    {
        check (ew().placePicker().isVisible() && ew().placePicker().chosenPath() == "Next Track \u203a Breaks" && ! ew().saveAndAdd().state().place, "named, it is highlighted in the chooser with its path; the section has nothing yet");
    });
    onButton ([&]() -> juce::Component& { return ew().placePicker().selectButton(); });
    on ([&]
    {
        const auto& s = ew().saveAndAdd().state();
        check (s.place && s.place->name == "Breaks" && s.place->isNew && nodeId ("Next Track") == 0 && number ("SELECT count(*) FROM virtual_samples") == 0,
               "Next Track / Breaks is chosen as a new folder; nothing is made or saved yet");
        snap ("save-add-3-place-chosen.png");
    });
    onButton ([&]() -> juce::Component& { return ew().saveAndAdd().saveButton(); });

    // ---- 4. saved and added, one step; Undo and again; the original as it was ----------------------------------------------------------
    on ([&]
    {
        const auto& s = ew().saveAndAdd().state();
        check (s.done && ! s.done->error && s.done->undo && s.done->show && itemsIn ("Breaks") == 1 && number ("SELECT count(*) FROM virtual_samples WHERE name = 'Amen 2 bars up 3' AND trashed_at IS NULL") == 1,
               "Save & Add: the edited sample is in Next Track / Breaks: " + (s.done ? s.done->text : std::string ("no result")));
        check (ew().content().variations.size() == 1 && ! editor()->unsaved(), "the editor names the version above the waveform, and nothing is unsaved");
        check (ew().saveAndAdd().name() == "Amen 2 bars up 3 2", "the next name is free, and a number that belongs to the name stays: " + ew().saveAndAdd().name());
        snap ("save-add-4-saved.png");
        click (ew().saveAndAdd().undoButton());
    });
    on ([&]
    {
        check (nodeId ("Next Track") == 0 && itemsIn ("Breaks") == 0 && editor()->unsaved(), "Undo takes the folder and the reference away; the edit is still here, unsaved");
        m->redo();
        check (itemsIn ("Breaks") == 1, "Redo in the main window brings them back");
    });
    // the editor looks every 50 ticks of its 10 ms clock, whether its window is the active one or not: half a second, more on a busy machine
    const auto redone = juce::Time::getMillisecondCounter();
    const bool follows = until ([&] { return ew().content().variations.size() == 1; }, "the editor to follow", 5000);
    on ([&]
    {
        std::printf ("the editor followed after %u ms\n", (unsigned) (juce::Time::getMillisecondCounter() - redone));
        check (follows, "the editor follows what is undone and redone in the main window");
        savedHash = recipe::recipeHash (editor()->document().controller().recipe());
    });

    /** In a window of its own the editor is moved aside first when it covers the place, and the system carries that out. */
    auto makeRoom = [&] (std::int64_t& node)
    {
        auto there = std::make_shared<bool> (false);
        on ([this, &node, there] { auto& g = *w.main->groupsPanel(); *there = aside (g.localPointToGlobal (g.rowBounds (node).toFloat().getCentre())); });
        juce::Thread::sleep (250);
        return *there;
    };

    // ---- 5. a second, independent version, dragged by its tile onto the folder ---------------------------------------------------------
    std::int64_t breaks = 0;
    on ([&]
    {
        breaks = nodeId ("Breaks");
        w.main->groupsPanel()->reveal (breaks);
        const auto p = ew().pitchBoxBounds (0).getCentre();
        drag (ew(), p, p.translated (0, -16));
    });
    juce::Thread::sleep (250);
    check (makeRoom (breaks), "(the folder and the editor's tile can both be in view)");
    on ([&]
    {
        auto& g = *w.main->groupsPanel();
        const auto row = g.rowBounds (breaks);
        check (! row.isEmpty(), "(the folder's row is in view)");
        dragTile (g.localPointToGlobal (row.toFloat().getCentre()));
    });
    juce::Thread::sleep (200);
    on ([&]
    {
        check (itemsIn ("Breaks") == 2 && number ("SELECT count(*) FROM virtual_samples WHERE trashed_at IS NULL") == 2, "the tile dragged onto the folder saves and adds a second version ("
               + std::to_string (itemsIn ("Breaks")) + " items)");
        check (number ("SELECT count(DISTINCT recipe_id) FROM virtual_samples WHERE trashed_at IS NULL") == 2, "the two are independent: the first keeps its recipe");
        snap ("save-add-5-dragged.png");
    });

    // ---- 5c. the tile let go on a divider: the folder is named first; folder, version and reference are one step ------------------------
    std::string rowsBefore;
    auto tileOntoDivider = [&]
    {
        auto& g = *w.main->groupsPanel();
        const auto row = g.rowBounds (nodeId ("Next Track"));
        check (! row.isEmpty(), "(the divider's row is in view)");
        dragTile (g.localPointToGlobal (row.toFloat().getCentre()));
    };
    std::int64_t divider = 0;
    on ([&] { divider = nodeId ("Next Track"); });
    check (makeRoom (divider), "(the divider and the editor's tile can both be in view)");
    juce::Thread::sleep (docks ? 0 : 700);      // the last drag's picture, as below: in a window of its own the tile starts from the same place
    on ([&] { rowsBefore = rows(); tileOntoDivider(); });
    if (until ([&] { return folderQuestion() != nullptr; }, "the question for the folder's name"))
    {
        const bool asked = steady ([&] { return folderQuestion() != nullptr && inFront (*folderQuestion()); }, "the question in front");
        on ([&]
        {
            check (asked, "the question is in front, also of an editor in a window of its own");
        });
        if (docks) keyboard (false);
        on ([&] { check (rows() == rowsBefore, "the tile on a divider: the folder's name is asked for, and nothing is made or saved yet"); check (press (*folderQuestion(), "Cancel"), "(Cancel)"); });
        keyboard (true);
        juce::Thread::sleep (700);      // JUCE keeps the last drag's picture for its fade, and starts no drag from the same place until it is gone
        on ([&] { check (folderQuestion() == nullptr && rows() == rowsBefore, "Cancel leaves nothing behind: no folder, no saved version, no step to undo"); tileOntoDivider(); });
        if (until ([&] { return folderQuestion() != nullptr; }, "the question again"))
        {
            if (docks) keyboard (false);
            on ([&] { for (auto* k : folderQuestion()->getChildren()) if (auto* t = dynamic_cast<juce::TextEditor*> (k)) { type (*t, "Tops"); break; } });
            on ([&] { check (press (*folderQuestion(), "Create and add"), "(Create and add)"); });
            juce::Thread::sleep (150);
            on ([&]
            {
                const auto steps = [&] { return number ("SELECT count(*) FROM command_journal WHERE undone = 0"); };
                const auto had = number ("SELECT count(*) FROM virtual_samples WHERE trashed_at IS NULL"), stepsNow = steps();
                check (itemsIn ("Tops") == 1 && had == 3, "the folder is made in the divider with the new version in it");
                m->undo();
                check (nodeId ("Tops") == 0 && number ("SELECT count(*) FROM virtual_samples WHERE trashed_at IS NULL") == 2 && steps() == stepsNow - 1, "one Undo takes back folder, version and reference");
                m->redo();
                check (itemsIn ("Tops") == 1 && number ("SELECT count(*) FROM virtual_samples WHERE trashed_at IS NULL") == 3, "one Redo brings all three back");
                m->undo();
                w.main->groupsPanel()->reveal (breaks);
            });
            juce::Thread::sleep (600);
            on ([&] { choose ("Breaks"); });
        }
    }
    keyboard (true);
    const std::string where = docks ? "docked: " : "in its own window: ";

    // ---- 6. in this place the keyboard, MIDI and velocity work -----------------------------------------------------------------------
    on ([&] { ew().grabKeyboardFocus(); editor()->midiSource = [] (int n) { return n == 60 ? 127 : n == 64 ? 40 : 0; }; });
    if (until ([&] { return editor()->engineSounds (60) && editor()->engineSounds (64); }, "two MIDI notes"))
        on ([&] { check (editor()->engineGain (60) > editor()->engineGain (64) && editor()->engineGain (64) > 0, where + "two MIDI notes sound, each at its velocity"); });
    on ([&] { editor()->midiSource = [] (int) { return 0; }; });
    (void) until ([&] { return ! editor()->engineSounds (60); }, "the notes to end");
    on ([&]
    {
        const auto was = w.editors().size();
        key (ew(), juce::KeyPress ('a', juce::ModifierKeys::noModifiers, 'a'));
        check (! editor()->soundingNotes().empty() || editor()->noteClipCount() > 0, where + "a computer key plays");
        key (ew(), juce::KeyPress ('e', juce::ModifierKeys::commandModifier, 0));
        check (w.editors().size() == was, where + "Command-E does not open what is selected behind the editor");
    });

    // ---- 6a. D-62: the chooser, in the place the editor has now ---------------------------------------------------------------------------
    chooserSteps (where);

    bring ([&] { return selftest::Target { &ew(), ew().pitchBoxBounds (0).toFloat().getCentre() }; });
    // ---- 6b. Command-Z in the docked editor is the editor's; Edit > Undo is the main window's ----------------------------------------------
    on ([&]
    {
        const auto step = m->organisation().undoTopId();
        const auto was = editor()->document().controller().recipe().pitch.transposeSemitones;
        const auto p = ew().pitchBoxBounds (0).getCentre();
        drag (ew(), p, p.translated (0, -8));
        ew().grabKeyboardFocus();
        key (ew(), juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 0));
        check (editor()->document().controller().recipe().pitch.transposeSemitones == was && m->organisation().undoTopId() == step, where + "Command-Z takes back the editor's last edit and nothing in the folders");
    });

    // ---- 7. a window of its own, and back; too small a main window -------------------------------------------------------------------
    if (docks)
    {
    on ([&] { if (auto* b = ew().button ("Separate window")) click (*b); });
    juce::Thread::sleep (100);
    on ([&]
    {
        check (! editor()->docked() && editor()->isVisible() && ew().getTopLevelComponent() == editor() && w.main->browser().isShowing(), "\"Separate window\" gives the editor a window; the lists are back");
        check (EditorHost::prefersWindow, "the choice is kept for the next editor");
        if (auto* b = ew().button ("Main window")) click (*b); else check (false, "the way back is offered");
    });
    juce::Thread::sleep (100);
    on ([&] { check (editor()->docked() && ! EditorHost::prefersWindow, "\"Main window\" puts it back beside the folders"); w.window->setSize (1512, 1000); });
    juce::Thread::sleep (300);
    int listsWere = 0;
    on ([&]
    {
        std::printf ("in a window 1512 wide: folder lists %d, editor %d x %d\n", w.main->sidebarView().getWidth(), w.main->editorArea().getWidth(), w.main->editorArea().getHeight());
        check (editor()->docked() && w.main->sidebarView().getWidth() < 248 && w.main->sidebarView().getWidth() >= 174 && w.main->editorArea().getWidth() >= W::dockedMinimumWidth,
               "in a window 1512 wide the folder lists become narrower and the editor stays beside them");
        snap ("save-add-5b-narrow-lists.png");
        w.window->setSize (1300, 800);
    });
    juce::Thread::sleep (300);
    on ([&]
    {
        listsWere = w.main->sidebarView().getWidth();
        check (! editor()->docked() && editor()->isVisible() && editor()->document().controller().recipe().pitch.transposeSemitones == 5,
               "the main window made smaller than the editor's smallest layout: the editor has its own window, with its edits");
        w.window->setSize (1720, 1040);
    });
    juce::Thread::sleep (300);
    on ([&] { check (listsWere == 248 && w.main->sidebarView().getWidth() == 248, "the folder lists have their width back (" + std::to_string (listsWere) + ")"); });
    }

    // ---- 7b. the window of its own: clear of the folder lists, and all of Save & Add there, the tile onto Groups too -------------------
    on ([&]
    {
        const auto display = selftest::usableDisplay();
        w.window->setTopLeftPosition (display.getPosition());
        w.window->setSize (1300, std::min (1000, display.getHeight()));       // its folders are on the display
        selftest::HeldWindows::hold (*w.window);
        const auto lists = w.main->localAreaToGlobal (juce::Rectangle<int> (0, 0, w.main->sidebarView().getRight(), w.main->getHeight()));
        const auto beside = EditorHost::placeFor (display, lists), laptop = EditorHost::placeFor ({ 0, 25, 1440, 850 }, { 0, 53, 310, 800 }), wide = EditorHost::placeFor ({ 0, 25, 1728, 1050 }, { 0, 53, 310, 950 });
        const int needed = lists.getRight() + W::dockedMinimumWidth;
        if (display.getRight() >= needed && display.getHeight() >= W::dockedMinimumHeight + 40)
            check (beside.getX() >= lists.getRight() && display.contains (beside), "a window of its own opens beside the folder lists where the display has room");
        else
        {
            cannotRun ("a window of its own opens beside the folder lists", std::to_string (needed) + " points of width and " + std::to_string (W::dockedMinimumHeight + 40) + " of height", true);
            check (beside.getWidth() >= W::dockedMinimumWidth && beside.getHeight() >= W::dockedMinimumHeight && beside.getX() == std::max (display.getX(), display.getRight() - beside.getWidth()),
                   "without that room it has its smallest whole layout, at the display's right edge or, wider than the display, from its left edge");
        }
        check (laptop.getRight() == 1440 && laptop.getWidth() == W::dockedMinimumWidth && wide.getX() == 310 && wide.getRight() == 1728,
               "on a display 1728 wide it is clear of them; on one 1440 wide it is as narrow as it can be, at the right edge, over " + std::to_string (310 - laptop.getX()) + " points of them");
        editor()->setBounds (beside);
        selftest::HeldWindows::hold (*editor());
        ew().saveAndAdd().setName ("Amen from a window");
        const auto p = ew().pitchBoxBounds (0).getCentre();
        drag (ew(), p, p.translated (0, 32));
    });
    juce::Thread::sleep (250);
    std::int64_t itemsBefore = 0;
    on ([&]
    {
        itemsBefore = itemsIn ("Breaks");
        check (ew().saveAndAdd().state().place.has_value() && ew().saveAndAdd().saveButton().isAvailable(), "in its own window: the folder used last is offered, the button waits");
        click (ew().saveAndAdd().saveButton());
        check (itemsIn ("Breaks") == itemsBefore + 1, "in its own window: Save & Add adds one");
        click (ew().saveAndAdd().undoButton());
        check (itemsIn ("Breaks") == itemsBefore, "in its own window: Undo takes it back");
        w.main->groupsPanel()->reveal (breaks);
    });
    // On a small display the editor covers the folder: it is moved aside.
    bool dragged = false;
    const bool reachable = makeRoom (breaks);
    if (! reachable) cannotRun ("from its own window the tile is dragged onto a folder in the main window", "room for the folder and the editor's tile side by side");
    else on ([&]
    {
        auto& g = *w.main->groupsPanel();
        const auto to = g.localPointToGlobal (g.rowBounds (breaks).toFloat().getCentre());
        check (! editor()->getScreenBounds().toFloat().contains (to), "(the folder's row is not under the editor's window)");
        dragTile (to);
    });
    juce::Thread::sleep (250);
    on ([&]
    {
        dragged = itemsIn ("Breaks") == itemsBefore + 1;
        if (reachable) check (dragged, "from its own window the tile is dragged onto a folder in the main window");
        if (dragged) m->undo();                                              // else it would take back an earlier step
        check (itemsIn ("Breaks") == itemsBefore, "(taken back)");
        // closed in the same moment, before the editor has looked again: the edit is in no folder now
        const auto closes = std::make_shared<bool> (false);
        if (reachable) { editor()->askToSave ([closes] (bool) { *closes = true; }); check (! *closes, "Save & Add undone in the main window: the editor asks before it closes, at once"); }
    });
    if (reachable && until ([&] { return question() != nullptr; }, "that question")) on ([&] { question()->exitModalState (0); });
    juce::Thread::sleep (200);

    if (docks) { keyboard (true); chooserSteps ("in its own window: "); on ([&] { editor()->toFront (true); w.main->groupsPanel()->reveal (breaks); }); juce::Thread::sleep (250); }

    // SV-ENG-023: the tile let go on a divider, the editor lying over the middle of the main window: the question comes to the front with the
    // keyboard in its field, answered with keys and with the mouse, and then the editor comes forward again. Nothing here helps with windows.
    check (makeRoom (divider), "(the divider and the editor's tile can both be in view)");
    for (const bool create : { false, true })
        for (const bool keys : { true, false })
        {
            const std::string how = std::string (create ? "\"Create and add\"" : "Cancel") + (keys ? " with the keyboard" : " with the mouse");
            std::int64_t versions = 0;
            juce::Thread::sleep (700);                                           // the last drag's picture, as above
            on ([&]
            {
                rowsBefore = rows();
                versions = number ("SELECT count(*) FROM virtual_samples WHERE trashed_at IS NULL");
                if (! create && keys) check (! inFront (*w.main) && inFront (ew()), "(the editor's window lies over the middle of the main window)");
                tileOntoDivider();
            });
            if (! until ([&] { return folderQuestion() != nullptr; }, "the question, for " + how)) continue;
            const bool asked = steady ([&] { auto* f = questionField(); return f != nullptr && inFront (*folderQuestion()) && f->hasKeyboardFocus (true) && w.window->getPeer()->isFocused(); }, "the question in front, with the keyboard, for " + how);
            on ([&]
            {
                if (! asked)
                {
                    auto* f = questionField(); auto* has = juce::Component::getCurrentlyFocusedComponent();
                    std::printf ("      question in front %d, field focused %d, window focused %d, editor focused %d, the keyboard is in %s\n", (int) inFront (*folderQuestion()), (int) (f != nullptr && f->hasKeyboardFocus (true)),
                                 (int) w.window->getPeer()->isFocused(), (int) editor()->getPeer()->isFocused(), has != nullptr ? typeid (*has).name() : "nothing");
                }
                check (asked && rows() == rowsBefore, "the question is in front with the keyboard in its field, and nothing is made or saved yet: " + how);
                auto& q = *folderQuestion();
                if (create) { key (q, juce::KeyPress ('a', juce::ModifierKeys::commandModifier, 0)); for (const char c : std::string ("Fi")) key (q, juce::KeyPress (c, juce::ModifierKeys::noModifiers, (juce::juce_wchar) c)); }
            });
            if (create)      // the window told late that it is in front: the keyboard goes to the window itself, and comes back to the field
            {
                // a slow system tells it a second and more after the question has opened (run 284 on GitHub's Mac)
                juce::Thread::sleep (1300);
                const auto told = juce::Time::getMillisecondCounter();
                on ([&] { w.window->grabKeyboardFocus(); });
                const bool kept = steady ([&] { auto* f = questionField(); return f != nullptr && f->hasKeyboardFocus (true); }, "the keyboard back in the question's field, for " + how);
                on ([&]
                {
                    std::printf ("the question's field kept the keyboard for 300 ms, %u ms after the window was told\n", (unsigned) (juce::Time::getMillisecondCounter() - told));
                    auto* f = questionField();
                    check (kept && f->getText() == "Fi" && f->getHighlightedRegion().isEmpty() && f->getCaretPosition() == 2, "a window told late that it is in front: the field has the keyboard again, and what was typed is as it was");
                    for (const char c : std::string ("lls")) key (*folderQuestion(), juce::KeyPress (c, juce::ModifierKeys::noModifiers, (juce::juce_wchar) c));
                });
            }
            else if (! keys) // the person clicks on the editor meanwhile: the question leaves the keyboard there
            {
                on ([&] { editor()->toFront (true); });
                juce::Thread::sleep (1300);
                on ([&]
                {
                    auto* has = juce::Component::getCurrentlyFocusedComponent();
                    const bool active = editor()->getPeer()->isFocused(), open = folderQuestion() != nullptr, inEditor = editor()->hasKeyboardFocus (true);
                    check (active && open && inEditor, "the editor clicked while the question is open keeps the keyboard"
                           + (active && open && inEditor ? std::string() : " (window " + std::to_string (active) + ", question " + std::to_string (open) + ", the keyboard is in " + (has != nullptr ? typeid (*has).name() : "nothing") + ")"));
                    w.window->toFront (true);
                });
                bring ([&]                 // the button itself: the main window also shows beside the editor (run 286)
                {
                    juce::Component* b = nullptr;
                    if (auto* q = folderQuestion()) for (auto* k : q->getChildren()) if (auto* t = dynamic_cast<juce::Button*> (k); t != nullptr && t->isVisible() && t->getButtonText() == (create ? "Create and add" : "Cancel")) b = t;
                    return selftest::Target { b };
                });
            }
            on ([&]
            {
                auto& q = *folderQuestion();
                if (keys) key (q, juce::KeyPress (create ? juce::KeyPress::returnKey : juce::KeyPress::escapeKey));
                else check (press (q, create ? "Create and add" : "Cancel"), "(" + how + ")");
            });
            const bool back = steady ([&] { return folderQuestion() == nullptr && editor() != nullptr && inFront (ew()) && editor()->getPeer()->isFocused(); }, "the editor in front again, after " + how);
            on ([&]
            {
                if (create)
                {
                    check (back && itemsIn ("Fills") == 1 && number ("SELECT count(*) FROM virtual_samples WHERE trashed_at IS NULL") == versions + 1, how + ": the folder is made with the new version in it, and the editor is in front again");
                    m->undo();
                    check (nodeId ("Fills") == 0 && number ("SELECT count(*) FROM virtual_samples WHERE trashed_at IS NULL") == versions, "(taken back)");
                }
                else check (back && rows() == rowsBefore, how + " leaves nothing: no folder, no saved version, no step to undo; the editor is in front again");
            });
        }
    juce::Thread::sleep (700);
    on ([&] { choose ("Breaks"); largest(); });
    juce::Thread::sleep (300);
    if (docks) on ([&] { if (auto* b = ew().button ("Main window")) click (*b); });
    juce::Thread::sleep (100);

    // ---- 7c. the size of the display and of the interface; going elsewhere behind the editor ------------------------------------------
    on ([&] { if (docks && ! editor()->docked()) check (false, "docked again"); w.window->setTopLeftPosition (selftest::usableDisplay().getPosition()); w.window->setSize (1920, 1170); selftest::HeldWindows::hold (*w.window); });
    juce::Thread::sleep (300);
    on ([&]
    {
        if (docks) check (editor()->docked() && w.main->sidebarView().getWidth() == 248, "at 1920 x 1170 the editor is docked beside folder lists of their own width");
        snap ("save-add-size-1920.png");
        w.main->showInGroups (nodeId ("Next Track"));
        if (docks) check (ew().refusalShown().find ("close the sample editor") != std::string::npos, "a folder chosen behind the editor: it says that the lists show it when the editor is closed");
        juce::Desktop::getInstance().setGlobalScaleFactor (1.5f);
        w.window->setBounds (w.window->getBounds().constrainedWithin (selftest::usableDisplay()));   // as MainWindow::applyInterfaceScale
    });
    juce::Thread::sleep (600);
    on ([&]
    {
        const auto r = editor()->getScreenBounds();
        std::printf ("at 150 %%: main window %d x %d, editor %s %d x %d at %d,%d, scale %.3f\n", w.window->getWidth(), w.window->getHeight(), editor()->docked() ? "docked" : "in its own window", r.getWidth(), r.getHeight(), r.getX(), r.getY(), editor()->getDesktopScaleFactor());
        check (w.main->editorArea().getWidth() >= W::dockedMinimumWidth || ! editor()->docked(), "at an interface size of 150 % it is docked only where it fits");
        // On a display lower than the smallest layout the system makes the window as tall as it can; every control must still be in it.
        const float room = (float) selftest::usableDisplay().getHeight() * juce::Desktop::getInstance().getGlobalScaleFactor() - 32;
        const bool low = ! editor()->docked() && room < (float) W::dockedMinimumHeight;
        bool inside = true;
        for (auto* c : ew().getChildren()) inside = inside && (! c->isVisible() || c->getWidth() == 0 || ew().getLocalBounds().contains (c->getBounds()));
        check (ew().isShowing() && ew().getWidth() >= W::dockedMinimumWidth && (low ? (float) ew().getHeight() * editor()->getDesktopScaleFactor() >= room && inside : ew().getHeight() >= W::dockedMinimumHeight),
               "and has its whole layout wherever it is" + (low ? " (" + std::to_string (ew().getWidth()) + " x " + std::to_string (ew().getHeight()) + " here, every control in it)" : std::string()));
        snap ("save-add-size-1920-at-150.png");
        juce::Desktop::getInstance().setGlobalScaleFactor (1.0f);
    });
    juce::Thread::sleep (600);
    on ([&] { largest(); });
    juce::Thread::sleep (300);
    if (docks) on ([&] { if (! editor()->docked()) if (auto* b = ew().button ("Main window")) click (*b); });
    juce::Thread::sleep (100);

    // ---- 8. closing and quitting with something unsaved ask ----------------------------------------------------------------------------
    int quitAnswer = -1;
    bring ([&] { return selftest::Target { &ew(), ew().pitchBoxBounds (0).toFloat().getCentre() }; });
    on ([&]
    {
        const auto p = ew().pitchBoxBounds (0).getCentre();
        drag (ew(), p, p.translated (0, -8));
        check (editor()->docked() == docks && editor()->unsaved(), docks ? "(an unsaved edit, docked)" : "(an unsaved edit)");
        EditorHost::confirmQuit ({ editor() }, [&quitAnswer] (bool q) { quitAnswer = q ? 1 : 0; });
    });
    if (until ([&] { return question() != nullptr; }, "the question")) on ([&] { check (question()->getName() == "Save changes?", "quitting with an unsaved edit asks"); question()->exitModalState (0); });
    (void) until ([&] { return quitAnswer != -1; }, "the answer");
    on ([&] { check (quitAnswer == 0 && editor() != nullptr && editor()->docked() == docks, "Cancel keeps the app and the editor"); });

    // ---- 9. "Show it there" --------------------------------------------------------------------------------------------------------------
    on ([&] { ew().saveAndAdd().setName ("Amen third"); click (ew().saveAndAdd().saveButton()); });
    on ([&] { check (itemsIn ("Breaks") == 3 && ew().saveAndAdd().showButton().isVisible(), "saved into the folder used last, which was offered"); click (ew().saveAndAdd().showButton()); });
    if (until ([&] { const AppModel::ListScope here (*m, G); return w.editors().empty() == docks && rowNamed (G, "Amen third", true) >= 0 && ! m->selection().empty(); }, "the folder's list with a sample chosen"))
        on ([&]
        {
            const AppModel::ListScope here (*m, G);
            const auto r = m->identityAt (rowNamed (G, "Amen third", true));
            check (w.main->groupsBrowser().isShowing() && m->selection().size() == 1 && r && m->selection().contains (*r), docks ? "\"Show it there\": the editor closes, the folder shows below, the new sample is chosen"
                                                                                                                                     : "\"Show it there\": the main window comes forward, the folder shows below, the new sample is chosen; the editor keeps its window");
            snap ("save-add-6-shown.png");
        });
    if (! docks)
    {
        const bool forward = steady ([&] { return selftest::placeOn (w.main->groupsBrowser()).has_value(); }, "the main window to come forward");
        on ([&]
        {
            auto& b = w.main->groupsBrowser();
            if (! forward) std::printf ("%s", selftest::windowsAt (b.localPointToGlobal (b.getLocalBounds().toFloat().getCentre()), w.window.get()).text.c_str());
            check (forward, "(the folder's list is not under the editor)");
            if (editor() != nullptr) editor()->closeButtonPressed();
        });
    }
    (void) until ([&] { return w.editors().empty(); }, "the editor to close");
    keyboard (false);

    // ---- 10. the original beside them, dragged from the library ----------------------------------------------------------------------
    bring ([&] { return selftest::Target { &list (L), inView (list (L), rowNamed (L, "Think_172", false)) }; });
    on ([&]
    {
        auto& from = w.main->browser();
        auto& to = w.main->groupsBrowser();
        drag (from, inView (from, rowNamed (L, "Think_172", false)), from.getLocalPoint (&to, to.getLocalBounds().toFloat().getCentre()));
    });
    juce::Thread::sleep (200);
    on ([&] { check (itemsIn ("Breaks") == 4 && number ("SELECT count(*) FROM collection_items WHERE sample_id IS NOT NULL") == 1, "an original dragged from the library lies beside the edited versions"); });

    // ---- 11. the app quit and started again; the version reopened as it was ------------------------------------------------------------
    on ([&] { stop(); start(); largest(); });
    keyboard (false);
    settle();
    on ([&] { w.main->showInGroups (nodeId ("Breaks")); });
    if (! until ([&] { return rowNamed (G, "Amen 2 bars up 3", true) >= 0; }, "the folder after the restart")) return;
    bring ([&] { return selftest::Target { &list (G), inView (list (G), rowNamed (G, "Amen 2 bars up 3", true)) }; });
    on ([&] { doubleClickRow (G, rowNamed (G, "Amen 2 bars up 3", true)); });
    if (! until ([&] { return editor() != nullptr; }, "the version's editor")) return;
    on ([&]
    {
        check (editor()->document().virtualSample() && editor()->document().virtualSample()->name == "Amen 2 bars up 3" && recipe::recipeHash (editor()->document().controller().recipe()) == savedHash,
               "after a restart a double-click on the edited sample opens it with its own recipe");
        ew().transportView().onPlay (true);
    });
    if (until ([&] { return editor()->transportPlaying(); }, "it to play")) on ([&] { check (! editor()->transportPlaysOriginal(), "it is heard processed"); snap ("save-add-7-reopened.png"); });
    on ([&] { editor()->closeButtonPressed(); });
    (void) until ([&] { return w.editors().empty(); }, "the editor to close");
    bring ([&] { return selftest::Target { &list (L), inView (list (L), rowNamed (L, "Amen_170", false)) }; });
    on ([&] { doubleClickRow (L, rowNamed (L, "Amen_170", false)); });
    if (until ([&] { return editor() != nullptr; }, "the original's editor"))
        on ([&]
        {
            check (! editor()->document().virtualSample() && ew().content().variations.size() == 3, "the original opens as a new edit, with its three versions named");
            click (ew(), ew().variationBounds (0).getCentre());
        });
    if (until ([&] { return editor() != nullptr && editor()->document().virtualSample(); }, "the version clicked"))
        on ([&] { check (w.editors().size() == 1, "a click on a version's name opens it in place of the untouched new edit"); editor()->closeButtonPressed(); });
    (void) until ([&] { return w.editors().empty(); }, "the editor to close");

    // ---- 11b. SV-ENG-022: on any display, at 100 % and 150 %, a window of its own has its smallest whole layout, and its title bar in view ----
    on ([&]
    {
        const auto small = EditorHost::heldOn ({ 0, 23, 1024, 677 }, { 700, -50, 900, 500 }), laptop = EditorHost::heldOn ({ 0, 25, 1512, 919 }, { 900, 500, 1400, 1000 }), wide = EditorHost::heldOn ({ 0, 25, 1920, 1100 }, { 200, 100, 1400, 900 });
        check (small == juce::Rectangle<int> (0, 55, W::dockedMinimumWidth, W::dockedMinimumHeight) && laptop == juce::Rectangle<int> (112, 57, 1400, 887) && wide == juce::Rectangle<int> (200, 100, 1400, 900),
               "the one rule: larger than a small display from its top left corner, made to fit a laptop's, left alone where it fits");
    });
    {
        std::unique_ptr<EditorHost> own;
        bool opened = false;
        const auto amen = [&] { return number ("SELECT id FROM sample_files WHERE filename = 'Amen_170.wav'"); };
        auto held = [&] (const std::string& how)
        {
            juce::Thread::sleep (600);
            on ([&]
            {
                if (own == nullptr) { check (false, how + ": an editor"); return; }
                const float global = juce::Desktop::getInstance().getGlobalScaleFactor(), scale = own->getDesktopScaleFactor();
                const auto user = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userBounds.toFloat();
                const auto d = (user * (global / scale)).toNearestInt();
                const auto b = own->getBounds();
                // the system's own limit on a low display (GitHub's Mac): as tall as it can be, every control in it
                const float tall = (float) selftest::usableDisplay().getHeight() * global - 32;
                bool inside = true;
                auto& e = own->editorWindow();
                for (auto* c : e.getChildren()) inside = inside && (! c->isVisible() || c->getWidth() == 0 || e.getLocalBounds().contains (c->getBounds()));
                const bool whole = b.getWidth() >= W::dockedMinimumWidth && (b.getHeight() >= W::dockedMinimumHeight || (tall < (float) W::dockedMinimumHeight && (float) b.getHeight() * scale >= tall)) && inside;
                const bool title = b.getX() >= d.getX() && b.getX() + 80 <= d.getRight() && b.getY() - 28 >= d.getY() && b.getY() < d.getBottom();
                const bool fits = (d.getWidth() < W::dockedMinimumWidth || b.getRight() <= d.getRight() + 1) && (d.getHeight() - 32 < W::dockedMinimumHeight || b.getBottom() <= d.getBottom() + 1);
                check (whole && title && fits && std::abs (scale - EditorHost::scaleFor (global, user.getWidth() * global, user.getHeight() * global)) < 1e-4f,
                       how + ": " + b.toString().toStdString() + " on a display of " + d.toString().toStdString() + " (scale " + std::to_string (scale) + "): its whole layout, its title bar and Close in view, inside where that fits");
            });
        };
        const auto placeWas = EditorHost::windowPlace;
        for (const float scale : { 1.0f, 1.5f })
        {
            const std::string percent = std::to_string ((int) std::lround (scale * 100)) + " %";
            on ([&]
            {
                juce::Desktop::getInstance().setGlobalScaleFactor (scale);
                const auto u = selftest::usableDisplay();
                EditorHost::windowPlace = { u.getRight() - 100, u.getY() - 60, 1500, 1000 };      // as from a larger display
                opened = false;
                EditorHost::openAsync (*m, amen(), [&] (std::unique_ptr<EditorHost> h, std::string) { own = std::move (h); opened = true; });
            });
            (void) until ([&] { return opened; }, "an editor at " + percent);
            held ("opened at a place chosen earlier, at " + percent);
            on ([&] { juce::Desktop::getInstance().setGlobalScaleFactor (scale > 1.0f ? 1.0f : 1.5f); });
            held (scale > 1.0f ? "open while the interface goes back to 100 %" : "open while the interface goes to 150 %");
            on ([&] { own.reset(); juce::Desktop::getInstance().setGlobalScaleFactor (1.0f); });
        }
        on ([&] { EditorHost::windowPlace = placeWas; largest(); });
        juce::Thread::sleep (300);
    }

    // ---- 12. exported in a pack beside the original ---------------------------------------------------------------------------------------
    ExportSheet* sheet = nullptr;
    on ([&]
    {
        exp::ExportScope scope;
        scope.kind = exp::ExportScope::Kind::node;
        scope.node = { nodeId ("Breaks") };
        scope.label = "Breaks";
        sheet = w.showExport (scope);
        sheet->setDestination (out / "exports");
    });
    if (! until ([&] { return ! sheet->planning() && sheet->prepared() != nullptr; }, "the export's checks")) return;
    on ([&]
    {
        std::string why;
        for (const auto& b : sheet->prepared()->blockers) why += "\n      " + b;
        check (sheet->prepared()->canExport() && sheet->prepared()->copies == 1 && sheet->prepared()->renders == 3, "the pack holds one original, copied, and three edited samples, rendered" + why);
        sheet->pressExport();
    });
    if (! until ([&] { return ! sheet->running() && sheet->outcome().has_value(); }, "the export", 60000)) return;
    on ([&]
    {
        check (sheet->outcome()->report.state == exp::JobState::completed, "the pack is written and read back");
        fs::path edited, copied;
        for (const auto& e : fs::recursive_directory_iterator (out / "exports"))
        {
            if (e.path().filename() == "Amen 2 bars up 3.wav") edited = e.path();
            if (e.path().filename() == "Think_172.wav") copied = e.path();
        }
        const auto h = edited.empty() ? Heard() : readWav (bytesOf (edited));
        const double expected = (double) number ("SELECT out_duration_ms FROM virtual_samples WHERE name = 'Amen 2 bars up 3'") * rate / 1000.0;
        std::printf ("exported: %lld frames, %d channels, peak %.3f; two bars at +3 semitones: %.0f\n", (long long) h.frames, h.channels, h.peak, 2.0 * bar / std::pow (2.0, 3 / 12.0));
        check (h.channels == 2 && std::abs ((double) h.frames - expected) < 50 && std::abs ((double) h.frames - 2.0 * bar / std::pow (2.0, 3 / 12.0)) < 1100 && h.peak > 0.2, "the edited sample is written cropped and repitched");
        check (! copied.empty() && bytesOf (copied) == otherBefore, "the original in the pack is a copy, byte for byte");
        check (bytesOf (file) == before && bytesOf (other) == otherBefore, "the library's own files are unchanged, byte for byte");
        sheet->close();
    });

    // ---- 12b. the edited samples' own waveforms, in the lists and in the strip ---------------------------------------------------------
    fs::path exportedEdit;
    for (const auto& e : fs::recursive_directory_iterator (out / "exports")) if (e.path().filename() == "Amen 2 bars up 3.wav") exportedEdit = e.path();
    on ([&]
    {
        for (const auto l : { L, G }) { const AppModel::ListScope here (*m, l); m->setView (View::grid); }
        w.main->showInGroups (nodeId ("Breaks"));
    });
    if (until ([&] { return waveOf (G, "Amen 2 bars up 3.").levels != nullptr && waveOf (G, "Amen third").levels != nullptr; }, "the edited samples' waveforms"))
        on ([&]
        {
            const auto file = readWav (bytesOf (exportedEdit));
            const auto levels = waveOf (G, "Amen 2 bars up 3.").levels;
            double worst = 0;
            const int wrong = wrongColumns (*levels, file, worst);
            std::printf ("drawn against the exported file: %lld and %lld frames, %d of 1340 columns off by more than a pixel and a half, the worst by %.2f px\n", (long long) levels->frames, (long long) file.frames, wrong, worst);
            check (wrong == 0, "the drawn waveform of the edited sample has the peaks of its exported file, column by column, both channels");
            const auto original = rowOf (L, "Amen_170", false);
            const auto source = readWav (before);
            double other2 = 0;
            check (levels->frames != source.frames && wrongColumns (*levels, source, other2) != 0, "and is not its original's");
            check (Rack::lineBelow (*m, rowOf (G, "Amen 2 bars up 3.", true), true) == juce::String::fromUTF8 ("Edited from Amen_170.wav. The original is never changed. Edit it in the sample editor (\xE2\x8C\x98" "E)."),
                   "the strip says what it was made from: " + Rack::lineBelow (*m, rowOf (G, "Amen 2 bars up 3.", true), true).toStdString());
            check (Rack::lineBelow (*m, original, true) == juce::String::fromUTF8 ("Original (never modified). Edit it in the sample editor (\xE2\x8C\x98" "E)."), "an original keeps the approved line");
            clock += 2000;
            click (list (G), list (G).boundsOfRow (rowNamed (G, "Amen 2 bars up 3.", true)).getCentre());
        });
    juce::Thread::sleep (300);
    on ([&] { snap ("save-add-8-edited-waves.png"); });

    // a new version: its waveform in both lists, and the one before does not come back
    on ([&]
    {
        const AppModel::ListScope here (*m, L);
        m->setSource (sourceOfNode (*m, nodeId ("Breaks")));
        w.main->refreshAll();
    });
    float peakBefore = 0;
    const auto peakOf = [&] (ListId l)
    {
        const auto e = waveOf (l, "Amen 2 bars up 3.");
        if (e.levels == nullptr) return 0.0f;
        std::vector<waveform::Levels::Column> env;
        e.levels->envelope (0, e.levels->frames, 1, -1, env);
        return std::max (env[0].max, -env[0].min);
    };
    (void) until ([&] { peakBefore = peakOf (G); return peakBefore > 0 && peakOf (L) == peakBefore; }, "the same waveform in both lists");
    on ([&] { doubleClickRow (G, rowNamed (G, "Amen 2 bars up 3.", true)); });
    if (until ([&] { return editor() != nullptr; }, "the version's editor"))
    {
        on ([&]
        {
            if (ew().onEvent) for (const char* db : { "-3", "-6", "-12" }) { ew().onEvent ({ "gain", 0, 0, db }); (void) editor()->saveNow(); }      // three versions, one straight after the other
            editor()->closeButtonPressed();
        });
        (void) until ([&] { return w.editors().empty(); }, "the editor to close");
        const float expected = peakBefore * std::pow (10.0f, -12.0f / 20.0f);
        if (until ([&] { return std::abs (peakOf (G) - expected) < 0.002f && std::abs (peakOf (L) - expected) < 0.002f; }, "the new version's waveform in both lists"))
        {
            juce::Thread::sleep (800);
            on ([&] { check (std::abs (peakOf (G) - expected) < 0.002f && std::abs (peakOf (L) - expected) < 0.002f, "a new version shows its own waveform in both lists, and no earlier one comes back (peak "
                             + std::to_string (peakBefore) + ", now " + std::to_string (peakOf (G)) + ")"); });
        }
    }

    // a source that is not there, and an edit that cannot be rendered: said, not drawn as something else
    const auto addEdit = [&] (const std::string& name, const std::function<void (recipe::Recipe&)>& change)
    {
        m->organise ("self-test", [&]() -> Result<void>
        {
            return m->organisation().batch ("an edit", [&]() -> Result<void>
            {
                editor::RecipeStore store (m->database());
                // of the other break, whose sound no edit has needed yet: the one decoded last is still in memory, and is drawn without its file
                auto s = m->database().prepare ("SELECT uuid, lower(hex(audio_hash)), sample_rate, channels, frames, id FROM sample_files WHERE filename = 'Think_172.wav'");
                if (! s.step()) return Error { "not_found", "no Think_172.wav" };
                auto r = recipe::makeNeutral ({ s.text (0), contracts::hashText (s.text (1)), s.int64 (2), s.int64 (3), s.int64 (4) });
                change (r);
                auto v = store.create (s.int64 (5), name, r);
                if (! v) return v.error();
                auto a = m->organisation().addItems (virt::NodeId { nodeId ("Breaks") }, { { virt::ItemRef::Kind::virtualSample, v->id } });
                if (! a) return a.error();
                return {};
            });
        });
    };
    const auto away = out / "library" / "Breaks" / "moved away";
    on ([&]
    {
        std::error_code ec;
        fs::rename (other, away, ec);
        addEdit ("Without its source", [] (recipe::Recipe& r) { r.level.gainDb = -1.5; });
        addEdit ("Fade too long", [] (recipe::Recipe& r) { r.envelope.fadeOut.frames = 10000000; });
    });
    if (until ([&] { return waveOf (G, "Without its source").note.find ("not available") != std::string::npos; }, "the words for a source that is away"))
        on ([&]
        {
            const auto a = waveOf (G, "Without its source"), f = waveOf (G, "Fade too long");
            check (a.levels == nullptr && a.note == "No waveform: its source file is not available", "a source that is not there: " + a.note);
            check (f.levels == nullptr && f.note.rfind ("This edit cannot be drawn: The fade out (", 0) == 0, "an edit that cannot be rendered: " + f.note);
            const auto tile = list (G).boundsOfRow (0).reduced (12, 10);        // the waveform's place in a tile is as wide as this and 64 px high
            for (const auto& e : { a, f })
            {
                const auto words = waveNoteLayout (juce::String::fromUTF8 (e.note.c_str()), (float) tile.getWidth(), col (C::ink2));
                check (words.getHeight() <= theme().size (S::tileWaveHeight), "all of it is read in a tile, over " + std::to_string (words.getNumLines()) + " lines");
            }
            list (G).setScrollPosition (100000);                              // the second row of tiles in full
            snap ("save-add-9-no-waveform.png");
            list (G).setScrollPosition (0);
            std::error_code ec;
            fs::rename (away, other, ec);
            check (bytesOf (other) == otherBefore, "(the source is back, unchanged)");
        });

    // 3,000 edits in one folder: only what is in view is rendered, one at a time, and what is urgent goes first
    std::int64_t many = 0;
    waveform::Counters was;
    on ([&]
    {
        m->organise ("self-test", [&]() -> Result<void>
        {
            auto& org = m->organisation();
            return org.batch ("3,000 edits", [&]() -> Result<void>
            {
                virt::NewNode n;
                n.kind = virt::NodeKind::folder;
                n.name = "Many edits";
                n.parent = virt::NodeId { nodeId ("Next Track") };
                auto folder = org.create (n);
                if (! folder) return folder.error();
                many = folder->value;
                editor::RecipeStore store (m->database());
                auto of = store.recipe (number ("SELECT recipe_id FROM virtual_samples WHERE name = 'Amen third'"));
                if (! of) return of.error();
                const auto source = number ("SELECT id FROM sample_files WHERE filename = 'Amen_170.wav'");
                std::vector<virt::ItemRef> refs;
                for (int i = 0; i < 3000; ++i)
                {
                    of->level.gainDb = -3.0 - 0.001 * i;
                    auto v = store.create (source, "Edit " + std::to_string (10000 + i), *of);
                    if (! v) return v.error();
                    refs.push_back ({ virt::ItemRef::Kind::virtualSample, v->id });
                }
                auto a = org.addItems (*folder, refs);
                if (! a) return a.error();
                return {};
            });
        });
        const AppModel::ListScope here (*m, L);
        m->setSource (Source());
    });
    (void) until ([&] { return m->waitForWaveforms (0); }, "earlier waveforms");
    on ([&]
    {
        was = m->waveformCounters();
        m->startUrgent ([] { juce::Thread::sleep (900); });                  // as a sound being made for the ear or the editor
        w.main->showInGroups (many);
    });
    (void) until ([&] { const AppModel::ListScope here (*m, G); return m->resultCount() == 3000; }, "3,000 edits listed");
    juce::Thread::sleep (300);
    int inView = 0;
    on ([&]
    {
        check (m->waveformCounters().renders == was.renders, "while something urgent is made, no waveform is rendered");
        auto& b = list (G);
        const auto area = b.getLocalBounds().toFloat();
        for (int i = 0; i < 3000; ++i) if (b.boundsOfRow (i).intersects (area)) ++inView;
    });
    (void) until ([&] { return m->waveformCounters().renders > was.renders; }, "the first of them");
    (void) until ([&] { return m->waitForWaveforms (0); }, "what is in view", 120000);
    std::int64_t atRest = 0;
    on ([&]
    {
        atRest = m->waveformCounters().renders - was.renders;
        std::printf ("3,000 edits: %d rows in view, %lld rendered\n", inView, (long long) atRest);
        check (atRest > 0 && atRest <= inView, "a folder of 3,000 edits renders only what is in view (" + std::to_string (atRest) + " of " + std::to_string (inView) + " rows)");
        snap ("save-add-10-many-edits.png");
    });
    double longest = 0;
    for (int step = 1; step <= 12; ++step)                                   // scrolled through fast
    {
        on ([&]
        {
            const auto t = juce::Time::getMillisecondCounterHiRes();
            list (G).setScrollPosition (4000.0 * step);
            (void) list (G).createComponentSnapshot (list (G).getLocalBounds());
            longest = std::max (longest, juce::Time::getMillisecondCounterHiRes() - t);
        });
        juce::Thread::sleep (40);
    }
    (void) until ([&] { return m->waitForWaveforms (0); }, "the place scrolled to", 120000);
    on ([&]
    {
        const auto now = m->waveformCounters();
        std::printf ("scrolled through: %lld rendered in all, %lld dropped, the longest scroll and paint %.1f ms\n", (long long) (now.renders - was.renders), (long long) (now.rendersDropped - was.rendersDropped), longest);
        check (now.rendersDropped > was.rendersDropped, "what was scrolled past before its turn is dropped");
        check (longest < 50, "scrolling and painting never hold the message thread for 50 ms (this machine, this build)");
        check (now.interfaceThreadDiskOrDecode == 0, "nothing was read or decoded on the message thread");
    });
    // the same without the speed of the machine in it: nothing can be rendered while the list is scrolled through; then only what is in view is
    int asked = 0, last = 0;
    on ([&]
    {
        was = m->waveformCounters();
        m->startUrgent ([] { juce::Thread::sleep (1500); });
        const juce::Rectangle<float> area = list (G).getLocalBounds().toFloat();
        std::set<int> passed;
        for (int step = 1; step <= 12; ++step)
        {
            list (G).setScrollPosition (60000.0 + 4000.0 * step);
            (void) list (G).createComponentSnapshot (list (G).getLocalBounds());
            last = 0;
            for (int i = 0; i < 3000; ++i) if (list (G).boundsOfRow (i).intersects (area)) { ++last; passed.insert (i); }
        }
        asked = (int) passed.size();
    });
    (void) until ([&] { return m->waveformCounters().renders > was.renders; }, "the place scrolled to");
    (void) until ([&] { return m->waitForWaveforms (0); }, "all of it", 120000);
    on ([&]
    {
        const auto now = m->waveformCounters();
        std::printf ("scrolled past %d rows while nothing could be rendered: %lld rendered, %lld dropped, %d in view at the end\n", asked, (long long) (now.renders - was.renders), (long long) (now.rendersDropped - was.rendersDropped), last);
        check (now.renders - was.renders > 0 && now.renders - was.renders <= last && now.rendersDropped - was.rendersDropped >= 11 * 4, "what was scrolled past is dropped, not rendered: of twelve places, each with four tiles or more, only the last one's are");
        m->undo();                                                           // the folder of 3,000 goes again, on a worker: no other change is taken meanwhile
    });
    (void) until ([&] { return ! m->organisationJobRunning(); }, "the folder of 3,000 undone", 120000);
    on ([&] { check (nodeId ("Many edits") == 0, "the folder of 3,000 edits is undone"); });

    // the window comparison, with the numbers of run 284: a window larger than the display is cut by the system at a height JUCE does not know of
    on ([&]
    {
        using R = juce::Rectangle<float>;
        using selftest::sameWindow;
        check (sameWindow ({ 0, 63, 1720, 1040 }, { 0, 31, 1720, 760 }, 708), "the main window, larger than a small display, is known by its content's place and width");
        check (sameWindow ({ 0, 63, 1300, 728 }, { 0, 31, 1300, 760 }, 708) && sameWindow ({ 313, 198, 260, 180 }, { 313, 198, 260, 180 }, 708), "one that fits is known by its bottom edge");
        const R content (0, 63, 1300, 600);                               // on the display whole: its height must agree
        check (! sameWindow (content, { 0, 31, 1300, 760 }, 708) && ! sameWindow ({ 0, 63, 1720, 1040 }, { 0, 31, 1300, 760 }, 708) && ! sameWindow ({ 0, 263, 1720, 1040 }, { 0, 31, 1720, 760 }, 708)
               && ! sameWindow ({ 40, 63, 1720, 1040 }, { 0, 31, 1720, 760 }, 708), "another height, width or place is another window");
    });

    // ---- 13. with 5,000 folders the list of places stays quick: the message thread is never held for 50 ms ---------------------------
    // As a system's alert would: something that stays in front lies over the row. The window is moved, and the mouse reaches it.
    {
        std::unique_ptr<juce::Component> alert;
        const auto row = [&] { return selftest::Target { &list (L), this->inView (list (L), rowNamed (L, "Amen_170", false)) }; };
        bring (row);
        on ([&]
        {
            const auto t = row();
            const auto at = t.c->localPointToGlobal (*t.at).toInt();
            alert = std::make_unique<juce::Component> ("something that stays in front");
            alert->setAlwaysOnTop (true);
            alert->setBounds (at.x - 130, at.y - 90, 260, 180);
            alert->addToDesktop (juce::ComponentPeer::windowIgnoresKeyPresses);
            alert->setVisible (true);
        });
        const auto reachesRow = [&] { const auto t = row(); return selftest::reached (*w.window, w.window->getLocalPoint (t.c, *t.at)); };
        const bool covered = steady ([&] { return ! reachesRow(); }, "something in front of the row");
        juce::Point<int> placeWas;
        on ([&] { check (covered, "(a row lies under something that stays in front)"); placeWas = w.window->getPosition(); });
        bring (row);
        const bool aside = steady (reachesRow, "the row beside it");
        on ([&] { check (aside, "the window is moved aside from it, and the mouse reaches the row"); alert.reset(); w.window->setTopLeftPosition (placeWas); });
        const bool gone = steady (reachesRow, "the row again where it was");
        on ([&] { check (gone, "(taken away again, nothing lies over the row)"); });
    }
    keyboard (false);
    bring ([&] { return selftest::Target { &list (L), this->inView (list (L), rowNamed (L, "Amen_170", false)) }; });
    on ([&]
    {
        auto& org = m->organisation();
        const bool made = m->organise ("self-test", [&]() -> Result<void>
        {
            return org.batch ("many folders", [&]() -> Result<void>
            {
                for (int d = 0; d < 50; ++d)
                {
                    virt::NewNode n;
                    n.kind = virt::NodeKind::group;
                    n.name = "Divider " + std::to_string (d + 1);
                    auto parent = org.create (n);
                    if (! parent) return parent.error();
                    for (int i = 0; i < 100; ++i)
                    {
                        virt::NewNode f;
                        f.kind = virt::NodeKind::folder;
                        f.name = "Folder " + std::to_string (d * 100 + i + 1);
                        f.parent = *parent;
                        if (auto r = org.create (f); ! r) return r.error();
                    }
                }
                return {};
            });
        });
        check (made, "5,000 folders in 50 dividers are made");
    });
    settle();                                                                // the click in a step of its own, after the system has caught up
    bring ([&] { return selftest::Target { &list (L), this->inView (list (L), rowNamed (L, "Amen_170", false)) }; });
    on ([&] { doubleClickRow (L, rowNamed (L, "Amen_170", false)); });
    if (until ([&] { return editor() != nullptr; }, "the editor beside 5,000 folders"))
        on ([&]
        {
            double worst = 0;
            auto timed = [&] (const char* what, const std::function<void()>& f, bool counts = true)
            {
                const auto t = juce::Time::getMillisecondCounterHiRes();
                f();
                const auto ms = juce::Time::getMillisecondCounterHiRes() - t;
                if (counts) worst = std::max (worst, ms);
                std::printf ("5,000 folders: %s %.1f ms\n", what, ms);
            };
            auto& p = ew().placePicker();
            timed ("the list opens in", [&] { ew().openPlacePicker(); });
            timed ("a letter typed (\"f\")", [&] { (void) p.rowsFor ("f"); });
            timed ("two words (\"divider 4777\")", [&] { (void) p.rowsFor ("divider 4777"); });
            timed ("a painted frame of the list", [&] { (void) p.createComponentSnapshot (p.getLocalBounds()); });
            const auto found = p.rowsFor ("divider 4777");
            check (std::any_of (found.begin(), found.end(), [] (const auto& r) { return r.kind == Picker::Row::Kind::place && r.text == "Folder 4777"; }), "one of 5,000 folders is found by its divider's word and its own number");
            // the same as a person does it: typed, scrolled with the wheel to the end, opened and closed
            // each key with what it leads to: the chooser reads the rows for what is typed before it takes the next key, at the latest
            double slowestKey = 0;
            auto keyTimed = [&] (juce::KeyPress k)
            {
                const auto t = juce::Time::getMillisecondCounterHiRes();
                key (p, k);
                p.searchField().onTextChange();
                slowestKey = std::max (slowestKey, juce::Time::getMillisecondCounterHiRes() - t);
            };
            for (const char c : std::string ("divider 4777")) keyTimed (juce::KeyPress (c, juce::ModifierKeys::noModifiers, (juce::juce_wchar) c));
            key (p, juce::KeyPress (juce::KeyPress::pageDownKey));
            check (p.chosenPath() == "Divider 48 \u203a Folder 4777", "typed, it is highlighted: " + p.chosenPath());
            for (int i = 0; i < 12; ++i) keyTimed (juce::KeyPress (juce::KeyPress::backspaceKey));
            check (p.searchField().isEmpty() && p.rows().size() > 5000, "(the search taken back, key by key)");
            std::printf ("5,000 folders: the slowest of 24 keys in the search field %.1f ms\n", slowestKey);
            worst = std::max (worst, slowestKey);
            juce::MouseWheelDetails wheel {};
            wheel.deltaY = -40;
            int seenLast = 0;
            timed ("scrolled by the wheel and painted, 60 times", [&]
            {
                double slowest = 0;
                for (int i = 0; i < 60; ++i)
                {
                    const auto t = juce::Time::getMillisecondCounterHiRes();
                    p.mouseWheelMove (juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), p.listArea().getCentre().toFloat(), {}, 0.f, 0.f, 0.f, 0.f, 0.f, &p, &p, juce::Time::getCurrentTime(), {}, juce::Time::getCurrentTime(), 1, false), wheel);
                    (void) p.createComponentSnapshot (p.getLocalBounds());
                    slowest = std::max (slowest, juce::Time::getMillisecondCounterHiRes() - t);
                }
                std::printf ("5,000 folders: one wheel step with its painting takes %.1f ms at most\n", slowest);
                check (slowest < 50, "no step of the wheel takes 50 ms (this machine, this build)");
                worst = std::max (worst, slowest);
                for (int i = 0; i < (int) p.rows().size(); ++i) if (p.listArea().intersects (p.rowBounds (i))) seenLast = i;
            }, false);
            check (seenLast == (int) p.rows().size() - 1, "the wheel reaches the last row");
            timed ("a divider closed and opened", [&] { const int d = inTree ("Divider 25"); p.choose (d); p.choose (d); });
            check (worst < 50, "no step of it takes 50 ms (this machine, this build)");
            p.dismiss();
        });
    // ---- 14. D-62: the editor closed with a folder planned in the chooser, and with one in the section: nothing is left -------------------
    std::string rowsAtClose;
    on ([&]
    {
        rowsAtClose = everything();
        editor()->chooseNewFolder (nodeId ("Divider 7"), { "Never made" });
        ew().openPlacePicker();
        auto& p = ew().placePicker();
        key (p, juce::KeyPress ('N', juce::ModifierKeys (juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier), 0));
        typeKeys (p, "Nor this");
        key (p, juce::KeyPress (juce::KeyPress::returnKey));
        check (p.chosenPath() == "Divider 7 \u203a Never made \u203a Nor this", "a folder planned in the section, and one more in the chooser: " + p.chosenPath());
        editor()->closeButtonPressed();
    });
    (void) until ([&] { return w.editors().empty(); }, "the editor to close");
    on ([&] { check (everything() == rowsAtClose && nodeId ("Never made") == 0, "the editor closed: no folder, no edited sample, no reference, no step"); });
    on ([&] { stop(); });
}

SaveAndAddSelfTest::SaveAndAddSelfTest (fs::path out, MakeWindow make, std::function<void (int)> done) : impl (std::make_unique<Impl>())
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

SaveAndAddSelfTest::~SaveAndAddSelfTest()
{
    impl->stopping = true;
    if (impl->worker.joinable()) impl->worker.join();
    impl->stop();
}

} // namespace sv::gui
