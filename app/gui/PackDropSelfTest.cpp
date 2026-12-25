#include "PackDropSelfTest.h"
#include "AppModel.h"
#include "ExportSheets.h"
#include "GroupsPanel.h"
#include "LibraryDrop.h"
#include "MainComponent.h"
#include "SelfTestWindow.h"
#include "StallMonitor.h"
#include "Theme.h"
#include "sv/core/Hash.h"
#include "sv/core/Json.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include "sv/editor/RecipeStore.h"
#include "sv/recipe/Recipe.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/virtual/Organiser.h"
#include <cmath>
#include <cstdio>
#include <deque>
#include <fstream>
#include <iterator>
#include <map>
#include <set>

namespace sv::gui {
namespace fs = std::filesystem;
namespace ex = sv::exp;

struct PackDropSelfTest::Impl final : private juce::Timer
{
    struct Window final : juce::DocumentWindow
    {
        Window() : juce::DocumentWindow ("SONIC-VAULT", theme().colour (C::panel), 0) { setUsingNativeTitleBar (true); }
        void closeButtonPressed() override {}
    };

    Impl (const juce::StringArray& args, std::function<void (int)> finish) : done (std::move (finish))
    {
        auto value = [&] (const char* n) { const int i = args.indexOf (n); return i >= 0 && i + 1 < args.size() ? args[i + 1].toStdString() : std::string(); };
        out = fs::absolute (utf8ToPath (value ("--pack-drop-selftest")));
        fs::create_directories (out);
        AppModel::Options o;
        o.database = value ("--db");
        o.peaks = value ("--peaks");
        o.audio = false;
        o.simulatedAudio = true;
        o.watchFolders = false;
        o.autoUpdate = false;
        model = std::make_unique<AppModel> (o);
        model->setOrganisationSidebar (true);
        exports = std::make_unique<ExportHost> (*model);
        content = std::make_unique<MainComponent> (*model);
        content->setSize (1440, 900);
        window = std::make_unique<Window>();
        window->setContentNonOwned (content.get(), true);
        window->setTopLeftPosition (selftest::usableDisplay().getPosition());
        window->setVisible (true);
        plan();
        startTimer (20);
    }
    ~Impl() override { stopTimer(); if (sheet != nullptr) delete sheet.getComponent(); window.reset(); content.reset(); exports.reset(); model.reset(); }

    // ---- harness
    void now (std::function<void()> f) { steps.push_back ({ {}, [f = std::move (f)] { f(); return true; }, 0 }); }
    void until (std::string what, std::function<bool()> f, int seconds = 30) { steps.push_back ({ std::move (what), std::move (f), seconds * 1000 }); }
    /** What the next step presses is brought under the mouse first, in a step of its own. */
    void bring (std::function<juce::Component*()> what)
    {
        until ("its place to be in view", [this, what, b = std::make_shared<selftest::Bring>()]
        {
            if (b->ask ({ what() }) != selftest::Bring::State::done) return false;
            if (! b->leftover.empty()) check (false, b->leftover);
            return true;
        });
    }
    /** The same for a place on a component, which the window draws itself. */
    void bringPlace (std::function<selftest::Target()> what)
    {
        until ("its place to be in view", [this, what, b = std::make_shared<selftest::Bring>()]
        {
            if (b->ask (what()) != selftest::Bring::State::done) return false;
            if (! b->leftover.empty()) check (false, b->leftover);
            return true;
        });
    }
    void bringName() { bring ([this]() -> juce::Component* { return sheet != nullptr ? &sheet->packNameField() : nullptr; }); }
    void pause (int ms) { until ("time", [this, ms] { return juce::Time::getMillisecondCounter() - began > (juce::uint32) ms; }); }
    void check (bool ok, const std::string& what)
    {
        std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
        std::fflush (stdout);
        ++checks;
        if (! ok) ++failures;
    }
    void timerCallback() override
    {
        if (steps.empty())
        {
            stopTimer();
            std::printf ("pack and drop self-test: %d of %d checks passed\n", checks - failures, checks);
            std::fflush (stdout);
            juce::MessageManager::callAsync ([this] { done (failures == 0 ? 0 : 1); });
            return;
        }
        if (! started) { started = true; began = juce::Time::getMillisecondCounter(); }
        auto& s = steps.front();
        const selftest::OneStep one (stepRunning);
        if (! one.alone()) { check (false, one.fault); return; }
        const bool ready = s.run();
        if (noKeyboard) { steps.clear(); return; }
        if (! ready && juce::Time::getMillisecondCounter() - began < (juce::uint32) s.limitMs) return;
        if (! ready) check (false, s.what + " (timed out)");
        steps.pop_front();
        started = false;
    }

    // ---- what a person does
    juce::ComponentPeer* peer() { return window->getPeer(); }
    juce::Point<float> at (juce::Component& c, juce::Point<float> p) { return window->getLocalPoint (&c, p); }
    void mouse (juce::Point<float> p, bool down)
    {
        if (mouseHand.goes (*window, p, down)) peer()->handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, p, down ? juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier) : juce::ModifierKeys(),
                                  0.0f, 0.0f, juce::Time::currentTimeMillis());
    }
    void click (juce::Component& c)
    {
        const auto p = at (c, selftest::placeOn (c).value_or (c.getLocalBounds().toFloat().getCentre()));     // where it is in view
        mouse (p, false);
        mouse (p, true);
        mouse (p, false);
    }
    void type (const juce::String& text) { for (auto t = text.getCharPointer(); ! t.isEmpty();) { const auto ch = t.getAndAdvance(); peer()->handleKeyPress (juce::KeyPress ((int) ch, {}, ch)); } }
    /** Replaces the name as a person does: a click in the field, everything selected, the new name typed. */
    void typeName (const juce::String& text)
    {
        auto& f = sheet->packNameField();
        click (f);
        peer()->handleKeyPress (juce::KeyPress ('a', juce::ModifierKeys::commandModifier, 0));
        if (text.isEmpty()) peer()->handleKeyPress (juce::KeyPress (juce::KeyPress::backspaceKey));
        type (text);
    }
    /** Whether a person can see it and the mouse reaches it: it is what lies at its own centre. */
    bool reachable (juce::Component& c)
    {
        const auto p = window->getLocalPoint (&c, c.getLocalBounds().getCentre());
        auto* hit = window->getComponentAt (p);
        return c.isShowing() && ! c.getLocalBounds().isEmpty() && hit != nullptr && (hit == &c || c.isParentOf (hit));
    }
    juce::ComponentPeer::DragInfo files (const std::vector<fs::path>& paths, juce::Point<float> p)
    {
        juce::ComponentPeer::DragInfo d;
        for (const auto& f : paths) d.files.add (juce::String::fromUTF8 (pathToUtf8 (f).c_str()));
        d.position = p.roundToInt();
        return d;
    }
    juce::Point<float> overLibraries() { auto& s = content->sidebarView(); return at (s, { (float) s.getWidth() / 2, (float) s.getHeight() * 0.6f }); }
    LibraryDrop& drop() { return content->sidebarView().folderDrop(); }
    void snap (const std::string& name, float scale = 1.0f)
    {
        const auto img = content->createComponentSnapshot (content->getLocalBounds(), true, scale);
        juce::File file (juce::String::fromUTF8 (pathToUtf8 (out / name).c_str()));
        file.deleteFile();
        juce::FileOutputStream f (file);
        std::printf ("%s %s (%d x %d)\n", f.openedOk() && juce::PNGImageFormat().writeImageToStream (img, f) ? "rendered" : "COULD NOT RENDER", name.c_str(), img.getWidth(), img.getHeight());
        std::fflush (stdout);
    }
    std::string said()
    {
        std::string s;
        for (const auto& l : drop().lines()) s += "\n        " + l.folder + ": " + l.text;
        return s;
    }
    std::string lineOf (const std::string& folder)
    {
        for (const auto& l : drop().lines()) if (l.folder == folder) return l.text;
        return "(no line)";
    }
    static void tone (const fs::path& file, int n, double seconds = 0.2)
    {
        fs::create_directories (file.parent_path());
        const int frames = (int) (44100 * seconds);
        juce::MemoryOutputStream m;
        m.write ("RIFF", 4); m.writeInt (36 + frames * 2); m.write ("WAVEfmt ", 8); m.writeInt (16); m.writeShort (1); m.writeShort (1);
        m.writeInt (44100); m.writeInt (88200); m.writeShort (2); m.writeShort (16); m.write ("data", 4); m.writeInt (frames * 2);
        for (int k = 0; k < frames; ++k) m.writeShort ((short) std::lround (12000 * std::sin (2 * 3.141592653589793 * (110 + 3 * n) * k / 44100)));
        juce::File (juce::String::fromUTF8 (pathToUtf8 (file).c_str())).replaceWithData (m.getData(), m.getDataSize());
    }
    static std::map<std::string, std::string> hashes (const std::vector<fs::path>& roots)
    {
        std::map<std::string, std::string> h;
        for (const auto& root : roots)
            for (const auto& e : fs::recursive_directory_iterator (root))
            {
                if (! e.is_regular_file()) continue;
                std::ifstream f (e.path(), std::ios::binary);
                h[pathToUtf8 (e.path())] = sha256Hex (std::string ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>()));
            }
        return h;
    }
    std::int64_t number (const std::string& sql) { return model->database().scalarInt (sql); }
    bool nothingAt (const fs::path& p) { return fs::directory_iterator (p) == fs::directory_iterator(); }

    // ---- the steps
    void plan()
    {
        steps.push_back ({ "the window to have the keyboard", [this]
        {
            using State = selftest::Keyboard::State;
            const auto s = keyboard.ask (window.get());
            if (s != State::refused) return s == State::here;
            check (false, keyboard.refusal());
            return noKeyboard = true;                                           // said once; the rest would only follow from it
        }, 60000 });
        prepareDisk();
        dropSteps();
        nameSteps();
        groupSteps();
        onceSteps();
        goneSteps();
        deepSteps();
        now ([this]
        {
            for (const auto& t : StallMonitor::get().totals())
                if (t.name == "add dropped folders") std::printf ("MEASURED  the drops held the message thread for %.1f ms in all (4 drops)\n", t.totalMs);
        });
        now ([this] { check (hashes (roots) == before, "every file of the library and of the dropped folders is unchanged (" + std::to_string (before.size()) + " files; rule 1)"); });
    }

    void prepareDisk()
    {
        for (const auto& l : model->libraries()) { roots.push_back (l.root); libraryName = l.name; }
        disk = out / "disk";
        fs::remove_all (disk);
        for (int i = 0; i < 24; ++i) tone (disk / "Jungle 2026" / (i % 3 ? "Breaks" : "Bass") / (i % 2 ? "Deep" : "Deep/Deeper") / ("Tone " + std::to_string (i) + ".wav"), i);
        for (int i = 0; i < 4; ++i) tone (disk / "Vinyl" / ("Vinyl " + std::to_string (i) + ".wav"), 40 + i);
        for (int i = 0; i < 400; ++i) tone (disk / "Large" / std::to_string (i % 20) / ("Large " + std::to_string (i) + ".wav"), i % 50, 1.0);
        tone (disk / "Loose.wav", 90);
        fs::create_directories (disk / "Empty");
        roots.push_back (disk);
        before = hashes (roots);
        libraryRows = number ("SELECT count(*) FROM sample_files");
    }

    void dropSteps()
    {
        now ([this]
        {
            auto& s = content->sidebarView();
            const auto known = model->absolutePath (*model->selectedId());
            const juce::StringArray sample { juce::String::fromUTF8 (pathToUtf8 (known).c_str()) };
            check (! drop().wants (sample), "a sample of the library dragged onto the sidebar is not for Libraries: it can be dropped on a folder, as before");
            check (s.isInterestedInFileDrag (sample), "and the sidebar still takes it");
            peer()->handleDragMove (files ({ disk / "Jungle 2026", disk / "Vinyl", disk / "Loose.wav" }, overLibraries()));
            check (drop().overText() == "Add 2 folders to Libraries, with their subfolders. 1 file is left out", "held over Libraries, the window says what a drop does: \"" + drop().overText().toStdString() + "\"");
            check (drop().isShowing() && drop().getHeight() >= 200 && content->getLocalBounds().contains (content->getLocalArea (&drop(), drop().getLocalBounds())),
                   "and it is in view, also with many groups above Libraries (" + std::to_string (drop().getHeight()) + " px high)");
            snap ("drop-01-over.png");
            // The drag leaves the window: the system names the same files again. (Named without files, JUCE's own handleDragExit
            // reads a null pointer, juce_ComponentPeer.cpp:496: this test did so, and no system does.)
            peer()->handleDragExit (files ({ disk / "Jungle 2026", disk / "Vinyl", disk / "Loose.wav" }, overLibraries()));
            check (drop().overText().isEmpty() && drop().resultsHeight() == 0, "taken away again: nothing is shown and nothing was added");
            check (number ("SELECT count(*) FROM libraries") == (std::int64_t) roots.size() - 1, "the libraries are as they were");
            peer()->handleDragMove (files ({ disk / "Vinyl" }, overLibraries()));
            const bool shownOver = drop().overText().isNotEmpty();
            auto& b = content->browser();
            peer()->handleDragMove (files ({ disk / "Vinyl" }, at (b, b.getLocalBounds().toFloat().getCentre())));
            check (shownOver && drop().overText().isEmpty(), "moved on to the sample list: the outline over Libraries goes");
            peer()->handleDragDrop (files ({ disk / "Jungle 2026", disk / "Vinyl", disk / "Loose.wav" }, overLibraries()));
        });
        until ("the drop was taken", [this] { return ! drop().lines().empty(); });
        until ("the dropped folders were read", [this] { return ! drop().busy() && ! model->scanRunning(); }, 60);
        now ([this]
        {
            check (lineOf ("Jungle 2026") == "Added, 24 files.", "a folder with subfolders: " + lineOf ("Jungle 2026"));
            check (lineOf ("Vinyl") == "Added, 4 files.", "the second folder of the same drop: " + lineOf ("Vinyl"));
            check (lineOf ("Loose.wav").rfind ("Not added. It is a file", 0) == 0, "a file among them: " + lineOf ("Loose.wav"));
            check (number ("SELECT count(*) FROM sample_files") == libraryRows + 28, "28 files more are in the library, none twice");
            bool inTree = false;
            for (const auto& t : model->tree()) inTree = inTree || t.label == "Jungle 2026";
            check (inTree, "the new library is in the sidebar");
            snap ("drop-02-added.png");
            peer()->handleDragDrop (files ({ disk / "Jungle 2026", disk / "Jungle 2026" / "Bass", disk, disk / "Unplugged drive", roots.front(), disk / "Empty" }, overLibraries()));
        });
        until ("the second drop was read", [this] { return drop().lines().size() == 6 && ! drop().busy(); }, 60);
        now ([this]
        {
            std::printf ("      the second drop says:%s\n", said().c_str());
            check (lineOf ("Jungle 2026").rfind ("Already registered as", 0) == 0, "a registered folder");
            check (lineOf ("Bass").rfind ("Already part of", 0) == 0, "a folder inside a registered one");
            check (lineOf ("disk").rfind ("Not added. It contains the libraries", 0) == 0, "a folder around registered ones");
            check (lineOf ("Unplugged drive").find ("not connected") != std::string::npos, "a folder that is not there");
            check (lineOf ("Empty") == "Added. No audio files were found in it.", "an empty folder: " + lineOf ("Empty"));
            check (number ("SELECT count(*) FROM sample_files") == libraryRows + 28, "no file was added twice");
            snap ("drop-03-results.png");
            check (reachable (drop().doneButton()), "the results are in view, and the mouse reaches Done");
            click (drop().doneButton());
            check (drop().resultsHeight() == 0 && drop().lines().empty(), "Done puts the results away");
            peer()->handleDragDrop (files ({ disk / "Large" }, overLibraries()));
        });
        until ("the large folder is being read", [this] { return lineOf ("Large").rfind ("Reading: ", 0) == 0; });
        now ([this]
        {
            check (reachable (drop().stopButton()), "while it is read there is a button that stops it (" + lineOf ("Large") + ")");
            snap ("drop-04-reading.png");
            click (drop().stopButton());
        });
        until ("the scan stopped", [this] { return ! drop().busy() && ! model->scanRunning(); }, 60);
        now ([this]
        {
            check (lineOf ("Large").rfind ("Scan stopped after ", 0) == 0, "stopped: " + lineOf ("Large"));
            check (number ("SELECT count(*) FROM libraries WHERE name = 'Large'") == 1 && number ("SELECT count(*) FROM sample_files WHERE status = 'missing'") == 0,
                   "the folder stays registered and no file is called missing");
            snap ("drop-05-stopped.png");
            click (drop().doneButton());
            model->rescan (false, 0, "self-test");
        });
        until ("the rest was read by the next scan", [this] { return ! model->scanRunning() && number ("SELECT count(*) FROM sample_files WHERE status = 'analysed'") >= 428; }, 120);
        now ([this] { check (number ("SELECT count(*) FROM (SELECT library_id, rel_path FROM sample_files GROUP BY 1, 2 HAVING count(*) > 1)") == 0 && number ("SELECT count(*) FROM sample_files") == libraryRows + 428, "the next scan reads the rest; every file once"); });
    }

    void nameSteps()
    {
        // From here on the lower part of the window is used too: as low as the display allows. A window of a fixed size keeps its size on macOS,
        // and what lies below the display is out of the mouse's reach there (run 283: Cancel and Export at y 903 of 768).
        now ([this] { window->setContentComponentSize (1440, std::min (900, selftest::usableDisplay().getHeight() - selftest::titleBar - 4)); window->setTopLeftPosition (selftest::usableDisplay().getPosition()); });
        pause (300);
        now ([this]
        {
            destination = out / "exports";
            fs::remove_all (destination);
            fs::create_directories (destination);
            auto& db = model->database();
            original = number ("SELECT min(id) FROM sample_files WHERE status = 'analysed' AND frames > 44100");
            auto st = db.prepare ("SELECT uuid, lower(hex(audio_hash)), sample_rate, channels, frames FROM sample_files WHERE id = ?1");
            st.bind (1, original);
            if (! st.step()) { check (false, "a sample to edit"); return; }
            auto r = recipe::makeNeutral ({ st.text (0), contracts::hashText (st.text (1)), st.int64 (2), st.int64 (3), st.int64 (4) });
            r.region.endFrame = 44100;
            r.pitch.transposeSemitones = 2;
            const auto made = editor::RecipeStore (db).create (original, "Amen up 2", r);
            virt::Organiser organiser (db);
            virt::NewNode n;
            n.kind = virt::NodeKind::collection;
            n.name = "Next Track: Breaks";
            const auto node = organiser.create (n);
            if (! made || ! node || ! organiser.addItems (*node, { { virt::ItemRef::Kind::sample, original }, { virt::ItemRef::Kind::virtualSample, made->id } }).ok()) { check (false, "a collection with an original and an edited sample"); return; }
            ex::ExportScope scope;
            scope.kind = ex::ExportScope::Kind::node;
            scope.node = *node;
            scope.label = n.name;
            sheet = ExportSheet::show (*content, *exports, scope);
            sheet->setDestination (destination);
        });
        until ("the export was planned", [this] { return planned(); });
        bringName();
        now ([this]
        {
            check (sheet->packNameField().getText() == "Next Track: Breaks", "the field starts with the collection's name");
            check (sheet->writtenAs() == "Next Track_ Breaks/" && sheet->nameNote().contains ("The manifest keeps the name as typed"),
                   "and shows what it becomes: \"" + sheet->writtenAs().toStdString() + "\", " + sheet->nameNote().toStdString());
            typeName ("Twisted Genetics Jungle Vol 01");
        });
        until ("the field told of the change", [this] { return sheet->writtenAs() == "Twisted Genetics Jungle Vol 01/"; });     // with one of the next messages
        now ([this]
        {
            check (sheet->packNameField().getText() == "Twisted Genetics Jungle Vol 01", "a name typed over it");
            check (sheet->writtenAs() == "Twisted Genetics Jungle Vol 01/", "is shown at once: \"" + sheet->writtenAs().toStdString() + "\"");
            check (! sheet->exportButtonForTests().isEnabled(), "Export waits until the new name is checked");
            sheet->setPackage (ex::TargetKind::zip);
            check (sheet->writtenAs() == "Twisted Genetics Jungle Vol 01.zip", "as a ZIP: \"" + sheet->writtenAs().toStdString() + "\"");
        });
        until ("the name was checked", [this] { return planned() && sheet->exportButtonForTests().isEnabled(); });
        now ([this]
        {
            content->createComponentSnapshot (content->getLocalBounds());        // painted: the rows are those shown
            const auto& rows = sheet->writtenRows();
            std::string all;
            for (const auto& r : rows) all += "\n        [" + r.kind.toStdString() + "] " + r.name.toStdString() + " | " + r.how.toStdString();
            std::printf ("      what will be written:%s\n", all.c_str());
            const auto of = [&] (const char* kind) { return std::count_if (rows.begin(), rows.end(), [&] (const auto& r) { return r.kind == kind; }); };
            check (of ("Original") == 1 && of ("Edited") == 1, "the list tells the original from the edited sample");
            const auto edited = std::find_if (rows.begin(), rows.end(), [] (const auto& r) { return r.kind == "Edited"; });
            check (edited != rows.end() && edited->name == "Amen up 2.wav" && edited->how.startsWith ("rendered: cropped to 1.00 s of the source, repitched +2 st, 0.89 s"),
                   "and says what is done to it: " + (edited != rows.end() ? edited->how.toStdString() : std::string()));
            check (rows.front().name == "Twisted Genetics Jungle Vol 01.zip" && nothingAt (destination), "nothing is written yet");
            sizes ("pack-01-name");
        });
        for (const std::string bad : { "", "   ", "///" })
        {
            bringName();
            now ([this, bad] { typeName (bad); });
            pause (60);
            until ("the field told of the change to \"" + bad + "\"", [this] { return ! sheet->writtenAs().contains ("Twisted") && ! sheet->nameNote().contains ("manifest"); });
            now ([this, bad]
            {
                check (sheet->nameRefused() && ! sheet->exportButtonForTests().isEnabled() && sheet->nameNote().isNotEmpty(),
                       "\"" + bad + "\" is refused in plain words: " + sheet->nameNote().toStdString());
            });
        }
        bringName();
        now ([this] { snap ("pack-02-refused.png"); typeName ("Jungle 90/91"); });
        until ("the field told of the change", [this] { return sheet->writtenAs().contains ("Jungle 90"); });
        bringName();
        now ([this]
        {
            check (! sheet->nameRefused() && sheet->writtenAs() == "Jungle 90_91.zip", "a character a file name cannot have: \"" + sheet->writtenAs().toStdString() + "\"");
            std::ofstream (destination / "Taken.zip") << "someone's file";
            typeName ("taken");
        });
        pause (60);
        until ("the taken name was checked", [this] { return planned(); });
        bringName();
        now ([this]
        {
            const bool ignoresCase = fs::exists (destination / "tAKEN.zip");
            if (! ignoresCase) typeName ("Taken");
        });
        pause (60);
        until ("the taken name was checked again", [this] { return planned(); });
        bringName();
        now ([this]
        {
            check (sheet->nameNote() == "A pack with this name is already there. Choose another name." && ! sheet->exportButtonForTests().isEnabled(), "a name that is taken: " + sheet->nameNote().toStdString());
            snap ("pack-03-taken.png");
            typeName ("Never written");
        });
        pause (60);
        until ("the last name was checked", [this] { return planned() && sheet->exportButtonForTests().isEnabled(); });
        bring ([this] { return sheet != nullptr ? &sheet->cancelButtonForTests() : nullptr; });
        now ([this] { click (sheet->cancelButtonForTests()); });
        until ("the window closed", [this] { return sheet == nullptr; });
        now ([this]
        {
            std::ifstream f (destination / "Taken.zip", std::ios::binary);
            const std::string kept ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>());
            f.close();
            check (kept == "someone's file" && std::distance (fs::directory_iterator (destination), fs::directory_iterator()) == 1, "cancelled: nothing was written, and the file that was there is as it was");
            ex::ExportScope scope;                                                 // a selection: no name of its own
            scope.items = { { ex::ItemRef::Kind::sample, original }, { ex::ItemRef::Kind::virtualSample, number ("SELECT max(id) FROM virtual_samples") } };
            sheet = ExportSheet::show (*content, *exports, scope);
            sheet->setDestination (destination);
            sheet->setPackage (ex::TargetKind::zip);
        });
        until ("the selection was planned", [this] { return planned(); });
        bringName();
        now ([this]
        {
            check (sheet->packNameField().getText().isEmpty() && sheet->nameNote() == "Type a name for the pack." && ! sheet->exportButtonForTests().isEnabled(), "a selection has no name: it is asked for");
            check (sheet->packNameField().hasKeyboardFocus (true), "and the field is ready to type in");
            snap ("pack-04-asked.png");
            typeName ("Jungle: Vol 01/02");
        });
        pause (60);
        until ("the typed name was checked", [this] { return planned() && sheet->exportButtonForTests().isEnabled(); });
        bring ([this] { return sheet != nullptr ? &sheet->exportButtonForTests() : nullptr; });
        now ([this] { click (sheet->exportButtonForTests()); });
        until ("the export finished", [this] { return sheet->page() == ExportSheet::Page::report; }, 60);
        now ([this]
        {
            const auto& o = sheet->outcome();
            const auto zip = destination / "Jungle_ Vol 01_02.zip";
            check (o && o->report.state == ex::JobState::completed && o->verify.passed() && fs::exists (zip), "Export writes the archive under the name that was shown, and it reads back");
            juce::ZipFile archive (juce::File (juce::String::fromUTF8 (pathToUtf8 (zip).c_str())));
            std::string typed;
            int audio = 0;
            for (int i = 0; i < archive.getNumEntries(); ++i)
            {
                const auto name = archive.getEntry (i)->filename;
                if (name.endsWith (".wav")) ++audio;
                if (! name.endsWith (ex::manifestFileName)) continue;
                std::unique_ptr<juce::InputStream> in (archive.createStreamForEntry (i));
                if (const auto m = in != nullptr ? json::parse (in->readEntireStreamAsString().toStdString()) : std::nullopt) typed = (*m)["pack"]["name"].asString();
            }
            check (typed == "Jungle: Vol 01/02" && audio == 2, "the archive holds both samples, and its manifest the name as typed: \"" + typed + "\"");
            snap ("pack-05-report.png");
            sheet->close();
        });
        until ("the report closed", [this] { return sheet == nullptr; });
    }
    /** Presses one of the sheet's drawn choices, by its words, where a person sees it; the column is scrolled until it is in view. */
    void choose (const juce::String& words)
    {
        until ("\"" + words.toStdString() + "\" to be in view", [this, words]
        {
            if (sheet == nullptr) return false;
            content->createComponentSnapshot (content->getLocalBounds());
            const auto r = sheet->choiceArea (words);
            if (r.getHeight() >= 20) return true;
            juce::MouseWheelDetails w;
            w.deltaX = 0; w.deltaY = -0.1f; w.isReversed = w.isInertial = false; w.isSmooth = true;
            peer()->handleMouseWheel (juce::MouseInputSource::InputSourceType::mouse, at (*sheet, wheelAt (words)), juce::Time::currentTimeMillis(), w);
            return false;
        });
        bringPlace ([this, words] { return sheet == nullptr ? selftest::Target() : selftest::Target { sheet.getComponent(), sheet->choiceArea (words).toFloat().getCentre() }; });
        now ([this, words] { const auto p = at (*sheet, sheet->choiceArea (words).toFloat().getCentre()); mouse (p, false); mouse (p, true); mouse (p, false); });
    }
    /** A place of the column where the choice stands, over none of its own lists. */
    juce::Point<float> wheelAt (const juce::String& words)
    {
        const auto b = sheet->getLocalBounds().toFloat();
        const bool two = b.getWidth() - 60 < 1080;                          // the choices and the checks share a column
        juce::ignoreUnused (words);
        return { b.getRight() - (two ? 48.0f : 120.0f), b.getCentreY() };
    }
    void openFromMenu (std::int64_t& which)                          // made by an earlier step: known when this one runs
    {
        until ("the row to be in view", [this, &which] { const auto node = which; (void) content->groupsPanel()->scrollToRow (node); return ! content->groupsPanel()->rowBounds (node).isEmpty(); });
        bringPlace ([this, &which] { auto& t = *content->groupsPanel(); return selftest::Target { &t, t.rowBounds (which).toFloat().getCentre() }; });
        now ([this, &which]
        {
            const auto node = which;
            auto& t = *content->groupsPanel();
            const auto p = at (t, t.rowBounds (node).toFloat().getCentre());
            const juce::ModifierKeys right (juce::ModifierKeys::rightButtonModifier);
            for (const auto mods : { juce::ModifierKeys(), right, juce::ModifierKeys() })
                if (mouseHand.goes (*window, p, mods.isAnyMouseButtonDown())) peer()->handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, p, mods, 0.0f, 0.0f, juce::Time::currentTimeMillis());
            OrgMenu* menu = nullptr;
            for (auto* c : content->getChildren()) if (auto* m = dynamic_cast<OrgMenu*> (c); m != nullptr && m->isVisible()) menu = m;
            const auto words = juce::String::fromUTF8 ("Export as sample pack\xE2\x80\xA6");
            const int i = menu != nullptr ? menu->indexOfText (words) : -1;
            check (i >= 0, "the right button on it opens its menu, with \"Export as sample pack\"");
            if (i < 0) return;
            const auto last = menu->indexOfText ("Delete divider");
            check (last > 0 && menu->panel().getBottom() <= content->getHeight() && menu->panel().getY() >= 0,
                   "every line of the menu is in the window (" + std::to_string (menu->panel().getHeight()) + " of " + std::to_string (content->getHeight()) + " px)");
            snap ("group-01-menu.png");
        });
        const auto entry = [this]
        {
            OrgMenu* menu = nullptr;
            for (auto* c : content->getChildren()) if (auto* m = dynamic_cast<OrgMenu*> (c); m != nullptr && m->isVisible()) menu = m;
            const int i = menu != nullptr ? menu->indexOfText (juce::String::fromUTF8 ("Export as sample pack\xE2\x80\xA6")) : -1;
            return i < 0 ? selftest::Target() : selftest::Target { menu, juce::Point<float> ((float) menu->panel().getX() + 60, (float) menu->itemTop (i) + 14) };
        };
        bringPlace (entry);
        now ([this, entry] { const auto t = entry(); if (t.c == nullptr) return; const auto q = at (*t.c, *t.at); mouse (q, false); mouse (q, true); mouse (q, false); });
        until ("the export window opened and planned", [this] { return planned(); });
        now ([this] { if (sheet == nullptr) noKeyboard = true; else sheet->setDestination (destination); });     // without it the rest has nothing to work on; the system's own folder window cannot be worked by a test
        until ("the destination was checked", [this] { return planned(); });
    }
    std::string checksText() { content->createComponentSnapshot (content->getLocalBounds()); std::string s; for (const auto& l : sheet->checksPainted()) s += "\n        " + l.replace ("\t", " | ").toStdString(); return s; }
    bool says (const juce::String& words) { for (const auto& l : sheet->checksPainted()) if (l.contains (words)) return true; return false; }
    std::vector<std::string> writtenNames()
    {
        content->createComponentSnapshot (content->getLocalBounds());
        std::vector<std::string> v;
        for (const auto& r : sheet->writtenRows()) v.push_back (std::string ((std::size_t) r.indent, '>') + r.name.toStdString());
        return v;
    }
    static std::set<std::string> filesIn (const fs::path& dir)
    {
        std::set<std::string> s;
        for (const auto& e : fs::recursive_directory_iterator (dir)) if (e.is_regular_file()) s.insert (relativeUtf8 (e.path(), dir));
        return s;
    }

    /** D-62 item 2: a divider with folders three deep, from the right button to the files. */
    void groupSteps()
    {
        now ([this]
        {
            content->sidebarView().onExportNode = [this] (std::int64_t node, std::string name)      // as the app's window does
            {
                ex::ExportScope s;
                s.kind = ex::ExportScope::Kind::node; s.node = { node }; s.label = std::move (name);
                sheet = ExportSheet::show (*content, *exports, std::move (s));
            };
            // The window no wider than the display: on a small one the choices and the checks share a column that scrolls.
            window->setContentComponentSize (std::min (1440, selftest::usableDisplay().getWidth()), content->getHeight());
            window->setTopLeftPosition (selftest::usableDisplay().getPosition());
            content->setGroupsArea (true);
            destination = out / "group-exports";
            fs::remove_all (destination);
            fs::create_directories (destination);
            std::ofstream (destination / "mine.txt") << "mine";
            auto make = [this] (virt::NodeKind kind, const std::string& name, std::int64_t parent)
            {
                virt::NewNode n;
                n.kind = kind; n.name = name;
                if (parent) n.parent = virt::NodeId { parent };
                std::int64_t id = 0;
                model->organise ("self-test", [&]() -> sv::Result<void> { auto r = model->organisation().create (n); if (! r) return r.error(); id = r->value; return {}; });
                return id;
            };
            auto put = [this] (std::int64_t node, std::vector<virt::ItemRef> refs)
            { model->organise ("self-test", [&]() -> sv::Result<void> { auto r = model->organisation().addItems (virt::NodeId { node }, refs); if (! r) return r.error(); return {}; }); };
            using K = virt::NodeKind;
            using R = virt::ItemRef::Kind;
            const auto edited = number ("SELECT max(id) FROM virtual_samples");
            packed = number ("SELECT id FROM sample_files WHERE filename = 'Vinyl 1.wav'");
            going = number ("SELECT id FROM sample_files WHERE filename = 'Vinyl 2.wav'");
            divider = make (K::group, "Jungle Samples", 0);
            const auto breaks = make (K::folder, "Breaks", divider), amen = make (K::folder, "Amen", breaks), deep = make (K::folder, "Deep", amen);
            (void) make (K::folder, "Empty", divider);
            put (breaks, { { R::sample, original }, { R::virtualSample, edited } });
            put (amen, { { R::sample, packed } });
            put (deep, { { R::sample, original }, { R::sample, going } });
            originalName = model->absolutePath (original).filename().string();
            model->rebuildTree();
        });
        pause (300);
        openFromMenu (divider);
        now ([this]
        {
            check (sheet->packNameField().getText() == "Jungle Samples", "the pack's name is the divider's, to be changed as one likes");
            const auto stem = fs::path (originalName).stem().string();
            const auto rows = writtenNames();
            std::string all;
            for (const auto& n : rows) all += "\n        " + n;
            check (rows == std::vector<std::string> { "Jungle Samples/", ">Breaks/", ">>" + originalName, ">>Amen up 2.wav", ">>Amen/", ">>>Vinyl 1.wav", ">>>Deep/", ">>>>" + originalName, ">>>>Vinyl 2.wav", ">" + std::string (ex::manifestFileName) },
                   "before anything is written: every folder and file, the folders kept" + all);
            const auto said = checksText();
            check (says ("All 5 sources are available") && says ("No name clashes") && says ("1 empty folder is not written") && says ("\"Empty\"") && sheet->exportButtonForTests().getButtonText() == "Export 5 files",
                   "the checks say how many files, clashes and empty folders there are:" + said);
            snap ("group-02-kept.png");
        });
        choose ("All in one folder");
        until ("the flat pack was planned", [this] { return planned() && sheet->prepared()->plan.folders.empty(); });
        now ([this]
        {
            const auto stem = fs::path (originalName).stem().string(), ext = fs::path (originalName).extension().string();
            const auto rows = writtenNames();
            check (rows == std::vector<std::string> { "Jungle Samples/", ">" + originalName, ">Amen up 2.wav", ">Vinyl 1.wav", ">" + stem + "_2" + ext, ">Vinyl 2.wav", ">" + std::string (ex::manifestFileName) }, "all in one folder: no folders, and the second of the same name gets _2");
            const auto said = checksText();
            check (says ("1 name clash in the pack") && says (juce::String (stem + "_2")), "and the checks name it:" + said);
            snap ("group-03-flat.png");
            fs::rename (disk / "Vinyl" / "Vinyl 2.wav", out / "Vinyl 2 elsewhere.wav");       // this test's own file, put back below
        });
        choose ("Keep the folders");
        until ("the pack was planned again", [this] { return planned() && ! sheet->prepared()->plan.folders.empty(); });
        now ([this]
        {
            const auto said = checksText();
            check (says ("1 source is not available") && says ("Vinyl 2: its file is missing"), "a file that went away since the scan is named before anything is written:" + said);
            snap ("group-04-missing.png");
        });
        bring ([this] { return sheet != nullptr ? &sheet->exportButtonForTests() : nullptr; });
        now ([this]
        {
            click (sheet->exportButtonForTests());
            check (sheet->page() == ExportSheet::Page::refusals && ! fs::exists (destination / "Jungle Samples"), "Export is refused then, and nothing is written");
            snap ("group-05-refused.png");
            check (sheet->refusalsAccountedFor() == sheet->prepared()->blockers.size(), "every problem is on the page (" + std::to_string (sheet->refusalsAccountedFor()) + ")");
        });
        choose ("Leave it out");
        until ("the pack without it was planned", [this] { return planned() && sheet->prepared()->canExport(); });
        now ([this]
        {
            const auto said = checksText();
            check (sheet->page() == ExportSheet::Page::settings && says ("1 sample is left out") && sheet->exportButtonForTests().getButtonText() == "Export 4 files", "left out by the person's own choice, it is still said:" + said);
            snap ("group-06-left-out.png");
        });
        choose ("Do not leave out");
        until ("the pack was planned with it", [this] { return planned() && ! sheet->prepared()->canExport(); });
        now ([this] { fs::rename (out / "Vinyl 2 elsewhere.wav", disk / "Vinyl" / "Vinyl 2.wav"); });
        choose ("ZIP archive");
        until ("the archive was planned", [this] { return planned() && sheet->prepared()->canExport() && sheet->writtenAs().endsWith (".zip"); });
        choose ("Folder");
        until ("the folder was planned", [this] { return planned() && sheet->prepared()->canExport() && sheet->writtenAs().endsWith ("/"); });
        bring ([this] { return sheet != nullptr ? &sheet->exportButtonForTests() : nullptr; });
        now ([this] { click (sheet->exportButtonForTests()); });
        until ("the pack was written", [this] { return sheet->page() == ExportSheet::Page::report; }, 60);
        now ([this]
        {
            const auto& o = sheet->outcome();
            const auto pack = destination / "Jungle Samples";
            check (o && o->report.state == ex::JobState::completed && o->verify.passed(), "written, and read back");
            check (fs::exists (pack) && filesIn (pack) == std::set<std::string> { "Breaks/" + originalName, "Breaks/Amen up 2.wav", "Breaks/Amen/Vinyl 1.wav", "Breaks/Amen/Deep/" + originalName, "Breaks/Amen/Deep/Vinyl 2.wav", ex::manifestFileName },
                   "the files stand in their folders, three deep");
            check (hashes ({ destination }).size() == 7 && fs::file_size (destination / "mine.txt") == 4, "and what was in the destination before is as it was");
            snap ("group-07-report.png");
            sheet->close();
        });
        until ("the report closed", [this] { return sheet == nullptr; });
    }

    /** Types another name for the pack, and waits until it was checked. */
    void rename (const juce::String& name)
    {
        bringName();
        now ([this, name] { typeName (name); });
        pause (60);
        until ("the new name was checked", [this, name] { return sheet->writtenAs() == name + "/" && planned(); });
    }
    void press (std::function<juce::Button&()> button) { bring ([this, button]() -> juce::Component* { return sheet != nullptr ? &button() : nullptr; }); now ([this, button] { click (button()); }); }

    /** D-63 (R06-04): all in one folder, each sample once: from the choice to the files. */
    void onceSteps()
    {
        openFromMenu (divider);
        rename ("Once");
        now ([this]
        {
            content->createComponentSnapshot (content->getLocalBounds());
            check (sheet->choiceArea ("Write each sample once").isEmpty() && ! sheet->prepared()->plan.settings.identicalOnce, "with the folders kept there is no choice to write a sample once");
        });
        choose ("All in one folder");
        until ("the flat pack was planned", [this] { return planned() && sheet->prepared()->plan.folders.empty(); });
        now ([this] { (void) checksText(); check (sheet->prepared()->writtenOnce == 0 && sheet->exportButtonForTests().getButtonText() == "Export 5 files", "all in one folder: every place is written, until something else is chosen"); });
        choose ("Write each sample once");
        until ("the pack was planned with each sample once", [this] { return planned() && sheet->prepared()->writtenOnce == 1; });
        now ([this]
        {
            const auto said = checksText();
            check (says ("1 copy is not written again") && says ("Breaks/Amen/Deep") && says ("All 4 sources are available") && says ("No name clashes") && sheet->exportButtonForTests().getButtonText() == "Export 4 files",
                   "the checks say which copy is left out, and where it was:" + said);
            const auto& rows = sheet->writtenRows();
            check (std::count_if (rows.begin(), rows.end(), [&] (const auto& r) { return r.how == "not written again: the same sample as " + juce::String (originalName); }) == 1, "and it stands in the list of files");
            snap ("once-01-chosen.png");
        });
        press ([this]() -> juce::Button& { return sheet->exportButtonForTests(); });
        until ("the pack was written", [this] { return sheet->page() == ExportSheet::Page::report; }, 60);
        now ([this]
        {
            const auto& o = sheet->outcome();
            const auto pack = destination / "Once";
            check (o && o->report.state == ex::JobState::completed && o->verify.passed(), "written, and read back");
            check (fs::exists (pack) && filesIn (pack) == std::set<std::string> { originalName, "Amen up 2.wav", "Vinyl 1.wav", "Vinyl 2.wav", ex::manifestFileName }, "the sample of two folders is there once; the edited sample made from it is there too");
            std::ifstream f (pack / ex::manifestFileName, std::ios::binary);
            const std::string manifest ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>());
            check (manifest.find ("in 'Breaks/Amen/Deep' is not written again") != std::string::npos && manifest.find ("empty folder") == std::string::npos, "the manifest says where the other place was");
            snap ("once-02-report.png");
            const auto& rows = sheet->reportRowsPainted();
            check (rows.size() > 0 && rows[rows.size() - 1].contains ("in Breaks/Amen/Deep") && rows[rows.size() - 1].contains ("written once"), "and the report: " + (rows.isEmpty() ? std::string() : rows[rows.size() - 1].toStdString()));
            sheet->close();
        });
        until ("the report closed", [this] { return sheet == nullptr; });
    }

    /** D-63 (finding 4): a file that goes away between the check and the press on Export. */
    void goneSteps()
    {
        const auto file = [this] { return disk / "Vinyl" / "Vinyl 2.wav"; };
        const auto away = [this] { return out / "Vinyl 2 elsewhere.wav"; };
        openFromMenu (divider);
        rename ("Stopped");
        now ([this, file, away]
        {
            (void) checksText();
            check (says ("All 5 sources are available") && sheet->exportButtonForTests().isEnabled(), "every source is there when it is checked");
            fs::rename (file(), away());                                       // and then it is not
        });
        press ([this]() -> juce::Button& { return sheet->exportButtonForTests(); });
        until ("the export ended", [this] { return sheet->page() == ExportSheet::Page::report; }, 60);
        now ([this]
        {
            snap ("gone-01-report.png");
            const auto& o = sheet->outcome();
            const auto& rows = sheet->reportRowsPainted();
            check (o && o->report.state == ex::JobState::failed && sheet->reportStateWord() == "Failed" && o->report.destinationError.message.find ("'Vinyl 2'") != std::string::npos,
                   "a file that went away after the check ends the export, which names it: " + (o ? o->report.destinationError.message : std::string()));
            check (rows.size() > 0 && rows[0] == "Vinyl 2", "it is the first in the list");
            check (! fs::exists (destination / "Stopped") && std::distance (fs::directory_iterator (destination), fs::directory_iterator()) == 3, "and nothing was written: the two packs and the file of before are all there is");
        });
        press ([this]() -> juce::Button& { return sheet->backButtonForTests(); });
        until ("the checks ran again", [this] { return planned() && sheet->page() == ExportSheet::Page::settings; });
        now ([this, file, away]
        {
            const auto said = checksText();
            check (says ("1 source is not available") && says ("Vinyl 2: its file is missing"), "back in the settings the checks have run again:" + said);
            fs::rename (away(), file());
            sheet->close();
        });
        until ("the window closed", [this] { return sheet == nullptr; });
    }

    /** D-63 (finding 6): 65 folders one inside the other. */
    void deepSteps()
    {
        now ([this]
        {
            model->organise ("self-test", [this]() -> sv::Result<void>
            {
                std::optional<virt::NodeId> at;
                for (int i = 0; i <= 65; ++i)
                {
                    virt::NewNode n;
                    n.kind = i == 0 ? virt::NodeKind::group : virt::NodeKind::folder;
                    n.name = i == 0 ? "Deep down" : "Level " + std::to_string (i);
                    n.parent = at;
                    auto r = model->organisation().create (n);
                    if (! r) return r.error();
                    at = *r;
                    if (i == 0) deepest = r->value;
                }
                auto r = model->organisation().addItems (*at, { { virt::ItemRef::Kind::sample, packed } });
                if (! r) return r.error();
                return {};
            });
            model->rebuildTree();
        });
        pause (300);
        openFromMenu (deepest);
        now ([this] { const auto said = checksText(); check (says ("Too many folders inside each other") && says ("Level 65"), "65 folders one inside the other: the folder is named before anything is written:" + said); snap ("deep-01-checks.png"); });
        press ([this]() -> juce::Button& { return sheet->exportButtonForTests(); });
        now ([this]
        {
            check (sheet->page() == ExportSheet::Page::refusals && ! fs::exists (destination / "Deep down"), "Export is refused, and nothing is written");
            snap ("deep-02-refused.png");
            check (sheet->refusalsAccountedFor() == sheet->prepared()->blockers.size(), "the one problem is on the page once");
        });
        choose ("All in one folder");
        until ("the flat pack was planned", [this] { return planned() && sheet->prepared()->canExport(); });
        press ([this]() -> juce::Button& { return sheet->exportButtonForTests(); });
        until ("the pack was written", [this] { return sheet->page() == ExportSheet::Page::report; }, 60);
        now ([this] { check (filesIn (destination / "Deep down") == std::set<std::string> { "Vinyl 1.wav", ex::manifestFileName }, "all in one folder, as the page offers, it is written"); sheet->close(); });
        until ("the report closed", [this] { return sheet == nullptr; });
    }

    bool planned() { return sheet != nullptr && ! sheet->planning() && sheet->prepared() != nullptr; }

    /** The export window at the three window sizes, at 100 % and 150 %: the field, the note and the buttons are inside it. */
    void sizes (const std::string& name)
    {
        const auto contentWas = content->getBounds();
        for (const float scale : { 1.0f, 1.5f })
            for (const auto& [w, h] : { std::pair { 1280, 800 }, std::pair { 1440, 900 }, std::pair { 1920, 1200 } })
            {
                content->setSize (juce::roundToInt ((float) w / scale), juce::roundToInt ((float) h / scale));
                sheet->setBounds (content->getLocalBounds());
                const std::string at = std::to_string (w) + "x" + std::to_string (h) + "-" + std::to_string (juce::roundToInt (scale * 100));
                snap (name + "-" + at + ".png", scale);
                const auto area = sheet->getLocalBounds().reduced (20);
                check (area.contains (sheet->packNameField().getBounds()) && sheet->packNameField().getWidth() > 250 && area.contains (sheet->exportButtonForTests().getBounds())
                           && area.contains (sheet->cancelButtonForTests().getBounds()) && ! sheet->packNameField().getBounds().intersects (sheet->exportButtonForTests().getBounds()),
                       "at " + at + " % the name, Cancel and Export are in view");
            }
        content->setBounds (contentWas);                                    // as the window holds it: on a small display less than 1440 x 900
        sheet->setBounds (content->getLocalBounds());
    }

    struct Step { std::string what; std::function<bool()> run; int limitMs; };
    std::deque<Step> steps;
    selftest::HeldWindows system;
    selftest::Hand mouseHand;
    selftest::Keyboard keyboard;
    bool noKeyboard = false, stepRunning = false;
    bool started = false;
    juce::uint32 began = 0;
    int checks = 0, failures = 0;
    std::function<void (int)> done;
    fs::path out, disk, destination;
    std::vector<fs::path> roots;
    std::map<std::string, std::string> before;
    std::string libraryName;
    std::int64_t libraryRows = 0, original = 0, packed = 0, going = 0, divider = 0, deepest = 0;
    std::string originalName;
    std::unique_ptr<AppModel> model;
    std::unique_ptr<ExportHost> exports;
    std::unique_ptr<MainComponent> content;
    std::unique_ptr<Window> window;
    juce::Component::SafePointer<ExportSheet> sheet;
};

PackDropSelfTest::PackDropSelfTest (const juce::StringArray& args, std::function<void (int)> finished) : impl (std::make_unique<Impl> (args, std::move (finished))) {}
PackDropSelfTest::~PackDropSelfTest() = default;

} // namespace sv::gui
