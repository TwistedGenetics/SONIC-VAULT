// SONIC-VAULT application shell (JUCE 8). Also provides a headless screenshot mode used for the
// GUI baselines (ADR-0008): SonicVault --screenshot OUTDIR --db FILE --peaks FILE [--select NAME].
#include "gui/MeasurePanel.h"
#include "gui/SearchCombo.h"
#include "gui/AppModel.h"
#include "gui/LookAndFeel.h"
#include "gui/MainComponent.h"
#include "gui/Settings.h"
#include "gui/HealthWindow.h"
#include "gui/DuplicateReviewWindow.h"
#include "gui/EditorHost.h"
#include "gui/SimilarPanel.h"
#include "gui/MidiSelfTest.h"
#include "gui/WidthSelfTest.h"
#include "gui/EditorEntrySelfTest.h"
#include "gui/SavedStateSelfTest.h"
#include "gui/StorageInfo.h"
#include "gui/EditorFixesSelfTest.h"
#include "gui/LoudnessSelfTest.h"
#include "gui/SimilaritySelfTest.h"
#include "gui/ExportSheets.h"   // Stream F (D-51)
#include "gui/PackDropSelfTest.h"
#include "gui/BreakSelfTest.h"
#include "gui/MacSystem.h"
#include "gui/SelfTestWindow.h"
#include "gui/StallMonitor.h"
#include "gui/ListsSelfTest.h"
#include "gui/ListPath.h"
#include "gui/SaveAndAddSelfTest.h"
#include "sv/virtual/Destinations.h"
#include "gui/GroupsSelfTest.h"
#include "gui/NodeRows.h"
#include "AkaiChainCheck.h"
#include "Synthetic.h"   // svault::generateLibrary: the D-11 scratch library of the integration self-test
#include "gui/Theme.h"
#include "sv/core/Hash.h"
#include "sv/core/Log.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include "sv/virtual/SortedView.h"
#include "sv/virtual/Organiser.h"
#include "sv/virtual/Showcase.h"
#include "sv/virtual/Backup.h"
#include "sv/virtual/SortKey.h"
#include "sv/platform/Platform.h"
#include "sv/library/NameParser.h"
#include "sv/library/ml_Suggestions.h"
#include "sv/search/SmartQuery.h"
#include "sv/audio_io/PcmReader.h"
#include "sv/editor/RecipeStore.h"
#include "sv/recipe/Recipe.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <algorithm>
#include <cmath>
#include <set>
#include <tuple>
#include <cstdlib>
#include <future>
#include <chrono>
#include <fstream>
#include <cstdlib>
#include <functional>
#include <map>
#if defined (__APPLE__)
 #include <sys/sysctl.h>
#endif

// sqlite3.h is private to sv_db; the selection self-test counts queries with this one function (SQLite's C API, its exact signature).
struct sqlite3;
extern "C" int sqlite3_trace_v2 (sqlite3*, unsigned, int (*) (unsigned, void*, void*, void*), void*);

namespace fs = std::filesystem;
using namespace sv::gui;

namespace {

juce::String argValue (const juce::StringArray& args, const juce::String& name, const juce::String& fallback = {})
{
    const int i = args.indexOf (name);
    return i >= 0 && i + 1 < args.size() ? args[i + 1] : fallback;
}

/** Stream B (D-34): the organisation screens, rendered for the side-by-side comparison with the approved
    mockups (design/organisation/compare/). Not baselines. --seed-organisation first builds the mockups'
    example organisation in the given scratch database (never a person's library):
    SonicVault --screenshot OUTDIR --organisation --db FILE --peaks FILE --icons DIR [--seed-organisation --user-icons DIR] */
int runOrganisationScreenshots (const juce::StringArray& args)
{
    const fs::path out = argValue (args, "--screenshot").toStdString();
    fs::create_directories (out);
    Theme::setProposedRefinements (true);
    Theme::setScrollBars (Theme::ScrollBars::onHover);
    setCandidateScopeHiding (args.contains ("--candidate-no-scope"));   // owner question A-Q9: for review only
    const fs::path dbFile = argValue (args, "--db").toStdString();
    const fs::path icons = argValue (args, "--icons").toStdString();
    if (args.contains ("--seed-organisation"))
    {
        auto db = sv::db::openLibraryDatabase (dbFile);
        sv::virt::Organiser organiser (*db);
        // The Breaks folder of screen 01, in its order; the other folders take samples from the rest.
        const char* names[] = { "Amen_Break_Chopped_170", "Break_Rolling_Cut_172", "Break_Ghost_Snare_174", "Break_Dusty_Shuffle_168",
                                "Think_Break_Dusty_136", "Break_Tight_Ride_170" };
        std::vector<std::int64_t> breaks, pool;
        for (auto n : names)
        {
            auto st = db->prepare ("SELECT id FROM sample_files WHERE filename LIKE ?1 || '.%' ORDER BY id LIMIT 1");
            st.bind (1, std::string (n));
            if (st.step()) breaks.push_back (st.int64 (0));
            else { std::fprintf (stderr, "showcase: no sample named %s\n", n); return 1; }
        }
        {
            auto st = db->prepare ("SELECT id FROM sample_files ORDER BY id LIMIT 2000");
            while (st.step()) if (std::find (breaks.begin(), breaks.end(), st.int64 (0)) == breaks.end()) pool.push_back (st.int64 (0));
        }
        auto seeded = sv::virt::seedShowcaseOrganisation (organiser, breaks, pool, fs::path (argValue (args, "--user-icons").toStdString()), icons);
        if (! seeded) { std::fprintf (stderr, "showcase: %s\n", seeded.error().message.c_str()); return 1; }
    }
    AppModel::Options o;
    o.database = dbFile;
    o.peaks = argValue (args, "--peaks").toStdString();
    o.audio = false;
    o.watchFolders = false;
    o.autoUpdate = false;
    AppModel model (o);
    model.setOrganisationSidebar (true);
    model.setIconFolder (icons);
    model.setSynchronousCounts (true);      // the capture must show the counts, which the application makes on a worker
    MainComponent main (model);
    main.setSize (1600, 1000);
    auto save = [&] (const std::string& name, float scale)
    {
        main.refreshAll();
        main.createComponentSnapshot (main.getLocalBounds(), true, scale);
        model.waitForWaveforms (60000);
        auto image = main.createComponentSnapshot (main.getLocalBounds(), true, scale);
        juce::File file (juce::String ((out / (name + ".png")).string()));
        file.deleteFile();
        juce::FileOutputStream stream (file);
        juce::PNGImageFormat png;
        const bool written = stream.openedOk() && png.writeImageToStream (image, stream);
        if (written) std::printf ("wrote %s\n", file.getFullPathName().toRawUTF8());
        return written;
    };
    // Screen 01: the Breaks folder of Dark Jungle Track 001 selected, the Libraries heading folded, the rack
    // folded (as drawn), the "+" of My projects showing, the list view with the first break selected.
    const auto breaksId = model.database().scalarInt ("SELECT n.id FROM collection_nodes n JOIN collection_nodes p ON p.id = n.parent_id"
                                                      " WHERE n.name = 'Breaks' AND p.name = 'Drums' LIMIT 1");
    if (breaksId <= 0) { std::fprintf (stderr, "organisation screenshots: no Breaks folder (run with --seed-organisation)\n"); return 1; }
    TreeItem libraries;
    libraries.kind = TreeItem::Kind::heading;
    libraries.id = -1;
    model.toggleCollapsed (libraries);
    Source breaks;
    breaks.kind = SourceKind::collection;
    breaks.nodeId = breaksId;
    breaks.label = "Breaks";
    model.setSource (breaks);
    model.setView (View::list);
    model.selectBySubstring ("Amen_Break");
    main.inspector().showFolderTab();          // as screen 01 is drawn: a sample chosen, and the Folder tab pressed after it
    PanelLayout layout;
    layout.rackHidden = true;
    main.setPanelLayout (layout);
    main.sidebarView().setHoverLabel ("My projects");
    bool ok = save ("org-01-sidebar-overview", 1.0f);
    ok = save ("org-01-sidebar-overview@2x", 2.0f) && ok;

    // Screen 05: the smart folder editor over the same window, with the rules as drawn (Bass > Reese,
    // 170-176 BPM, F#, Jungle, 3 stars or more, "rolling", all libraries) and the name field focused; then
    // the same rules matching Any (D-38), which the approved screen does not draw.
    {
        main.sidebarView().setHoverLabel ({});
        const auto smartGroup = model.database().scalarInt ("SELECT id FROM collection_nodes WHERE kind = 'group' AND name = 'Smart folders' AND parent_id IS NULL LIMIT 1");
        SmartFolderEditor::Setup s;
        if (smartGroup > 0) s.parent = smartGroup;
        s.name = "Rolling Reese in F#";
        s.query.categories = { "bass.reese" };
        s.query.bpmMin = 170;
        s.query.bpmMax = 176;
        s.query.pitchClass = 6;
        s.query.genres = { "jungle" };
        s.query.minRating = 3;
        s.query.text = "rolling";
        auto editor = std::make_unique<SmartFolderEditor> (model, s);
        editor->setBounds (main.getLocalBounds());
        main.addAndMakeVisible (*editor);
        editor->addRuleRow ("Where");
        editor->setNameFocusDrawn (true);
        editor->setSynchronousPreview (true);
        ok = save ("org-05-smart-folder-editor", 1.0f) && ok;
        ok = save ("org-05-smart-folder-editor@2x", 2.0f) && ok;
        editor->setMatch (sv::search::SmartQuery::Match::any);
        ok = save ("org-05-smart-folder-editor-any", 1.0f) && ok;
        main.removeChildComponent (editor.get());
    }

    // Screens 02, 03 and 09 over the window of screen 01 (Breaks selected, the Libraries heading folded).
    {
        main.sidebarView().setHoverLabel ({});
        const auto bass = model.database().scalarInt ("SELECT n.id FROM collection_nodes n JOIN collection_nodes p ON p.id = n.parent_id"
                                                      " WHERE n.name = 'Bass' AND p.name = 'Dark Jungle Track 001' LIMIT 1");
        const auto warmUp = model.database().scalarInt ("SELECT id FROM collection_nodes WHERE name = 'Warm-up set' LIMIT 1");
        if (bass > 0)
        {
            // 02: the Bass row's context menu, "Icon…" under the pointer, as drawn.
            if (auto* menu = main.sidebarView().showNodeMenu (bass, juce::Point<int> (250, 300)))
            {
                menu->setHighlighted (juce::String ("Icon"));
                ok = save ("org-02-context-menu", 1.0f) && ok;
                ok = save ("org-02-context-menu@2x", 2.0f) && ok;
                main.removeChildComponent (menu);
                delete menu;
            }
            // 03: the colour and icon popover for Bass, Categories, "Sub" under the pointer.
            if (auto* pop = main.sidebarView().showColourIcon (bass))
            {
                pop->setTab (1);
                pop->setHoverIcon ("category.bass.sub");
                ok = save ("org-03-colour-and-icon", 1.0f) && ok;
                ok = save ("org-03-colour-and-icon@2x", 2.0f) && ok;
                main.removeChildComponent (pop);
                delete pop;
            }
            main.sidebarView().contextNode = 0;
        }
        if (warmUp > 0)
        {
            // 09: importing the cassette PNG for "Warm-up set"; then how a refusal reads (a file that is not a PNG).
            const fs::path cassette = fs::path (argValue (args, "--user-icons").toStdString()) / "user-cassette.png";
            if (auto* d = IconImportDialog::show (main, model, warmUp, cassette))
            {
                ok = save ("org-09-icon-import", 1.0f) && ok;
                ok = save ("org-09-icon-import@2x", 2.0f) && ok;
                main.removeChildComponent (d);
                delete d;
            }
            const fs::path notPng = out / "vinyl.jpg";
            { std::ofstream f (notPng, std::ios::binary); f << "\xFF\xD8\xFF\xE0 JFIF (not a PNG)"; }
            if (auto* d = IconImportDialog::show (main, model, warmUp, notPng))
            {
                ok = save ("org-09-icon-import-refusal", 1.0f) && ok;
                main.removeChildComponent (d);
                delete d;
            }
            fs::remove (notPng);
        }
    }

    // Screen 04: four moments of a drag, as drawn (the real drop planning; the pointer is not captured).
    {
        auto& db = model.database();
        auto nodeId = [&] (const char* name, const char* parent)
        {
            auto st = db.prepare ("SELECT n.id FROM collection_nodes n LEFT JOIN collection_nodes p ON p.id = n.parent_id WHERE n.name = ?1 AND (?2 IS NULL OR p.name = ?2) LIMIT 1");
            st.bind (1, std::string (name));
            if (parent) st.bind (2, std::string (parent)); else st.bindNull (2);
            return st.step() ? st.int64 (0) : std::int64_t (0);
        };
        auto& side = main.sidebarView();
        const auto snares = nodeId ("Snares", "Drums"), kicks = nodeId ("Kicks", "Drums"), drums = nodeId ("Drums", "Dark Jungle Track 001");
        const auto subs = nodeId ("Subs", "Bass"), tg = nodeId ("TG Jungle Vol. 1", nullptr), breaksNode = nodeId ("Breaks", "Drums");
        auto centre = [&] (std::int64_t n) { return side.rowBounds (n).toFloat().getCentre().translated (40, 0); };
        if (snares > 0 && kicks > 0)
        {
            const auto k = side.rowBounds (kicks).toFloat();
            side.previewNodeDrag (snares, { k.getX() + 150, k.getY() + 3 });
            ok = save ("org-04-drag-and-drop-reorder", 1.0f) && ok;
            side.endDragPreview();
        }
        if (subs > 0 && tg > 0)
        {
            side.previewNodeDrag (subs, centre (tg));
            ok = save ("org-04-drag-and-drop-into", 1.0f) && ok;
            side.endDragPreview();
        }
        if (breaksNode > 0)
        {
            std::vector<std::int64_t> picked;
            { auto st = db.prepare ("SELECT id FROM sample_files WHERE filename LIKE 'Break_Rolling_Cut_172.%' LIMIT 1"); if (st.step()) picked.push_back (st.int64 (0)); }
            { auto st = db.prepare ("SELECT id FROM sample_files WHERE id NOT IN (SELECT sample_id FROM collection_items WHERE sample_id IS NOT NULL) ORDER BY id LIMIT 2"); while (st.step()) picked.push_back (st.int64 (0)); }
            side.previewSampleDrag (picked, "Break_Rolling_Cut_172", centre (breaksNode));
            ok = save ("org-04-drag-and-drop-samples", 1.0f) && ok;
            side.endDragPreview();
        }
        if (drums > 0 && kicks > 0)
        {
            side.previewNodeDrag (drums, centre (kicks));
            ok = save ("org-04-drag-and-drop-deny", 1.0f) && ok;
            ok = save ("org-04-drag-and-drop-deny@2x", 2.0f) && ok;
            side.endDragPreview();
        }
    }

    // Screen 07: the "Rollers set" collection in its saved order.
    {
        const auto rollers = model.database().scalarInt ("SELECT id FROM collection_nodes WHERE name = 'Rollers set' LIMIT 1");
        const auto warmUpSet = model.database().scalarInt ("SELECT id FROM collection_nodes WHERE name = 'Warm-up set' LIMIT 1");
        auto& d = model.database();
        if (rollers > 0 && warmUpSet > 0 && model.organisation().capabilities().pendingItems)
        {
            // The screen's other rows, as example content in this scratch database: a virtual sample made from a
            // Reese bass (Stream C's tables, filled as the organisation tests fill them), referenced here and in
            // the Warm-up set ("Linked · in 2 places"), and a reference from a restored backup that matched no
            // sample yet ("Not found after restore").
            const auto source = d.scalarInt ("SELECT id FROM sample_files WHERE filename LIKE 'Reese%' ORDER BY id LIMIT 1");
            if (source > 0)
            {
                const std::string now = sv::nowIso();
                d.prepare ("INSERT INTO recipes (hash, schema_version, render_version, json, created_at) VALUES (?1, '1.0.0', '0.1.0', '{\"stages\":[]}', ?2)")
                    .bindBlob (1, std::string (32, '\x07').data(), 32).bind (2, now).exec();
                const auto recipe = d.lastInsertId();
                d.prepare ("INSERT INTO virtual_samples (uuid, source_sample_id, recipe_id, name, out_duration_ms, out_root_midi, rating, created_at, updated_at)"
                           " VALUES (?1, ?2, ?3, 'Reese_Wide_Detuned_A_172', 3100, 45, 4, ?4, ?4)")
                    .bind (1, sv::newUuid()).bind (2, source).bind (3, recipe).bind (4, now).exec();
                const auto virtualId = d.lastInsertId();
                sv::virt::Organiser org (d);
                const sv::virt::ItemRef ref { sv::virt::ItemRef::Kind::virtualSample, virtualId };
                (void) org.addItems (sv::virt::NodeId { rollers }, { ref }, 3);
                (void) org.addItems (sv::virt::NodeId { warmUpSet }, { ref });
            }
            const auto last = d.scalarText ("SELECT COALESCE(max(sort_key), '') FROM collection_items WHERE node_id = " + std::to_string (rollers));
            if (const auto key = sv::virt::sortkey::between (last, ""))
                d.prepare ("INSERT INTO collection_pending_items (node_id, sort_key, reference_json, reason, created_at, last_checked_at) VALUES (?1, ?2, ?3, ?4, ?5, ?5)")
                    .bind (1, rollers).bind (2, *key)
                    .bind (3, std::string ("{\"kind\":\"original\",\"library\":\"Samples SSD\",\"relPath\":\"Stabs/Hoover_Stab_Rave_F_172.wav\",\"filename\":\"Hoover_Stab_Rave_F_172.wav\"}"))
                    .bind (4, std::string ("no sample with this content or path")).bind (5, sv::nowIso()).exec();
        }
        if (rollers > 0)
        {
            Source s; s.kind = SourceKind::collection; s.nodeId = rollers; s.label = "Rollers set";
            model.setSource (s);
            model.setView (View::list);
            ok = save ("org-07-collection", 1.0f) && ok;
            ok = save ("org-07-collection@2x", 2.0f) && ok;
            model.setSource (breaks);
        }
    }

    // Screen 06: the saved searches under the search field, as drawn (the example searches are made here, in
    // the scratch database; "Dark subs" under the pointer).
    {
        sv::virt::Organiser org (model.database());
        auto words = [] (const char* text) { sv::search::SmartQuery q; q.text = text; return q; };
        sv::search::SmartQuery breaks174 = words ("breaks"); breaks174.bpmMin = 170; breaks174.bpmMax = 176; breaks174.minRating = 3;
        sv::search::SmartQuery vocals = words ("vocals shout"); vocals.favouritesOnly = true;
        sv::search::SmartQuery organ = words ("organ stab"); organ.bpmMin = 130; organ.bpmMax = 136;
        for (auto& [n, q] : std::vector<std::pair<std::string, sv::search::SmartQuery>> { { "Breaks for the 174 version", breaks174 }, { "Dark subs", words ("sub bass dark") },
                                                                                          { "Vocal shouts", vocals }, { "Garage organ stabs", organ }, { "Unrated one-shots", words ("one-shots") } })
            (void) org.saveSearch (n, q);
        for (auto r : { "kick short", "amen 170", "reese F#" }) model.noteRecentSearch (r);
        model.setSource (Source());                 // as drawn: the search runs over all libraries
        const juce::String query ("rolling reese 170-176 F#");
        main.topBar().searchField().setText (query, false);
        model.setQueryText (query);
        main.topBar().resized();
        auto* panel = SavedSearchPanel::show (main, model, main.getLocalArea (&main.topBar(), main.topBar().searchArea()));
        panel->setHoverRow (1);
        ok = save ("org-06-saved-searches", 1.0f) && ok;
        ok = save ("org-06-saved-searches@2x", 2.0f) && ok;
        main.removeChildComponent (panel);
        delete panel;
        main.topBar().searchField().setText ({}, false);
        model.setQueryText ({});
        model.setSource (breaks);
    }

    // Screen 08: a backup of the example organisation, its restore check (adding as a new group chosen, D-37),
    // the backup dialogue, and the refusal of a damaged copy. Scratch files only, removed afterwards.
    {
        sv::virt::Organiser org (model.database());
        const fs::path backupFile = out / "Organisation 2026-12-01 21-40.svorg.json";
        sv::virt::BackupOptions bo;
        bo.iconFolder = icons;
        bo.createdBy = std::string ("Sonic Vault ") + SV_VERSION;
        if (sv::virt::writeBackupFile (org, backupFile, bo))
        {
            if (auto* d = OrganisationBackupDialog::showRestore (main, model, backupFile))
            {
                ok = save ("org-08-backup-and-restore", 1.0f) && ok;
                ok = save ("org-08-backup-and-restore@2x", 2.0f) && ok;
                // The capture must be the report: a backup this build has just written is never refused.
                if (! d->reportShown()) { std::fprintf (stderr, "org-08: the backup just written was not accepted by the restore check\n"); ok = false; }
                main.removeChildComponent (d); delete d;
            }
            if (auto* d = OrganisationBackupDialog::showBackup (main, model))
            {
                ok = save ("org-08-backup-and-restore-backup", 1.0f) && ok;
                main.removeChildComponent (d); delete d;
            }
            std::string text;
            { std::ifstream in (backupFile, std::ios::binary); text.assign ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>()); }
            if (const auto at = text.find ("\"name\""); at != std::string::npos) text[at + 9] = text[at + 9] == 'x' ? 'y' : 'x';   // one changed letter
            const fs::path damaged = out / "Organisation damaged.svorg.json";
            { std::ofstream f (damaged, std::ios::binary); f << text; }
            if (auto* d = OrganisationBackupDialog::showRestore (main, model, damaged))
            {
                ok = save ("org-08-backup-and-restore-damaged", 1.0f) && ok;
                main.removeChildComponent (d); delete d;
            }
            fs::remove (damaged);
        }
        fs::remove (backupFile);
    }

    // SV-R26 measurement (Stream A's review of 14 December 2026): message-thread time with a smart folder
    // matching Any over the whole catalogue (make_compare.sh builds 214,388 rows), before (everything on
    // the calling thread, as until a2330d8) and after (counts and rows on a worker). Wall time around the
    // same calls that carry the stall monitor's scopes ("search", "refresh results", the sidebar counts).
    if (args.contains ("--measure-any"))
    {
        sv::search::SmartQuery q;
        q.categories = { "bass.reese" };
        q.bpmMin = 170; q.bpmMax = 176;
        q.match = sv::search::SmartQuery::Match::any;
        std::optional<std::int64_t> node;
        sv::virt::Organiser org (model.database());
        if (auto c = org.createSmartFolder ("Measure: Reese or 170-176 (Any)", std::nullopt, q)) node = c->value;
        if (! node) { std::fprintf (stderr, "measure: could not create the smart folder\n"); return 1; }
        auto ms = [] (auto&& f) { const auto t0 = std::chrono::steady_clock::now(); f(); return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count(); };
        Source any; any.kind = SourceKind::smart; any.nodeId = *node; any.label = "Measure";
        const std::int64_t rows = model.database().scalarInt ("SELECT count(*) FROM sample_files");
        for (int round = 0; round < 3; ++round)
        {
            model.setSynchronousCounts (true);
            model.setSource (Source());
            const double syncOpen = ms ([&] { model.setSource (any); });
            const double syncRefresh = ms ([&] { model.refresh (true); });
            const double syncTree = ms ([&] { model.rebuildTree(); (void) model.tree(); });
            const auto shown = model.resultCount();
            model.setSynchronousCounts (false);
            model.setSource (Source());
            const double asyncOpen = ms ([&] { model.setSource (any); });
            const double asyncRefresh = ms ([&] { model.refresh (true); });
            const double asyncTree = ms ([&] { model.rebuildTree(); (void) model.tree(); });
            std::printf ("measure-any round %d: %lld rows, %lld results; on the message thread, before: open %.1f ms, refresh %.1f ms, sidebar %.1f ms;"
                         " after: open %.1f ms, refresh %.1f ms, sidebar %.1f ms\n", round + 1, (long long) rows, (long long) shown,
                         syncOpen, syncRefresh, syncTree, asyncOpen, asyncRefresh, asyncTree);
        }
        // What is left on the message thread, by the stall monitor's scopes (nested scopes are part of the
        // scope around them), and the same calls with the Phase 1 sidebar and an All Samples source.
        auto scopes = [] (const char* what)
        {
            std::string line;
            for (auto& op : StallMonitor::get().totals())
                line += " | " + op.name + " " + juce::String (op.maxMs, 1).toStdString() + " ms";
            std::printf ("measure-any scopes, %s:%s\n", what, line.c_str());
        };
        model.setSynchronousCounts (false);
        model.setSource (any);
        for (int round = 0; round < 3; ++round)
        {
            StallMonitor::get().reset();
            model.refresh (true);
            scopes ("refresh of the Any folder (after)");
            StallMonitor::get().reset();
            model.rebuildTree(); (void) model.tree();
            scopes ("organisation sidebar (after)");
        }
        model.setSource (Source());
        for (int round = 0; round < 3; ++round)
        {
            StallMonitor::get().reset();
            model.refresh (true);
            scopes ("refresh of All Samples (Phase 1 path)");
            model.setOrganisationSidebar (false);
            StallMonitor::get().reset();
            model.rebuildTree(); (void) model.tree();
            scopes ("Phase 1 sidebar");
            model.setOrganisationSidebar (true);
        }
        StallMonitor::get().reset();
        // The worker's own time for the same rows.
        std::promise<double> worker;
        {
            sv::search::SmartEvaluator ev (dbFile);
            ev.start (q, [&] (sv::search::SmartEvaluator::Result r) { worker.set_value (r.ms); });
            auto f = worker.get_future();
            if (f.wait_for (std::chrono::minutes (5)) == std::future_status::ready) std::printf ("measure-any: the same rows on the worker: %.1f ms\n", f.get());
        }
    }
    return ok ? 0 : 1;
}

/** Owner item 43 (D-55): a PREVIEW for the owner's decision, not a feature. Renders the main window at the
    approved size (1600 x 1000) as it is, and with "Larger text" done two ways, into images of the same pixel
    size so what no longer fits can be seen:
      interface-115 / interface-130   the whole interface scaled (what JUCE's global scale factor does to a
                                      window of the same size on screen: laid out at 1600/s x 1000/s, drawn at s)
      text-115 / text-130             only the type sizes scaled, the layout as approved
    Hidden: reached only by this command-line flag; no menu or preference. No baseline is read or written.
    SonicVault --larger-text-preview OUTDIR --db FILE --peaks FILE [--select NAME] */
bool writePreviewPng (const juce::Image& image, const fs::path& file)
{
    juce::File f (juce::String (file.string()));
    f.deleteFile();
    juce::FileOutputStream stream (f);
    juce::PNGImageFormat png;
    const bool ok = stream.openedOk() && png.writeImageToStream (image, stream);
    if (ok) std::printf ("wrote %s (%d x %d px)\n", f.getFullPathName().toRawUTF8(), image.getWidth(), image.getHeight());
    return ok;
}

int runLargerTextPreview (const juce::StringArray& args)
{
    const fs::path out = argValue (args, "--larger-text-preview").toStdString();
    fs::create_directories (out);
    Theme::setProposedRefinements (true);
    Theme::setScrollBars (Theme::ScrollBars::onHover);
    AppModel::Options o;
    o.database = argValue (args, "--db").toStdString();
    o.peaks = argValue (args, "--peaks").toStdString();
    o.audio = false;
    o.watchFolders = false;
    o.autoUpdate = false;
    AppModel model (o);
    model.setCountsOnCallingThread (true);
    const auto select = argValue (args, "--select").toStdString();
    if (! select.empty()) model.selectBySubstring (select);
    struct Variant { const char* name; float interfaceScale, textScale; };
    bool ok = true;
    for (const auto& v : { Variant { "current", 1.0f, 1.0f }, Variant { "interface-115", 1.15f, 1.0f }, Variant { "interface-130", 1.30f, 1.0f },
                           Variant { "text-115", 1.0f, 1.15f }, Variant { "text-130", 1.0f, 1.30f } })
    {
        Theme::setTextScaleForPreview (v.textScale);
        {
            MainComponent main (model);   // a new one each time: nothing keeps a font of another size
            main.setSize (juce::roundToInt (1600.0f / v.interfaceScale), juce::roundToInt (1000.0f / v.interfaceScale));
            main.refreshAll();
            main.createComponentSnapshot (main.getLocalBounds(), true, v.interfaceScale);
            if (! model.waitForWaveforms (60000)) std::fprintf (stderr, "waveforms still being made after 60 s\n");
            const auto image = main.createComponentSnapshot (main.getLocalBounds(), true, v.interfaceScale);
            std::printf ("main window, %s: laid out at %d x %d, body text %.2f px on screen\n", v.name, main.getWidth(), main.getHeight(),
                         (double) (theme().font (F::body).getHeightInPoints() * v.interfaceScale));
            ok = writePreviewPng (image, out / (std::string ("main-") + v.name + ".png")) && ok;
        }
        Theme::setTextScaleForPreview (1.0f);
    }
    return ok ? 0 : 1;
}

/** Renders the main window offscreen at the mockup's reference size, in each browser view. */
int runScreenshots (const juce::StringArray& args)
{
    const fs::path out = argValue (args, "--screenshot").toStdString();
    fs::create_directories (out);
    // D-24 (approved): refinements on; --original-design renders the earlier look for comparison.
    Theme::setProposedRefinements (! args.contains ("--original-design"));
    Theme::setScrollBars (Theme::ScrollBars::onHover);   // screenshots: macOS default (overlay), independent of the build machine
    AppModel::Options o;
    o.database = argValue (args, "--db").toStdString();
    o.peaks = argValue (args, "--peaks").toStdString();
    o.audio = false;
    o.watchFolders = false;
    o.autoUpdate = false;
    AppModel model (o);
    model.setOrganisationSidebar (MainComponent::startWithGroupsArea);   // off: the approved Phase 1 baselines (D-34: unchanged until approval), with --without-groups-area
    model.setCountsOnCallingThread (true);   // SV-R26: the app counts on a worker; a screenshot needs the numbers now
    MainComponent main (model);
    main.setSize (1600, 1000);
    const float scale = argValue (args, "--scale", "1").getFloatValue();
    const auto select = argValue (args, "--select").toStdString();
    // SV-R32: waveform levels are made on demand off the interface thread. A rendering draws once
    // (which asks for the visible ones), waits for them, then draws what a user sees a moment later.
    auto snap = [&] (float sc)
    {
        main.createComponentSnapshot (main.getLocalBounds(), true, sc);
        if (! model.waitForWaveforms (60000)) std::fprintf (stderr, "waveforms still being made after 60 s\n");
        return main.createComponentSnapshot (main.getLocalBounds(), true, sc);
    };
    auto shot = [&] (const std::string& name)
    {
        main.refreshAll();
        auto image = snap (scale);
        juce::File file (juce::String ((out / (name + ".png")).string()));
        file.deleteFile();
        juce::FileOutputStream stream (file);
        juce::PNGImageFormat png;
        if (! stream.openedOk() || ! png.writeImageToStream (image, stream)) { std::fprintf (stderr, "cannot write %s\n", name.c_str()); return false; }
        std::printf ("wrote %s\n", file.getFullPathName().toRawUTF8());
        return true;
    };
    bool ok = true;
    const char* views[] = { "list", "compact", "waveforms", "grid", "cards" };
    if (! select.empty()) model.selectBySubstring (select);
    for (int v : { 3, 0, 2, 4, 1 })
    {
        model.setView ((View) v);
        if (! select.empty()) model.selectBySubstring (select);
        ok = shot (std::string ("main-") + views[v]) && ok;
    }
    model.setView (View::grid);
    main.inspector().setTab (1);
    ok = shot ("main-grid-analysis") && ok;
    main.inspector().setTab (0);
    const auto query = argValue (args, "--query");
    if (query.isNotEmpty())
    {
        main.topBar().searchField().setText (query, false);   // listeners are asynchronous; apply directly
        model.setQueryText (query);
        main.topBar().resized();
        if (! select.empty()) model.selectBySubstring (select);
        ok = shot ("main-grid-search") && ok;
    }
    if (args.contains ("--layouts"))
    {
        // Resized and collapsed panels (SV-R08), rendered into a subfolder: they are not baselines.
        model.setView (View::grid);
        if (! select.empty()) model.selectBySubstring (select);
        const auto sub = out / "layouts";
        fs::create_directories (sub);
        auto layoutShot = [&] (const std::string& name, PanelLayout l)
        {
            main.setPanelLayout (l);
            main.refreshAll();
            auto image = snap (scale);
            juce::File file (juce::String ((sub / (name + ".png")).string()));
            file.deleteFile();
            juce::FileOutputStream stream (file);
            juce::PNGImageFormat png;
            const bool written = stream.openedOk() && png.writeImageToStream (image, stream);
            if (written) std::printf ("wrote %s\n", file.getFullPathName().toRawUTF8());
            return written;
        };
        PanelLayout a; a.sidebarHidden = true; a.inspector = 600;
        PanelLayout b; b.sidebar = 200; b.rackHidden = true; b.inspector = 330;
        PanelLayout c; c.sidebar = 420; c.inspector = 640; c.rack = 420;    // larger than the window allows: panels give way
        ok = layoutShot ("sidebar-hidden-inspector-wide", a) && ok;
        ok = layoutShot ("rack-hidden-sidebar-narrow", b) && ok;
        ok = layoutShot ("all-maximum", c) && ok;
        main.setPanelLayout ({});
        // Stream D (D-51): the Analysis tab scrolled to its suggestions, for the owner questions (not a baseline).
        if (args.contains ("--suggestions-preview"))
        {
            PanelLayout tall; tall.rackHidden = true; tall.inspector = 560;
            main.setPanelLayout (tall);
            main.refreshAll();
            main.inspector().setTab (1);
            main.inspector().scrollToEnd();
            auto image = snap (scale);
            juce::File file (juce::String ((sub / "analysis-suggestions.png").string()));
            file.deleteFile();
            juce::FileOutputStream stream (file);
            juce::PNGImageFormat png;
            const bool written = stream.openedOk() && png.writeImageToStream (image, stream);
            if (written) std::printf ("wrote %s\n", file.getFullPathName().toRawUTF8());
            ok = written && ok;
            main.inspector().setTab (0);
            main.setPanelLayout ({});
        }

        // SV-R15 and SV-R17 options, for review (not baselines; the defaults above are unchanged).
        auto save = [&] (const juce::Image& image, const std::string& name)
        {
            juce::File file (juce::String ((sub / (name + ".png")).string()));
            file.deleteFile();
            juce::FileOutputStream stream (file);
            juce::PNGImageFormat png;
            const bool written = stream.openedOk() && png.writeImageToStream (image, stream);
            if (written) std::printf ("wrote %s\n", file.getFullPathName().toRawUTF8());
            return written;
        };
        model.prefs.colType = model.prefs.colFormat = model.prefs.colRate = model.prefs.colLibrary = model.prefs.colFolder = true;
        model.setView (View::list);
        main.refreshAll();
        ok = save (snap (scale), "option-list-all-columns") && ok;
        model.prefs = {};
        model.prefs.waveformRowSize = 3;
        model.prefs.rackWaveform = true;
        model.setView (View::waveforms);
        if (! select.empty()) model.selectBySubstring (select);
        main.refreshAll();
        ok = save (snap (scale), "option-waveforms-extra-tall-rack-waveform") && ok;
        model.prefs = {};
        // SV-R24 and SV-R30, for review: a root note and key set by you, the category cleared to
        // "none", with their provenance and Reset links. Undone afterwards: the library is unchanged.
        main.topBar().searchField().setText ({}, false);
        model.setQueryText ("");
        model.setView (View::grid);
        if (! select.empty()) model.selectBySubstring (select);
        main.refreshAll();
        if (const auto id = model.selectedId())
        {
            model.setUserNumber (*id, "root_note", 48.0);
            model.setUserText (*id, "key", std::string ("F minor"));
            model.clearField (*id, "category");
            main.refreshAll();
            ok = save (snap (scale), "info-set-by-you-with-reset") && ok;
            // Round 6: high-DPI rendering, as on a Retina display (2 pixels per point).
            ok = save (snap (2.0f), "high-dpi-2x-info-set-by-you") && ok;
            while (model.canUndo()) model.undo();
            main.refreshAll();
        }
        // SV-R43, for review: the scope selector set to the selected sample's folder, then back to all.
        {
            const auto choices = model.scopeChoices();
            if (choices.size() > 2 && choices[2].enabled)
            {
                model.setSource (choices[2].source);
                main.refreshAll();
                ok = save (snap (scale), "scope-this-folder") && ok;
                model.setSource (Source());
                main.refreshAll();
            }
        }
        HealthWindow health (model);
        for (auto s : { HealthSection::overview, HealthSection::discovery, HealthSection::quality, HealthSection::performance })
        {
            health.selectSectionForRendering (s);
            auto* c = health.getContentComponent();
            juce::String n = juce::String ("health-") + juce::String (AppModel::healthSectionName (s)).toLowerCase().replace (" ", "-");
            ok = save (c->createComponentSnapshot (c->getLocalBounds(), true, scale), n.toStdString()) && ok;
        }
    }
    return ok ? 0 : 1;
}

/** E-6: the sample editor inside the app, run for real (as CI's other self-tests, under a virtual display
    on Linux): the app's model on a library database with simulated audio output, the editor opened on a
    sample through the app's own path (EditorHost::openAsync), an edit, Save (the library database is
    checked), Play (the processed render on the app's AuditionEngine through the simulated device), the
    window rendered to OUTDIR; the keyboard (P-11: a computer key, a MIDI note, a slice key; each note's
    clip length checked against the render at the note's rate, released notes stop; each note's engine gain
    against its velocity's; a two-note MIDI chord at velocities 127 and 40 sounding as two voices, one
    released while the other plays on: K-1, K-2); slices (D-40: detected
    with the user's marker kept, undone and redone, saved through Stream B, read again on reopening, made
    into virtual samples whose regions are their markers' to the frame, made twice without duplicates, undone
    in the library); a fade-out length and a gain typed into the window's Fades and Gain bodies (PB), a fade
    longer than the output refused with its reason shown, saved and read back on reopening; then the quit confirmation with an unsaved change, answered Cancel, Don't Save and Save
    in turn (review 03, stream A finding 7); closed; the source file unchanged (its xxh3-128 and bytes).
    SonicVault --editor-selftest OUTDIR --db FILE --peaks FILE [--select NAME] */
class EditorSelfTest final : private juce::Timer
{
public:
    EditorSelfTest (const juce::StringArray& args, std::function<void (int)> finish) : done (std::move (finish))
    {
        out = fs::absolute (sv::utf8ToPath (argValue (args, "--editor-selftest").toStdString()));
        if (args.contains ("--larger-text-preview")) largerTextOut = argValue (args, "--larger-text-preview").toStdString();   // owner item 43, hidden
        AppModel::Options o;
        o.database = argValue (args, "--db").toStdString();
        o.peaks = argValue (args, "--peaks").toStdString();
        o.audio = false;
        o.simulatedAudio = true;
        o.watchFolders = false;
        o.autoUpdate = false;
        model = std::make_unique<AppModel> (o);
        const auto name = args.contains ("--select") ? argValue (args, "--select").toStdString() : std::string ("Amen_Break");
        if (! model->selectBySubstring (name) || ! model->selectedId()) { fail ("no sample matching " + name); return; }
        sampleId = *model->selectedId();
        before = model->database().scalarInt ("SELECT count(*) FROM virtual_recipe_history");
        sourceFile = juce::File (juce::String (model->absolutePath (sampleId).string()));
        sourceFile.loadFileAsData (sourceBefore);
        sourceHashBefore = sv::xxh3_128 (sourceBefore.getData(), sourceBefore.getSize()).hex();
        std::fprintf (stdout, "editor self-test: sample %lld, %lld saved recipe versions before, source xxh3-128 %s\n", (long long) sampleId,
                      (long long) before, sourceHashBefore.c_str());
        EditorHost::openAsync (*model, sampleId, [this] (std::unique_ptr<EditorHost> h, std::string error)
        {
            if (! h) { fail ("the editor did not open: " + error); return; }
            host = std::move (h);
            startTimer (100);
        });
    }
    ~EditorSelfTest() override { stopTimer(); host.reset(); model.reset(); }

private:
    void check (bool ok, const std::string& what)
    {
        std::fprintf (stdout, "%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
        if (! ok) ++failures;
    }
    void fail (const std::string& why)
    {
        std::fprintf (stderr, "editor self-test failed: %s\n", why.c_str());
        juce::MessageManager::callAsync ([this] { done (1); });
    }
    void event (sv::editor::gui::EditorWindowA::Event e) { if (host->editorWindow().onEvent) host->editorWindow().onEvent (e); }
    /** True while the quit prompt's answer has not arrived (the modal callback is asynchronous: on a slow
        machine, an ASan build or a loaded CI runner, it can come after the next timer tick); gives up after
        10 s, and the step's checks then fail. */
    bool awaitingAnswer()
    {
        if (quitAnswer != -1 || ++answerWaits > 100) { answerWaits = 0; return false; }
        return true;
    }
    /** Owner item 43 (D-55), preview only, with the hidden --larger-text-preview flag: the editor window as it is,
        with the whole interface scaled and with only the type sizes scaled, in images of the window's own pixel
        size. The window is put back exactly as it was before the self-test goes on. */
    fs::path largerTextOut;
    void writeLargerTextPreview (sv::editor::gui::EditorWindowA& w)
    {
        fs::create_directories (largerTextOut);
        const auto bounds = w.getBounds();
        struct Variant { const char* name; float interfaceScale, textScale; };
        for (const auto& v : { Variant { "current", 1.0f, 1.0f }, Variant { "interface-115", 1.15f, 1.0f }, Variant { "interface-130", 1.30f, 1.0f },
                               Variant { "text-115", 1.0f, 1.15f }, Variant { "text-130", 1.0f, 1.30f } })
        {
            sv::editor::gui::Theme::setTextScaleForPreview (v.textScale);
            w.setSize (juce::roundToInt ((float) bounds.getWidth() / v.interfaceScale), juce::roundToInt ((float) bounds.getHeight() / v.interfaceScale));
            w.resized();
            const auto image = w.createComponentSnapshot (w.getLocalBounds(), true, v.interfaceScale);
            std::printf ("editor window, %s: laid out at %d x %d\n", v.name, w.getWidth(), w.getHeight());
            writePreviewPng (image, largerTextOut / (std::string ("editor-") + v.name + ".png"));
        }
        sv::editor::gui::Theme::setTextScaleForPreview (1.0f);
        w.setBounds (bounds);
        w.resized();
    }
    std::int64_t savedVersions() { return model->database().scalarInt ("SELECT count(*) FROM virtual_recipe_history"); }
    /** True while `ready` is false, for up to 10 s (100 ticks); the step's checks then fail. */
    bool waiting (bool ready)
    {
        if (ready || ++waits > 100) { waits = 0; return false; }
        return true;
    }
    /** The length in seconds of `r` rendered from the editor's source, played at `ratio` (P-11). */
    double renderedSeconds (const sv::recipe::Recipe& r, double ratio)
    {
        auto a = sv::render::renderAudio (*host->document().pcm(), r, {}, {});
        return a && a->sampleRate > 0 ? (double) a->frames() / (a->sampleRate * ratio) : -1;
    }
    /** The sounding key clip's length matches the render at the note's rate, within two device frames. */
    bool lengthMatches (double expected)
    {
        const double rate = model->auditionDeviceRate();
        return expected > 0 && rate > 0 && std::abs (host->soundingSeconds() - expected) <= 2.0 / rate;
    }
    std::string seconds (double s) { char b[32]; std::snprintf (b, sizeof b, "%.4f s", s); return b; }
    /** Starts the quit confirmation and answers its prompt with `button` (result `result`); the answer
        arrives asynchronously, checked at the next step. */
    void askQuit (const std::string& button, int result)
    {
        quitAnswer = -1;
        EditorHost::confirmQuit ({ host.get() }, [this] (bool q) { quitAnswer = q ? 1 : 0; });
        auto* prompt = dynamic_cast<juce::AlertWindow*> (juce::Component::getCurrentlyModalComponent());
        check (prompt != nullptr && prompt->getName() == "Save changes?", "quitting with an unsaved change asks \"Save changes?\" (answered " + button + ")");
        if (prompt != nullptr) prompt->exitModalState (result);
    }
    /** D-40: the stored markers of the open virtual sample: (frame, detector, slice id or 0), in order. */
    std::vector<std::tuple<std::int64_t, std::string, std::int64_t>> storedMarkers()
    {
        std::vector<std::tuple<std::int64_t, std::string, std::int64_t>> out;
        if (! host || ! host->document().virtualSample()) return out;
        auto q = model->database().prepare ("SELECT start_frame, detector, COALESCE(slice_virtual_id, 0) FROM virtual_slices WHERE virtual_id = ? ORDER BY seq");
        q.bind (1, host->document().virtualSample()->id);
        while (q.step()) out.emplace_back (q.int64 (0), q.text (1), q.int64 (2));
        return out;
    }
    std::int64_t virtualCount() { return model->database().scalarInt ("SELECT count(*) FROM virtual_samples"); }
    void timerCallback() override
    {
        if (host == nullptr)   // D-40: reopening the editor (decoding on a worker)
        {
            if (++reopenWaits > 100) { stopTimer(); fail ("the editor did not open again within 10 s"); }
            return;
        }
        auto& w = host->editorWindow();
        const auto& c = w.content();
        switch (step++)
        {
            case 0:
                check (host->isVisible() && w.isShowing(), "the editor window opened from the app on the selected sample");
                // D-61: Save & Add took the place of "Save as new variation" with its "Into collection" field
                check (w.saveAndAdd().isVisible() && ! host->place() && ! w.saveAndAdd().saveButton().isAvailable() && ! w.saveAndAdd().state().unavailable.empty(),
                       "Save & Add: with nothing edited and no folder chosen there is nothing to save, and it says so: " + w.saveAndAdd().state().unavailable);
                check (! w.drawsTitleBar() && host->getName().startsWith ("Sample Editor"), "the system title bar carries the window title: " + host->getName().toStdString());
                check (c.pcm != nullptr && c.pcm->frames() > 0 && c.history.size() == 1, "the source is decoded and the history starts with the opened state");
                event ({ "stage", 1, 0, "4" });   // Reverse, as a click on its row does
                check (host->document().controller().recipe().region.reverse && c.history.size() == 2, "Reverse reverses the recipe: one undo step");
                event ({ "save" });
                check (model->database().scalarInt ("SELECT count(*) FROM virtual_recipe_history") == before + 1
                           && model->database().scalarInt ("SELECT count(*) FROM virtual_samples WHERE source_sample_id = " + std::to_string (sampleId)) >= 1,
                       "Save writes the virtual sample and its version to the library database");
                check (! host->document().modified() && c.versions.size() >= 1, "after Save the window lists the saved version");
                event ({ "play", 1 });   // A · Processed: rendered on a worker, played by the app's engine
                break;
            case 1: case 2: case 3: case 4: case 5: case 6: case 7: case 8: case 9: case 10:
                if (model->playing()) { played = true; positionSeen = std::max (positionSeen, model->positionSeconds()); }
                break;
            case 11:
            {
                if (spectroPhase == 1)
                {
                    // S-6: the Spectrogram tab in the integrated app, A · Processed (Reverse on): the host renders the
                    // processed side on a worker, the lanes are computed on workers and posted back
                    auto& wv = w.waveform();
                    if (waiting (wv.spectrogramReady() && wv.spectrogramSide().key == "processed " + c.recipeId)) { --step; break; }
                    const int lanes = c.pcm && c.pcm->channels.size() >= 2 ? 2 : 1;   // L and R, or the one channel
                    bool lit = true, all = true;
                    for (int lane = 0; lane < lanes; ++lane)
                    {
                        const auto* l = wv.spectrogramLane (lane);
                        all = all && l != nullptr;
                        bool any = false;
                        if (l) for (float d : l->db) any = any || d > sv::editor::spectroFloorDb;
                        lit = lit && any;
                    }
                    check (w.showsSpectrogram() && wv.spectrogramReady() && wv.spectrogramSide().key == "processed " + c.recipeId && wv.spectrogramSide().reversed
                               && all && wv.spectrogramLane (lanes) == nullptr && lit,
                           "the Spectrogram tab shows the processed render (A, Reverse on) in " + std::to_string (lanes)
                               + " lane(s), rendered and analysed off the message thread");
                    const auto img = w.createComponentSnapshot (w.getLocalBounds(), true, 1.0f);
                    juce::FileOutputStream f (juce::File (juce::String ((out / "editor-spectrogram-in-app.png").string())));
                    if (f.openedOk()) { f.setPosition (0); f.truncate(); juce::PNGImageFormat().writeImageToStream (img, f); }
                    w.segmented ("Waveform")->setSelected (0, true);
                    spectroPhase = 2;
                }
                else if (spectroPhase == 0)
                {
                check (played && positionSeen > 0, "Play renders the processed sample and the app's audio engine plays it (simulated device), at "
                                                       + std::to_string (positionSeen) + " s");
                event ({ "stop" });
                fs::create_directories (out);
                const auto img = w.createComponentSnapshot (w.getLocalBounds(), true, 1.0f);
                juce::FileOutputStream f (juce::File (juce::String ((out / "editor-in-app.png").string())));
                if (f.openedOk()) { f.setPosition (0); f.truncate(); juce::PNGImageFormat().writeImageToStream (img, f); }
                check (img.getWidth() == w.getWidth() && img.getHeight() == w.getHeight(), "the window rendered to editor-in-app.png ("
                                                                                       + std::to_string (img.getWidth()) + " x " + std::to_string (img.getHeight()) + ")");
                if (! largerTextOut.empty()) writeLargerTextPreview (w);
                w.segmented ("Waveform")->setSelected (1, true);   // S-6: the Spectrogram tab, checked at the next ticks
                spectroPhase = 1;
                --step;
                break;
                }
                // P-11, the keyboard (Loop on: a held note sounds until it is released, however short the sample)
                event ({ "loop", 1 });
                check (c.keys.root == 60 && c.rootSource == "default" && c.keys.zone == std::make_pair (48, 72),
                       "the keys' root is MIDI 60 (no root in the recipe: shown as the default) with the zone an octave each way");
                expected = renderedSeconds (host->document().controller().recipe(), std::pow (2.0, 4 / 12.0));
                w.keyIsDown = [this] (int) { return qwertyDown; };
                qwertyDown = true;
                w.keyPressed (juce::KeyPress ('d'));
                check (c.keysOn == std::vector<int> { 64 }, "the computer keyboard's D plays E above the root's C (MIDI 64)");
                break;
            }
            case 12:
                if (waiting (host->soundingNote() == 64 && host->engineSounds (64))) { --step; break; }
                check (host->soundingNote() == 64 && host->engineSounds (64) && lengthMatches (expected),
                       "the key plays the processed render at +4 semitones through the app's engine: " + seconds (host->soundingSeconds())
                           + " (the render at 2^(4/12): " + seconds (expected) + ")");
                check (c.playingVelocity == 100 && host->engineGain (64) == sv::engine::AuditionEngine::velocityGain (100),
                       "the computer key plays at velocity 100: the engine voice's gain is (100/127)^2 = " + std::to_string (host->engineGain (64)));
                qwertyDown = false;
                w.keyStateChanged (false);
                check (c.keysOn.empty() && host->soundingNote() == -1, "releasing the key releases the note");
                break;
            case 13:
                if (waiting (model->editorNotesSounding() == 0)) { --step; break; }
                check (model->editorNotesSounding() == 0 && ! model->playing(), "a released note stops sounding");
                expected = renderedSeconds (host->document().controller().recipe(), std::pow (2.0, 7 / 12.0));
                midiNote = 67;
                host->midiSource = [this] (int n) { return n == midiNote ? 90 : 0; };   // the app's MIDI note state, replaced
                break;
            case 14:
                if (waiting (host->soundingNote() == 67 && host->engineSounds (67))) { --step; break; }
                check (host->soundingNote() == 67 && host->engineSounds (67) && c.keysOn == std::vector<int> { 67 } && c.playingVelocity == 90 && lengthMatches (expected),
                       "a MIDI note (67, velocity 90, polled) plays the render at +7 semitones: " + seconds (host->soundingSeconds())
                           + " (expected " + seconds (expected) + ")");
                check (host->engineGain (67) == sv::engine::AuditionEngine::velocityGain (90),
                       "the MIDI note plays at its velocity: the engine voice's gain is (90/127)^2 = " + std::to_string (host->engineGain (67)));
                midiNote = -1;
                break;
            case 15:
                if (waiting (host->soundingNote() == -1 && model->editorNotesSounding() == 0)) { --step; break; }
                check (host->soundingNote() == -1 && c.keysOn.empty() && model->editorNotesSounding() == 0 && ! model->playing(), "the MIDI note-off stops the note");
                // K-1, K-2 (integration-work/A-voices): a two-note MIDI chord at two velocities; both clips are made already
                host->midiSource = [this] (int n) { return n == 64 && chordLow ? 127 : n == 67 && chordHigh ? 40 : 0; };
                chordLow = chordHigh = true;
                break;
            case 16:
            {
                if (waiting (host->engineSounds (64) && host->engineSounds (67))) { --step; break; }
                check (host->engineSounds (64) && host->engineSounds (67) && model->editorNotesSounding() == 2
                           && host->soundingNotes() == std::vector<int> { 64, 67 },
                       "a two-note MIDI chord (64 and 67) sounds as two voices of the app's engine at once");
                check (c.keysOn == std::vector<int> { 64, 67 } && w.keyboardView().notesOn() == std::vector<int> { 64, 67 } && c.playingVelocity == 40,
                       "both keys of the chord are lit; the information line names the last (67, velocity 40)");
                const float loud = host->engineGain (64), soft = host->engineGain (67);
                char db[64];
                std::snprintf (db, sizeof db, "%.4f and %.4f (%.2f dB apart)", loud, soft, soft > 0 ? 20 * std::log10 ((double) loud / soft) : 0.0);
                check (loud == sv::engine::AuditionEngine::velocityGain (127) && soft == sv::engine::AuditionEngine::velocityGain (40) && loud > soft,
                       std::string ("each note of the chord plays at its own velocity (127 and 40): engine gains ") + db);
                chordLow = false;   // 64 released, 67 held
                break;
            }
            case 17:
                if (waiting (! host->engineSounds (64) && model->editorNotesSounding() == 1)) { --step; break; }
                check (! host->engineSounds (64) && host->engineSounds (67) && model->editorNotesSounding() == 1 && host->soundingNotes() == std::vector<int> { 67 },
                       "releasing one note of the chord releases its voice only; the other plays on");
                check (c.keysOn == std::vector<int> { 67 } && w.keyboardView().notesOn() == std::vector<int> { 67 }, "the released key goes dark; the held one stays lit");
                chordHigh = false;
                break;
            case 18:
            {
                if (rateTest == 0)
                {
                    if (waiting (model->editorNotesSounding() == 0 && host->soundingNote() == -1)) { --step; break; }
                    check (model->editorNotesSounding() == 0 && host->soundingNote() == -1, "releasing the chord's last note: no voice sounds");
                    // follow-up 5: the audio device's rate changes (44.1 to 48 kHz): the note clips are made again
                    clipsBeforeRate = host->noteClipCount();
                    host->keyDeviceRate = [] { return 48000.0; };
                    expected = renderedSeconds (host->document().controller().recipe(), std::pow (2.0, 4 / 12.0));
                    host->midiSource = [this] (int n) { return n == 64 && rateKey ? 100 : 0; };
                    rateKey = true;
                    rateTest = 1;
                    --step;
                    break;
                }
                if (rateTest == 1)
                {
                    if (waiting (host->engineSounds (64) && host->noteClipRates() == std::set<double> { 48000.0 })) { --step; break; }
                    check (clipsBeforeRate >= 2 && host->noteClipRates() == std::set<double> { 48000.0 } && host->noteClipCount() == 1 && host->engineSounds (64)
                               && std::abs (host->soundingSeconds() - expected) <= 2.0 / 48000.0,
                           "after the device's rate changed to 48 kHz the " + std::to_string (clipsBeforeRate) + " clips made at 44.1 kHz are dropped; the key's clip is made again at 48 kHz ("
                               + seconds (host->soundingSeconds()) + ", the render at 2^(4/12): " + seconds (expected) + ")");
                    rateKey = false;
                    rateTest = 2;
                    --step;
                    break;
                }
                if (waiting (model->editorNotesSounding() == 0)) { --step; break; }
                host->keyDeviceRate = nullptr;   // the engine's own rate again: the 48 kHz clip is dropped at the next key
                host->midiSource = [] (int) { return 0; };
                const auto& r = host->document().controller().recipe();
                event ({ "slice-add", r.region.startFrame + (r.region.endFrame - r.region.startFrame) / 3 });
                const auto slices = host->document().controller().session().sliceRecipes();
                check (slices.size() == 2, "a slice added a third of the way in: two slices");
                if (slices.size() == 2) { expected = renderedSeconds (slices[1], 1.0); other = renderedSeconds (slices[0], 1.0); }
                w.setKeysPlaySlices (true);
                qwertyDown = true;
                w.keyPressed (juce::KeyPress ('w'));   // C# above the root's C: root + 1
                check (w.keysPlaySlices() && c.keysOn == std::vector<int> { 61 }, "Keys play Slices: the W key presses the key above the root");
                break;
            }
            case 19:
                if (waiting (host->soundingNote() == 61 && host->engineSounds (61))) { --step; break; }
                check (host->soundingNote() == 61 && host->engineSounds (61) && lengthMatches (expected) && ! lengthMatches (other),
                       "the key above the root plays the second slice: " + seconds (host->soundingSeconds()) + " (slice 2 " + seconds (expected)
                           + ", slice 1 " + seconds (other) + ")");
                qwertyDown = false;
                w.keyStateChanged (false);
                break;
            case 20:
                if (waiting (model->editorNotesSounding() == 0)) { --step; break; }
                check (host->soundingNote() == -1 && model->editorNotesSounding() == 0 && ! model->playing(), "releasing the slice key stops it");
                check (host->noteClipCount() >= 1 && host->noteClipRates() == std::set<double> { model->auditionDeviceRate() },
                       "back at the engine's rate the clips kept are that rate's only (" + std::to_string (host->noteClipCount()) + " clip(s); "
                           + std::to_string (clipsBeforeRate) + " were kept for the next press before the rate changed)");
                w.setKeysPlaySlices (false);
                event ({ "loop", 0 });
            {
                // D-40: equal slicing in the engine, the user's marker (the P-11 slice key's, a third of the way in) kept
                auto& session = host->document().controller().session();
                const auto& r = host->document().controller().recipe();
                const auto start = r.region.startFrame, len = r.region.endFrame - r.region.startFrame;
                check (session.sliceMarkers().size() == 1 && session.sliceMarkers()[0].detector == "user", "before slicing: one marker, the user's");
                const auto user = session.sliceMarkers().empty() ? 0 : session.sliceMarkers()[0].frame;
                event ({ "slices-detected", 4, 2, "50" });   // Equal, 4 slices
                expectedMarkers = { user };
                for (std::int64_t k = 1; k < 4; ++k) expectedMarkers.push_back (start + (2 * k * len + 4) / 8);
                std::sort (expectedMarkers.begin(), expectedMarkers.end());
                bool provenance = true;
                for (const auto& m : session.sliceMarkers()) provenance = provenance && m.detector == (m.frame == user ? "user" : "equal");
                check (session.slices() == expectedMarkers && provenance,
                       "Equal 4 puts markers at the nearest frames to a quarter, a half and three quarters; the user's marker stays (rule 4)");
                event ({ "undo" });
                const bool undone = session.slices() == std::vector<std::int64_t> { user };
                event ({ "redo" });
                check (undone && session.slices() == expectedMarkers, "the editor's Undo restores the markers before the detection; Redo brings them back");
                check (host->unsaved() && ! host->document().modified(), "the markers are unsaved; the recipe is not");
                const auto versionsBefore = savedVersions();
                event ({ "save" });   // no slice has moved: saved without a question
                auto stored = storedMarkers();
                bool same = stored.size() == expectedMarkers.size() + 1 && std::get<0> (stored[0]) == start && std::get<1> (stored[0]) == "user";
                for (std::size_t i = 0; same && i < expectedMarkers.size(); ++i)
                    same = std::get<0> (stored[i + 1]) == expectedMarkers[i] && std::get<1> (stored[i + 1]) == (expectedMarkers[i] == user ? "user" : "equal")
                           && std::get<2> (stored[i + 1]) == 0;
                check (same && ! host->unsaved() && savedVersions() == versionsBefore,
                       "Save stores the markers through Stream B (the region start's too, with what placed each), and no recipe version");
                {
                    // PB: a fade-out length and a gain typed into the window's Fades and Gain bodies (as a user types them),
                    // saved as a version; read back on reopening (case 21)
                    w.openParameters ("8");
                    const bool fadeTyped = w.typeParameter ("fade-out", "150 ms");
                    w.openParameters ("9");
                    const bool gainTyped = w.typeParameter ("gain", "-4.5 dB");
                    const auto& pr = host->document().controller().recipe();
                    paramFade = (std::int64_t) std::llround (0.150 * (double) pr.source.sampleRate);
                    check (fadeTyped && gainTyped && pr.envelope.fadeOut.frames == paramFade && pr.level.gainDb == -4.5 && host->document().modified(),
                           "the Fades and Gain bodies set a fade-out of 150 ms (" + std::to_string (paramFade) + " output frames) and a gain of -4.5 dB");
                    w.openParameters ("8");
                    w.typeParameter ("fade-out", "1000 s");
                    check (w.refusalShown().find ("is longer than the sound") != std::string::npos && pr.envelope.fadeOut.frames == paramFade,
                           "a fade longer than the output is refused; the window shows the renderer's reason (EditorBinding::onRefused connected)");
                    // the vintage sampler (tg.vintage/1, F-10): added from the Effects menu, MPC60 style at drive 0.3 set in its body
                    event ({ "effect-add", 0, 0, "Vintage sampler" });
                    const auto& fx = host->document().controller().recipe().effects;
                    const int vi = (int) fx.size() - 1;
                    w.openParameters ("fx" + std::to_string (vi));
                    const bool styled = w.typeParameter ("vintage-style", "mpc60") && w.typeParameter ("vintage-drive", "0.3");
                    const auto* vs = vi >= 0 ? std::get_if<sv::recipe::VintageSamplerParams> (&fx[(std::size_t) vi].params) : nullptr;
                    check (styled && vs != nullptr && vs->machine == sv::recipe::SamplerMachine::mpc60 && vs->drive == 0.3
                               && fx[(std::size_t) vi].algorithm == "tg.vintage/1" && c.refusals.empty(),
                           "a vintage sampler added in the integrated app is set to the MPC60 style at drive 0.30 in its body, and the recipe renders");
                    const auto versionsBeforeParams = savedVersions();
                    event ({ "save" });
                    paramSaves = savedVersions() - versionsBeforeParams;
                    check (paramSaves == 1 && ! host->unsaved(), "Save stores the fade and the gain as a new version");
                    w.openParameters ("");
                }
                // reopened: the markers come back from the library
                slicedId = host->document().virtualSample() ? host->document().virtualSample()->id : 0;
                host.reset();
                EditorHost::openAsync (*model, sampleId, [this] (std::unique_ptr<EditorHost> h, std::string error)
                {
                    if (! h) { fail ("the editor did not open again: " + error); return; }
                    host = std::move (h);
                }, slicedId);   // by its id: an original opens as a new edit now (SV-ENG-007, D-61)
                break;
            }
            case 21:
            {
                auto& session = host->document().controller().session();
                check (host->document().virtualSample() && host->document().virtualSample()->id == slicedId && session.slices() == expectedMarkers
                           && ! host->unsaved(),
                       "reopened, the editor reads the stored markers back (" + std::to_string (expectedMarkers.size()) + " markers and the region start's)");
                {
                    // PB: the fade and the gain saved before reopening, in the recipe and in the window's bodies
                    const auto& pr = host->document().controller().recipe();
                    auto shown = [&] (const std::string& section, const std::string& cell)
                    {
                        w.openParameters (section);
                        const auto* x = w.parameterBody().cell (cell);
                        return x != nullptr && x->format ? x->format (x->value) : std::string();
                    };
                    const auto fadeShown = shown ("8", "fade-out"), gainShown = shown ("9", "gain");
                    w.openParameters ("");
                    check (pr.envelope.fadeOut.frames == paramFade && pr.level.gainDb == -4.5 && fadeShown == "150 ms" && gainShown == "\xe2\x88\x92" "4.5 dB",
                           "reopened, the saved fade-out (" + fadeShown + ") and gain (" + gainShown + ") come back, in the recipe and in the window's bodies");
                    const auto* vs = pr.effects.empty() ? nullptr : std::get_if<sv::recipe::VintageSamplerParams> (&pr.effects.back().params);
                    check (vs != nullptr && vs->machine == sv::recipe::SamplerMachine::mpc60 && vs->drive == 0.3 && c.effects.back().detail == "MPC60 style \xc2\xb7 drive 0.30"
                               && c.effects.back().unavailable.empty(),
                           "reopened, the vintage sampler comes back as the MPC60 style at drive 0.30, available");
                }
                auto* s7 = w.button ("Slices \xe2\x86\x92");
                check (c.slicesToMake == 5 && s7 != nullptr && s7->isAvailable() && s7->getText() == "Slices \xe2\x86\x92 5 virtual samples\xe2\x80\xa6",
                       "Slices \xe2\x86\x92 5 virtual samples\xe2\x80\xa6 is available: five slices, none made yet");
                virtualsBefore = virtualCount();
                if (s7 != nullptr && s7->onClick) s7->onClick();
                auto* prompt = dynamic_cast<juce::AlertWindow*> (juce::Component::getCurrentlyModalComponent());
                check (prompt != nullptr && prompt->getName() == "Make slices?", "Slices \xe2\x86\x92 N asks first (\"Make slices?\")");
                if (prompt != nullptr) prompt->exitModalState (1);   // Make Slices
                break;
            }
            case 22:
            {
                if (waiting (virtualCount() == virtualsBefore + 5)) { --step; break; }
                check (virtualCount() == virtualsBefore + 5, "Make Slices made five virtual samples");
                // each slice: made from the sliced sample, named "<name> S01".., its region its marker's to the next (or the region end)
                const auto& r = host->document().controller().recipe();
                auto q = model->database().prepare ("SELECT s.start_frame, v.recipe_id, v.name, v.variation_of_id FROM virtual_slices s "
                                                    "JOIN virtual_samples v ON v.id = s.slice_virtual_id WHERE s.virtual_id = ? ORDER BY s.seq");
                q.bind (1, slicedId);
                std::vector<std::int64_t> starts { r.region.startFrame };
                starts.insert (starts.end(), expectedMarkers.begin(), expectedMarkers.end());
                std::size_t i = 0;
                bool exact = true, lineage = true, named = true;
                sv::editor::RecipeStore store (model->database());
                while (q.step())
                {
                    const auto rec = store.recipe (q.int64 (1));
                    const auto end = i + 1 < starts.size() ? starts[i + 1] : r.region.endFrame;
                    exact = exact && i < starts.size() && q.int64 (0) == starts[i] && rec && rec->region.startFrame == starts[i] && rec->region.endFrame == end;
                    lineage = lineage && q.int64 (3) == slicedId;
                    char suffix[16];
                    std::snprintf (suffix, sizeof suffix, " S%02d", (int) i + 1);
                    named = named && q.text (2) == host->document().name() + suffix;
                    ++i;
                }
                check (i == 5 && exact, "each slice's recipe region is its marker's frame to the next marker's (the last to the region end), to the frame");
                check (i == 5 && lineage && named, "each slice is a variation of the sliced sample, named \"" + host->document().name() + " S01\" to \"S05\"");
                check (c.slicesToMake == 0 && w.button ("Slices \xe2\x86\x92") != nullptr && ! w.button ("Slices \xe2\x86\x92")->isAvailable(),
                       "with every slice made, Slices \xe2\x86\x92 0 is unavailable with its reason");
                std::size_t again = 99;
                const auto why = host->makeSlicesNow (again);
                check (! why && again == 0 && virtualCount() == virtualsBefore + 5, "making the slices again makes none (no duplicates)");
                // the library's Undo (Edit > Undo in the main window) takes the slices away again
                const auto label = model->undoLabel();
                model->undo();
                host->refreshSliceLinks();
                bool unlinked = true;
                for (const auto& m : storedMarkers()) unlinked = unlinked && std::get<2> (m) == 0;
                check (virtualCount() == virtualsBefore && unlinked && host->editorWindow().content().slicesToMake == 5,
                       "the library's Undo (\"" + label + "\") removes the five slices and their links; the editor offers five again");
                {
                    // follow-up 1: undoing and redoing the marker save in the library reloads the editor's markers, so a
                    // later Save does not store the earlier set again
                    auto& session = host->document().controller().session();
                    const auto saveLabel = model->undoLabel();
                    model->undo();
                    host->refreshSliceLinks();
                    const bool gone = storedMarkers().empty() && session.slices().empty() && ! host->unsaved();
                    model->redo();
                    host->refreshSliceLinks();
                    const bool back = storedMarkers().size() == expectedMarkers.size() + 1 && session.slices() == expectedMarkers && ! host->unsaved();
                    model->undo();
                    host->refreshSliceLinks();
                    const auto again = host->saveNow();
                    check (gone && back && ! again && storedMarkers().empty() && session.slices().empty(),
                           "the library's Undo and Redo of the marker save (\"" + saveLabel + "\") reload the editor's markers; a Save after the Undo stores none again");
                }
                // quitting with unsaved changes (review 03, stream A finding 7): the app's own quit path
                // (MainWindow::requestQuit uses EditorHost::confirmQuit) asks first; Cancel keeps them
                event ({ "stage", 0, 0, "4" });   // Reverse off: an unsaved change
                askQuit ("Cancel", 0);
                break;
            }
            case 23:
                if (awaitingAnswer()) { --step; break; }   // the prompt's answer arrives asynchronously
                check (quitAnswer == 0 && host->document().modified() && savedVersions() == before + 1 + paramSaves,
                       "Cancel in the quit prompt keeps the app open and the change unsaved");
                askQuit ("Don't Save", 2);
                break;
            case 24:
                if (awaitingAnswer()) { --step; break; }   // the prompt's answer arrives asynchronously
                check (quitAnswer == 1 && host->document().modified() && savedVersions() == before + 1 + paramSaves,
                       "Don't Save in the quit prompt lets the app quit and writes nothing");
                askQuit ("Save", 1);
                break;
            case 25:
            {
                if (awaitingAnswer()) { --step; break; }   // the prompt's answer arrives asynchronously
                check (quitAnswer == 1 && ! host->document().modified() && savedVersions() == before + 2 + paramSaves,
                       "Save in the quit prompt saves the change as a new version, then lets the app quit");
                quitAnswer = -1;
                EditorHost::confirmQuit ({ host.get() }, [this] (bool q) { quitAnswer = q ? 1 : 0; });
                check (quitAnswer == 1 && juce::Component::getCurrentlyModalComponent() == nullptr, "with nothing unsaved, quitting asks nothing");
                // The slice markers were undone above, and Redo can still bring them back: closing says so (SV-ENG-047, Review 08).
                host->onClosed = [this] (EditorHost*) { closed = true; };
                host->closeButtonPressed();
                auto* undone = dynamic_cast<juce::AlertWindow*> (juce::Component::getCurrentlyModalComponent());
                check (! closed && undone != nullptr && undone->getName() == "Undone slices", "Close with slice markers undone asks about them (answered Cancel)");
                if (undone != nullptr) undone->exitModalState (0);
                break;
            }
            case 26:
            {
                check (! closed && juce::Component::getCurrentlyModalComponent() == nullptr && storedMarkers().empty(), "Cancel in that question keeps the editor open and changes nothing");
                while (model->canRedo()) model->redo();
                host->refreshSliceLinks();
                check (storedMarkers().size() == expectedMarkers.size() + 1 && ! host->unsaved(), "Edit > Redo brings the undone markers back");
                host->closeButtonPressed();
                host->onClosed = nullptr;
                check (closed && juce::Component::getCurrentlyModalComponent() == nullptr, "Close with nothing unsaved closes at once");
                juce::MemoryBlock sourceAfter;
                const bool read = sourceFile.loadFileAsData (sourceAfter);
                const auto hashAfter = sv::xxh3_128 (sourceAfter.getData(), sourceAfter.getSize()).hex();
                check (sourceBefore.getSize() > 0 && read && sourceAfter == sourceBefore && hashAfter == sourceHashBefore,
                       "the source file is unchanged after opening, editing, saving, playing and slicing (rule 1): xxh3-128 " + hashAfter + ", byte for byte");
                stopTimer();
                std::fprintf (stdout, "%d check(s) failed\n", failures);
                const int rc = failures == 0 ? 0 : 1;
                juce::MessageManager::callAsync ([this, rc] { done (rc); });
                break;
            }
            default: break;
        }
    }
    fs::path out;
    std::unique_ptr<AppModel> model;
    std::unique_ptr<EditorHost> host;
    std::function<void (int)> done;
    std::int64_t sampleId = 0, before = 0;
    int step = 0, failures = 0;
    juce::File sourceFile;
    juce::MemoryBlock sourceBefore;
    bool played = false, closed = false;
    int quitAnswer = -1, answerWaits = 0;
    double positionSeen = 0;
    // P-11
    int waits = 0, midiNote = -1;
    bool qwertyDown = false, chordLow = false, chordHigh = false;
    double expected = 0, other = 0;
    // S-6
    int spectroPhase = 0;
    // PB: the fade-out length set and the versions its save added
    std::int64_t paramFade = 0, paramSaves = 0;
    // follow-up 5: the device rate
    int rateTest = 0;
    bool rateKey = false;
    std::size_t clipsBeforeRate = 0;
    // D-40
    std::vector<std::int64_t> expectedMarkers;
    std::int64_t slicedId = 0, virtualsBefore = 0;
    int reopenWaits = 0;
    std::string sourceHashBefore;
};

/** SV-R26 (Stream A, 14 December 2026): message-thread time of a refresh and of the sidebar rebuild that
    follows it, over a large catalogue, with the interface counts (the Review badge, the sidebar's numbers)
    made where Phase 1 made them ("before": the result count and the Review count in the refresh, the
    sidebar's in its rebuild, on the calling thread) and on the worker ("after"). Wall time around the calls, and the time inside the
    stall monitor's scopes: "count results", "count review queue", "count sidebar", and the arrivals
    ("interface counts arrived", "result count arrived": the worker's counts applied on the message
    thread; an "after" round ends only when they have arrived).
    Then the worker's own time for the same counts, on its own read-only connection. Not a gate:
    measurements for the record (commit, machine and catalogue named by whoever runs it).
    SonicVault --measure-interface --db FILE --peaks FILE [--rounds N] [--phase1-sidebar] */
class InterfaceMeasurement final : private juce::Timer
{
public:
    InterfaceMeasurement (const juce::StringArray& args, std::function<void (int)> finish) : done (std::move (finish))
    {
        AppModel::Options o;
        o.database = argValue (args, "--db").toStdString();
        o.peaks = argValue (args, "--peaks").toStdString();
        o.audio = false;
        o.watchFolders = false;
        o.autoUpdate = false;
        file = o.database;
        rounds = juce::jmax (1, argValue (args, "--rounds", "3").getIntValue());
        model = std::make_unique<AppModel> (o);
        // The application's sidebar is stream B's organisation sidebar (its numbers from its own worker);
        // --phase1-sidebar measures the Phase 1 sidebar of the baselines instead.
        const bool phase1 = args.contains ("--phase1-sidebar");
        model->setOrganisationSidebar (! phase1);
        std::printf ("sidebar: %s\n", phase1 ? "Phase 1 (the baselines)" : "organisation (stream B; the application's)");
        auto& d = model->database();
        std::printf ("catalogue: %lld sample rows, %lld folders, %lld libraries (%lld folded in the sidebar), %lld organisation nodes\n",
                     (long long) d.scalarInt ("SELECT count(*) FROM sample_files"), (long long) d.scalarInt ("SELECT count(*) FROM folders"),
                     (long long) d.scalarInt ("SELECT count(*) FROM libraries"), (long long) d.scalarInt ("SELECT count(*) FROM folders WHERE rel_path = '' AND collapsed = 1"),
                     (long long) d.scalarInt ("SELECT count(*) FROM collection_nodes"));
        std::printf ("%-22s %5s %11s %11s | %12s %12s %13s %15s | %16s\n", "counts", "round", "refresh ms", "sidebar ms",
                     "result count", "review count", "sidebar count", "counts arrived", "numbers shown at");
        model->setCountsOnCallingThread (true);
        (void) model->tree();
        for (int r = 1; r <= rounds; ++r)
        {
            snapshot();
            timeRound();
            report ("on the message thread", r, -1.0);
        }
        model->setCountsOnCallingThread (false);
        (void) model->tree();                  // starts the worker; the first round waits for it
        waitStart = now();
        startTimer (5);
    }
    ~InterfaceMeasurement() override { stopTimer(); model.reset(); }

private:
    static double now() { return juce::Time::getMillisecondCounterHiRes(); }
    void snapshot()
    {
        before.clear();
        for (const auto& t : StallMonitor::get().totals()) before[t.name] = t.totalMs;
    }
    double inScope (const std::string& name) const
    {
        for (const auto& t : StallMonitor::get().totals())
            if (t.name == name) return t.totalMs - (before.count (name) ? before.at (name) : 0.0);
        return 0.0;
    }
    void timeRound()
    {
        const double t0 = now();
        model->refresh (true);
        const double t1 = now();
        (void) model->tree();
        refreshMs = t1 - t0;
        sidebarMs = now() - t1;
        roundStart = t0;
    }
    void report (const char* where, int r, double shownAtMs) const
    {
        std::printf ("%-22s %5d %11.1f %11.1f | %12.1f %12.1f %13.1f %15.1f | ", where, r, refreshMs, sidebarMs,
                     inScope ("count results"), inScope ("count review queue"), inScope ("count sidebar"),
                     inScope ("interface counts arrived") + inScope ("result count arrived"));
        if (shownAtMs < 0) std::printf ("%16s\n", "at once");
        else std::printf ("%13.1f ms\n", shownAtMs);
        std::fflush (stdout);
    }
    void timerCallback() override
    {
        if (model->countsBusy())
        {
            if (now() - waitStart > 120000.0)
            {
                stopTimer();
                std::printf ("the worker's counts had not arrived 120 s after the refresh\n");
                done (1);
            }
            return;
        }
        if (round > 0) report ("on the worker (after)", round, now() - roundStart);
        if (round == rounds)
        {
            stopTimer();
            try
            {
                auto conn = sv::db::Database::open (file, sv::db::Database::Mode::readOnly);
                for (int r = 1; r <= rounds; ++r)
                {
                    sv::search::InterfaceCounts c;
                    const double t0 = now();
                    c = sv::search::countForInterface (*conn, true, true);
                    std::printf ("worker's own time, round %d: %.1f ms (Review %lld, All Samples %lld, %zu libraries, %zu folders counted)\n", r, now() - t0,
                                 (long long) c.review, (long long) c.all, c.libraries.size(), c.folders.size());
                }
                std::printf ("interface counts: %d made on the message thread (before), %d arrived from the worker (after)\n",
                             model->countsMadeOnMessageThread(), model->countsArrivedFromWorker());
                done (0);
            }
            catch (const std::exception& e) { std::printf ("measurement failed: %s\n", e.what()); done (1); }
            return;
        }
        ++round;
        snapshot();
        timeRound();
        waitStart = now();
    }

    std::function<void (int)> done;
    std::unique_ptr<AppModel> model;
    std::string file;
    std::map<std::string, double> before;
    int rounds = 3, round = 0;
    double refreshMs = 0, sidebarMs = 0, roundStart = 0, waitStart = 0;
};

/** Interface stall reproduction (SV-R26): the real window, a full rescan, and scripted actions
    while it runs (a selection deep in a long list, searches, view changes, Library Health, building
    the report), then the interface measurements. Reports; never fails on timing.
    SonicVault --interaction-selftest OUTDIR --db FILE --peaks FILE */
class InteractionSelfTest final : private juce::Timer
{
public:
    InteractionSelfTest (const juce::StringArray& args, std::function<void (int)> finish) : done (std::move (finish))
    {
        out = fs::absolute (sv::utf8ToPath (argValue (args, "--interaction-selftest").toStdString()));
        AppModel::Options o;
        o.database = argValue (args, "--db").toStdString();
        o.peaks = argValue (args, "--peaks").toStdString();
        o.audio = false;
        o.simulatedAudio = true;    // auditions render in real time without a sound card
        o.watchFolders = false;
        o.autoUpdate = false;
        // The whole session is user-initiated work: macOS must not nap the app while it is measured
        // (on a hosted runner the window is never the active app). Recorded in the output.
        beginUserInitiatedActivity ("Interaction self-test");
        std::fprintf (stdout, "macOS App Nap: prevented for the whole self-test (user-initiated activity)\n");
        model = std::make_unique<AppModel> (o);
        main = std::make_unique<MainComponent> (*model);
        main->setSize (1600, 1000);
        window = std::make_unique<juce::DocumentWindow> ("SONIC-VAULT interaction self-test", theme().colour (C::base), 0);
        window->setContentNonOwned (main.get(), true);
        window->setVisible (true);
        model->setView (View::list);
        model->rescan (true, 0, "interaction self-test");
        startTimer (250);
    }
    ~InteractionSelfTest() override { stopTimer(); window.reset(); main.reset(); model.reset(); endUserInitiatedActivity(); }
private:
    void timerCallback() override
    {
        const bool scanning = model->scanRunning();
        if (! scanning) ++cyclesAfterScan;
        const auto total = model->resultCount();
        // Round 6 stress script (SV-R26): scanning combined with auditioning (simulated real-time
        // output), editing and undo (database writes from the interface), searching, view changes,
        // window resizing, navigation deep in a large list, Library Health and the report.
        const int step = action++;
        const int sel = model->selectedIndex();
        const auto selId = model->selectedId();
        switch (step % 16)
        {
            case 0: if (total > 0) model->select ((int) std::min<std::int64_t> (total - 1, 3000 + 37 * (step / 16) % std::max<std::int64_t> (1, total)), true); break;
            case 1: model->setQueryText ("kick"); break;
            case 2: model->setQueryText (""); break;
            case 3: model->setView (View::waveforms); break;
            case 4: if (total > 1) model->select (std::min ((int) total - 1, sel + 1), true); break;      // arrow down: audition
            case 5: model->healthAsync (HealthSection::quality, {}, 5000, true, [] (HealthResult) {}); break;   // as the Library Health window does
            case 6: model->reportAsync ([] (std::string, std::string, std::string) {}); break;                   // as Help › Export does
            case 7: if (selId) { model->setRating (*selId, 1 + step % 5); ++edits; } break;
            case 8: model->setView (View::grid); break;
            case 9: window->setSize ((step / 16) % 2 == 0 ? 1100 : 1600, (step / 16) % 2 == 0 ? 760 : 1000); break;
            case 10: if (selId) { model->clearField (*selId, "category"); ++edits; } break;
            case 11: if (model->canUndo()) { model->undo(); ++edits; } break;
            case 12: if (total > 10) model->select (std::max (0, std::min ((int) total - 1, sel + 9)), true); break;   // page down
            case 13: model->setView (View::list); break;
            case 14: if (selId) { model->setUserNumber (*selId, "bpm", 170.0 + step % 5); ++edits; } break;
            case 15: model->stageCounts(); break;
        }
        if (cyclesAfterScan < 48) return;
        stopTimer();
        int rc = 0;
        try
        {
            fs::create_directories (out);
            const auto md = model->evidenceMarkdown();
            juce::File (juce::String ((out / "interaction.md").string())).replaceWithText (juce::String::fromUTF8 (md.c_str()));
            juce::File (juce::String ((out / "interaction.json").string())).replaceWithText (juce::String::fromUTF8 (model->evidenceJson().c_str()));
            if (model->scanRecords().size() != 1) { std::fprintf (stderr, "scan recorded %d times, expected once (SV-R25)\n", (int) model->scanRecords().size()); rc = 1; }
            {
                // SV-R37: waveforms were drawn in every view of the script; none read the disk or
                // decoded on the interface thread.
                const auto w = model->waveformCounters();
                std::fprintf (stdout, "waveforms: %lld lookups, %lld in memory, %lld requests (%lld merged), %lld disk reads, %lld generations, %lld on the interface thread\n",
                              (long long) w.lookups, (long long) w.memoryHits, (long long) w.requests, (long long) w.requestsMerged,
                              (long long) w.diskReads, (long long) w.generations, (long long) w.interfaceThreadDiskOrDecode);
                if (w.interfaceThreadDiskOrDecode != 0) { std::fprintf (stderr, "waveform disk reads or decoding on the interface thread (SV-R37)\n"); rc = 1; }
                if (w.lookups == 0) { std::fprintf (stderr, "no waveform was drawn (SV-R32)\n"); rc = 1; }
            }
            {
                // Closeout (SV-R38): every audition is attributed to the volume holding its file, and
                // every request is accounted for (played or not, with the reason).
                const auto at = md.find ("Auditions requested in this session");
                std::fputs (at == std::string::npos ? "no audition accounting\n" : (md.substr (at, md.find ("\nCache hits", at) - at) + "\n").c_str(), stdout);
                if (at == std::string::npos) { std::fprintf (stderr, "the report does not account for audition requests\n"); rc = 1; }
                if (md.find ("own volume not checked") != std::string::npos) { std::fprintf (stderr, "an audition was not attributed to its file's own volume (SV-R38)\n"); rc = 1; }
            }
            while (model->canUndo()) model->undo();   // the edits made by the script are undone
            std::fprintf (stdout, "script: %d actions, %d edits or undos\n", action, edits);
            const auto at = md.find ("## Interface responsiveness");
            std::fputs (at == std::string::npos ? "no interface section\n" : md.substr (at, md.find ("## Search latency", at) - at).c_str(), stdout);
        }
        catch (const std::exception& e) { std::fprintf (stderr, "interaction self-test failed: %s\n", e.what()); rc = 1; }
        done (rc);
    }
    fs::path out;
    std::unique_ptr<AppModel> model;
    std::unique_ptr<MainComponent> main;
    std::unique_ptr<juce::DocumentWindow> window;
    std::function<void (int)> done;
    int action = 0, cyclesAfterScan = 0, edits = 0;
};

/** Headless self-test of the evidence path (CI): a full rescan of the given database while the
    30 Hz timer runs, a few searches, the performance check, then the report written to OUTDIR.
    SonicVault --evidence-selftest OUTDIR --db FILE --peaks FILE */
class EvidenceSelfTest final : private juce::Timer
{
public:
    EvidenceSelfTest (const juce::StringArray& args, std::function<void (int)> finish) : done (std::move (finish))
    {
        out = fs::absolute (sv::utf8ToPath (argValue (args, "--evidence-selftest").toStdString()));
        AppModel::Options o;
        o.database = argValue (args, "--db").toStdString();
        o.peaks = argValue (args, "--peaks").toStdString();
        o.audio = false;
        o.watchFolders = false;
        o.autoUpdate = false;
        synthetic = args.contains ("--with-100k");
        model = std::make_unique<AppModel> (o);
        model->rescan (true, 0, "evidence self-test");
        startTimerHz (30);
    }
private:
    void timerCallback() override
    {
        model->poll();
        if (step == 0 && ! model->scanRunning()) { ++step; ticksAfterScan = 0; }
        else if (step == 1 && ++ticksAfterScan > 3)
        {
            for (auto* q : { "", "kick", "jungle bass & breaks around 170", "reese F#", "drum loops 165-180" }) model->setQueryText (q);
            model->startPerformanceCheck ([this] { checkDone = true; });
            ++step;
        }
        else if (step == 2 && checkDone && synthetic && ! syntheticStarted)
        {
            syntheticStarted = true;
            checkDone = false;
            model->startSyntheticBenchmark ([this] { checkDone = true; });
        }
        else if (step == 2 && checkDone)
        {
            // SV-R26: a data change asks for the interface counts; they are made on the worker. All samples, with
            // the sixth selected: the refresh's result count and the selection's new place come from the worker too.
            model->setQueryText ("");
            model->select (std::min (5, (int) model->resultCount() - 1), false);
            refreshSelected = model->selectedId();
            model->refresh (true);
            // SV-R26: a slow drive. Every check of a library's root now waits 1.5 s, on whichever thread makes
            // it; the sidebar rebuild, the result summary and each library's details must not wait for it.
            sv::library::setRootCheckDelayForTests (1500);
            slowChecksBefore = model->libraryChecksArrived();
            const double slowStart = juce::Time::getMillisecondCounterHiRes();
            model->rebuildTree();
            (void) model->tree();
            (void) model->resultSummary();
            for (const auto& l : model->libraries()) (void) model->libraryInfo (l.id);
            slowRootMs = juce::Time::getMillisecondCounterHiRes() - slowStart;
            countsWaitStartMs = juce::Time::getMillisecondCounterHiRes();
            ++step;
        }
        else if (step == 3 && (model->countsBusy() || model->libraryCheckBusy()) && juce::Time::getMillisecondCounterHiRes() - countsWaitStartMs < 20000.0) {}
        else if (step == 3)
        {
            stopTimer();
            int rc = 0;
            try
            {
                fs::create_directories (out);
                const auto md = model->evidenceMarkdown();
                const auto js = model->evidenceJson();
                juce::File (juce::String ((out / "evidence.md").string())).replaceWithText (juce::String::fromUTF8 (md.c_str()));
                juce::File (juce::String ((out / "evidence.json").string())).replaceWithText (juce::String::fromUTF8 (js.c_str()));
                for (auto* needle : { "## Scans in this session", "| full | completed |", "## Interface responsiveness", "Performance check", "## Selection-to-sound latency" })
                    if (md.find (needle) == std::string::npos) { std::fprintf (stderr, "evidence report lacks: %s\n", needle); rc = 1; }
                // SV-R26 (Stream A, 14 December 2026): with a slow drive simulated (step 2), the interface did not
                // wait for the disk; the check of the roots arrived from the worker, with the delay in it.
                {
                    sv::library::setRootCheckDelayForTests (0);
                    auto fail = [&] (const std::string& why) { std::fprintf (stderr, "slow drive: %s\n", why.c_str()); rc = 1; };
                    if (slowRootMs < 0 || slowRootMs >= 83.0) fail ("the message thread took " + std::to_string (slowRootMs) + " ms (limit 83 ms, unchanged)");
                    if (model->libraryChecksArrived() <= slowChecksBefore) fail ("no check of the libraries' roots arrived from the worker");
                    else if (model->lastLibraryCheckMs() < 1500.0) fail ("the simulated delay was not in the worker's check");
                    else std::fprintf (stderr, "slow drive: the sidebar, the summary and %d libraries' details took %.1f ms on the message thread; the roots' check took %.1f ms on the worker\n",
                                       (int) model->libraries().size(), slowRootMs, model->lastLibraryCheckMs());
                }
                // SV-R26 (Stream A, 14 December 2026): the Review badge and the sidebar's numbers are made on
                // the worker, never on the message thread, and they are the counts made directly.
                {
                    auto fail = [&] (const std::string& why) { std::fprintf (stderr, "interface counts: %s\n", why.c_str()); rc = 1; };
                    if (model->countsBusy()) fail ("still counting 20 s after a data change");
                    if (model->countsMadeOnMessageThread() != 0) fail (std::to_string (model->countsMadeOnMessageThread()) + " count(s) made on the message thread");
                    if (model->countsArrivedFromWorker() < 1) fail ("no count arrived from the worker");
                    const auto direct = sv::search::countForInterface (model->database(), true, true);
                    if (model->reviewCount() != direct.review) fail ("Review " + std::to_string (model->reviewCount()) + ", counted directly " + std::to_string (direct.review));
                    // The organisation sidebar (stream B, the application's) makes its numbers on its own worker
                    // (countNodesLater); the rows compared here are the Phase 1 sidebar's.
                    const bool phase1Sidebar = ! model->organisationSidebar();
                    int compared = 0;
                    if (phase1Sidebar)
                    for (const auto& t : model->tree())
                    {
                        std::int64_t want = t.count;
                        auto at = [&] (const std::map<std::int64_t, std::int64_t>& m, std::int64_t k, std::int64_t absent) { const auto it = m.find (k); return it == m.end() ? absent : it->second; };
                        if (t.kind == TreeItem::Kind::all) want = direct.all;
                        else if (t.kind == TreeItem::Kind::library) want = at (direct.libraries, t.libraryId, -1);
                        else if (t.kind == TreeItem::Kind::folder) want = at (direct.folders, t.id, -1);
                        else if (t.kind == TreeItem::Kind::smart) want = at (direct.smartFolders, t.id, -1);
                        else if (t.kind == TreeItem::Kind::collection) { const auto c = at (direct.collections, t.id, 0); want = c > 0 ? c : -1; }
                        else continue;
                        ++compared;
                        if (t.count != want) fail ("\"" + t.label + "\" shows " + std::to_string (t.count) + ", counted directly " + std::to_string (want));
                    }
                    if (phase1Sidebar && compared < 2) fail ("fewer than two sidebar rows to compare");
                    // The browser's result count of the refresh: from the worker, and the count of the current query
                    // (the engine's path; a manual order or an Any smart folder lists its own rows, stream B).
                    const bool enginePath = model->source().kind != SourceKind::collection && model->source().kind != SourceKind::smart;
                    std::int64_t results = -1;
                    if (enginePath)
                    {
                        sv::search::Engine engine (model->database(), model->vocabulary());
                        results = engine.count (model->currentQuery());
                        if (model->resultCountsArrived() < 1) fail ("no result count arrived from the worker");
                        if (model->resultCount() != results) fail ("the browser shows " + std::to_string (model->resultCount()) + " results, counted directly " + std::to_string (results));
                        if (results < 6 || ! refreshSelected || model->selectedId() != refreshSelected) fail ("the selected sample did not stay selected through the refresh");
                    }
                    std::fprintf (stderr, "interface counts: %d from the worker (and %d result counts), %d on the message thread; the Review badge (%lld), %d sidebar numbers and %lld results as counted directly%s\n",
                                  model->countsArrivedFromWorker(), model->resultCountsArrived(), model->countsMadeOnMessageThread(), (long long) model->reviewCount(), compared,
                                  (long long) results, phase1Sidebar ? "" : " (the organisation sidebar's numbers are stream B's, from its own worker)");
                }
                if (synthetic)
                    for (auto& r : model->syntheticBenchmark().results)
                        if (! r.correct || ! r.expected)
                        { std::fprintf (stderr, "benchmark query \"%s\": %lld matches, expected %lld\n", r.name.c_str(), (long long) r.matches, (long long) r.expected.value_or (-1)); rc = 1; }
                if (synthetic && (md.find ("100,000-sample benchmark (Help") == std::string::npos || ! model->syntheticBenchmark().error.empty()))
                { std::fprintf (stderr, "synthetic benchmark missing or failed: %s\n", model->syntheticBenchmark().error.c_str()); rc = 1; }
                if (! model->performanceCheck().error.empty()) { std::fprintf (stderr, "performance check failed: %s\n", model->performanceCheck().error.c_str()); rc = 1; }
                // SV-R25: one scan ran, so exactly one is recorded (the last scan used to be recorded
                // again every 1.5 s after it ended).
                if (model->scanRecords().size() != 1) { std::fprintf (stderr, "scan recorded %d times, expected once\n", (int) model->scanRecords().size()); rc = 1; }
                // Stream D (D-51): the app's own rescan made every analysed file's suggestions (tempo, key, root note,
                // octave check) at this build's method versions, and the Analysis tab of the selected sample lists
                // them. They change no value (sv_tests_ai_dsp_app proves that on the real schema).
                {
                    auto& db = model->database();
                    const auto outdated = sv::library::outdatedSuggestionCount (db);
                    const auto made = db.scalarInt ("SELECT count(DISTINCT sample_id) FROM analysis_stages WHERE stage = 'tempo' AND version = '"
                                                    + sv::library::currentSuggestionVersion ("tempo") + "'");
                    const auto shown = model->selectedId() ? model->detail (*model->selectedId()).suggestions : std::vector<Detail::SuggestionRow>();
                    if (outdated != 0 || made < 1 || shown.size() != sv::library::suggestionStages().size())
                    { std::fprintf (stderr, "suggestions: %lld files with them, %lld outdated, %d rows in the Analysis tab\n", (long long) made, (long long) outdated, (int) shown.size()); rc = 1; }
                    else
                    {
                        std::fprintf (stderr, "suggestions: made for %lld files by the rescan; the selected sample's Analysis tab:\n", (long long) made);
                        for (const auto& r : shown) std::fprintf (stderr, "suggestions:   %s: %s (%s)\n", r.label.c_str(), r.value.c_str(), r.meta.c_str());
                    }
                }
                // Round 6: saved interface preferences survive a restart (written, read back by a new
                // Settings object on the same file).
                {
                    const auto prefsFile = out / "settings-roundtrip.xml";
                    PanelLayout layout; layout.sidebar = 260; layout.inspector = 410; layout.rack = 180; layout.rackHidden = true;
                    BrowserPrefs bp; bp.colType = true; bp.colLibrary = true; bp.waveformRowSize = 3; bp.rackWaveform = true;
                    {
                        Settings w (prefsFile);
                        w.setPanelLayout (layout); w.setView (2); w.setVolume (0.42f); w.setMiddleC4 (true); w.setBrowserPrefs (bp);
                        w.setScrollBars (1); w.setInterfaceScale (1.3f); w.setWindowState ("10 20 1400 900");
                        w.save();
                    }
                    Settings r (prefsFile);
                    const auto rb = r.browserPrefs();
                    const bool same = r.panelLayout() == layout && r.view (0) == 2 && std::abs (r.volume (0) - 0.42f) < 1e-4f && r.middleC4 (false)
                                      && rb.colType && rb.colLibrary && ! rb.colFormat && rb.waveformRowSize == 3 && rb.rackWaveform
                                      && r.scrollBars() == 1 && std::abs (r.interfaceScale() - 1.3f) < 1e-4f && r.windowState() == "10 20 1400 900";
                    if (! same) { std::fprintf (stderr, "settings: saved interface preferences did not read back\n"); rc = 1; }
                    else std::fprintf (stderr, "settings: panel sizes, view, volume, note naming, columns, row size, scroll bars, interface size and window state read back\n");
                }
                // SV-R24, SV-R30, through the interface model the inspector uses: a root note set by
                // you, cleared to none, reset to automatic, then undone and redone, each with its own
                // provenance; the warning never reports your values as missing. Edits are undone at
                // the end, so the library is left as the scan made it.
                {
                    using M = sv::library::UserFieldState::Mode;
                    auto pick = model->database().prepare ("SELECT s.id FROM sample_files s JOIN sample_attributes a ON a.sample_id = s.id"
                                                          " AND a.attr_key = 'root_note' AND a.value_state = 'known' WHERE s.status = 'analysed' ORDER BY s.id LIMIT 1");
                    if (! pick.step()) { std::fprintf (stderr, "edits: no sample with a root note to edit\n"); rc = 1; }
                    else
                    {
                        const auto id = pick.int64 (0);
                        const auto automaticRoot = model->detail (id).row.rootMidi;
                        auto mode = [&] (const char* f) { auto m = model->detail (id).fieldMode; return m.count (f) ? m[f] : M::automatic; };
                        auto expect = [&] (bool ok, const char* what) { if (! ok) { std::fprintf (stderr, "edits: %s\n", what); rc = 1; } };
                        expect (mode ("root_note") == M::automatic, "root note not automatic after the scan");
                        model->setUserNumber (id, "root_note", (double) automaticRoot.value_or (60) + 2);
                        expect (mode ("root_note") == M::manual && model->detail (id).row.rootMidi == automaticRoot.value_or (60) + 2, "set root note");
                        model->clearField (id, "root_note");
                        expect (mode ("root_note") == M::cleared && ! model->detail (id).row.rootMidi, "clear root note");
                        expect (! model->detail (id).warning || model->detail (id).warning->find ("No root note") == std::string::npos, "warning reports a cleared root note as missing");
                        model->resetField (id, "root_note");
                        expect (mode ("root_note") == M::automatic && model->detail (id).row.rootMidi == automaticRoot, "reset root note");
                        model->undo();
                        expect (mode ("root_note") == M::cleared, "undo reset");
                        model->redo();
                        expect (mode ("root_note") == M::automatic && model->detail (id).row.rootMidi == automaticRoot, "redo reset");
                        model->setUserText (id, "key", std::string ("F minor"));
                        const auto w = model->detail (id).warning;
                        expect (mode ("key") == M::manual && (! w || w->find ("not assigned") == std::string::npos), "key set by you");
                        while (model->canUndo()) model->undo();
                        expect (mode ("root_note") == M::automatic && mode ("key") == M::automatic, "undo everything");
                        std::fprintf (stderr, "edits: set, clear, reset, undo and redo checked through the interface model\n");
                    }
                }
                // Stream B, D-39 (owner): collapsing a sidebar row goes through the Organiser (the one writer
                // of collapsed state) and does not consume the editing undo history: no journal step, Edit >
                // Undo offers what it offered before, and toggling again restores the library's state.
                {
                    auto& base = model->database();
                    const auto& rows = model->tree();
                    const auto lib = std::find_if (rows.begin(), rows.end(), [] (const TreeItem& t) { return t.kind == TreeItem::Kind::library; });
                    if (lib == rows.end()) { std::fprintf (stderr, "collapse: no library row in the sidebar\n"); rc = 1; }
                    else
                    {
                        const TreeItem item = *lib;
                        const std::string stateSql = "SELECT collapsed FROM folders WHERE library_id = " + std::to_string (item.libraryId) + " AND rel_path = ''";
                        const char* journalSql = "SELECT count(*) FROM command_journal WHERE command = 'organisation.change'";
                        const auto before = base.scalarInt (stateSql);
                        const auto steps = base.scalarInt (journalSql);
                        const bool couldUndo = model->canUndo();
                        const auto label = model->undoLabel();
                        model->toggleCollapsed (item);
                        const bool toggled = base.scalarInt (stateSql) == 1 - before;
                        const bool outsideHistory = base.scalarInt (journalSql) == steps && model->canUndo() == couldUndo && model->undoLabel() == label;
                        model->toggleCollapsed (item);
                        const bool restored = base.scalarInt (stateSql) == before && base.scalarInt (journalSql) == steps;
                        if (! toggled || ! outsideHistory || ! restored)
                        {
                            std::fprintf (stderr, "collapse: toggled %d, outside the undo history %d, restored %d\n", toggled, outsideHistory, restored);
                            rc = 1;
                        }
                        else std::fprintf (stderr, "collapse: through the organiser, outside the undo history (D-39)\n");
                    }
                }
                // Privacy (SV-R15): the evidence report and the default Library Health export contain no
                // file names, folder paths or library names; the opt-in export does contain file names.
                const auto health = model->healthExport (false);
                const auto healthNamed = model->healthExport (true);
                juce::File (juce::String ((out / "library-health.md").string())).replaceWithText (juce::String::fromUTF8 (health.c_str()));
                auto names = model->database().prepare ("SELECT filename, rel_path FROM sample_files UNION SELECT name, name FROM libraries");
                int checked = 0;
                while (names.step())
                    for (int c = 0; c < 2; ++c)
                    {
                        const auto n = names.text (c);
                        if (n.size() < 6) continue;
                        ++checked;
                        if (md.find (n) != std::string::npos || health.find (n) != std::string::npos)
                        { std::fprintf (stderr, "privacy: a report contains the name \"%s\"\n", n.c_str()); rc = 1; }
                    }
                const auto counts = model->healthCounts();
                if (checked == 0 || counts[(size_t) HealthSection::overview] <= 0) { std::fprintf (stderr, "health: no files to check\n"); rc = 1; }
                if (model->healthEntries (HealthSection::duplicates, {}).size() != (size_t) std::max<std::int64_t> (0, counts[(size_t) HealthSection::duplicates]))
                { std::fprintf (stderr, "health: duplicate list and count disagree\n"); rc = 1; }
                if (counts[(size_t) HealthSection::duplicates] > 0 && healthNamed.find (".wav") == std::string::npos)
                { std::fprintf (stderr, "health: the export with names lists no files\n"); rc = 1; }
                std::fprintf (stderr, "health: %d names checked against the reports; %lld files, %lld duplicates, %lld quality warnings\n", checked,
                              (long long) counts[(size_t) HealthSection::overview], (long long) counts[(size_t) HealthSection::duplicates],
                              (long long) counts[(size_t) HealthSection::quality]);
                // SV-R26 (stream A, 14 December 2026): while an organisation job runs on the worker, interface
                // writes are refused (AppModel::writesBlocked), not left waiting for its write lock on the message
                // thread. A backup is started (the flag is set at once; its end arrives through the message loop,
                // after this step), then a rating and a library fold are tried: neither may change the database.
                // Last in this step, so the job refuses nothing above; closing the model waits for it.
                {
                    auto fail = [&] (const std::string& why) { std::fprintf (stderr, "writes during an organisation job: %s\n", why.c_str()); rc = 1; };
                    auto& base = model->database();
                    const auto sample = base.scalarInt ("SELECT id FROM sample_files WHERE status <> 'trashed' ORDER BY id LIMIT 1");
                    const auto lib = base.scalarInt ("SELECT library_id FROM sample_files WHERE id = " + std::to_string (sample));
                    auto rating = [&] { return base.scalarInt ("SELECT COALESCE((SELECT rating FROM sample_user WHERE sample_id = " + std::to_string (sample) + "), 0)"); };
                    auto folded = [&] { return base.scalarInt ("SELECT collapsed FROM folders WHERE library_id = " + std::to_string (lib) + " AND rel_path = ''"); };
                    const auto ratingBefore = rating(), foldedBefore = folded();
                    if (model->writesBlocked()) fail ("writes refused before any organisation job");
                    model->backupLater (out / "writes-blocked-check.svbackup", {}, [] (sv::Result<void>) {});
                    const auto why = model->writesBlocked();
                    if (! why) fail ("no organisation job seen after a backup was started");
                    model->setRating (sample, ratingBefore == 5 ? 4 : 5);
                    TreeItem item;
                    item.kind = TreeItem::Kind::library;
                    item.libraryId = lib;
                    item.id = lib;
                    model->toggleCollapsed (item);
                    if (rating() != ratingBefore) fail ("the rating was changed");
                    if (folded() != foldedBefore) fail ("the library was folded");
                    if (sample <= 0) fail ("no sample to try");
                    else if (why && rating() == ratingBefore && folded() == foldedBefore)
                        std::fprintf (stderr, "writes during an organisation job: a rating and a fold refused (%s)\n", why->c_str());
                }
                std::fputs (md.c_str(), stdout);
            }
            catch (const std::exception& e) { std::fprintf (stderr, "evidence self-test failed: %s\n", e.what()); rc = 1; }
            model.reset();
            done (rc);
        }
    }
    fs::path out;
    std::unique_ptr<AppModel> model;
    std::function<void (int)> done;
    int step = 0, ticksAfterScan = 0;
    bool checkDone = false, synthetic = false, syntheticStarted = false;
    double countsWaitStartMs = 0;   // SV-R26: when the self-test asked for new interface counts
    std::optional<std::int64_t> refreshSelected;   // SV-R26: the sample selected when it did
    double slowRootMs = -1;                         // SV-R26: message-thread time with a slow drive simulated
    int slowChecksBefore = 0;
};

class PreferencesPanel final : public juce::Component
{
public:
    PreferencesPanel (AppModel& m, Settings& st, std::function<void()> changed, std::function<void (float)> scaleChosen = {})
        : model (m), settings (st), onChanged (std::move (changed)), onScale (std::move (scaleChosen))
    {
        if (auto* devices = model.audioDevices())
        {
            selector = std::make_unique<juce::AudioDeviceSelectorComponent> (*devices, 0, 0, 2, 2, true, false, true, false);
            addAndMakeVisible (*selector);
        }
        naming.setButtonText ("Show middle C (MIDI 60) as C4 instead of C3");
        naming.setToggleState (model.c4IsMiddleC(), juce::dontSendNotification);
        naming.onClick = [this] { model.setC4IsMiddleC (naming.getToggleState()); };
        addAndMakeVisible (naming);

        // Owner decision 43 b (D-58): the whole interface at 115 %, applied at once and remembered. View > Interface Size
        // has the same setting with more steps; both show what is in force.
        larger.setButtonText ("Larger interface (115 %); other sizes are in View > Interface Size");
        larger.setToggleState (std::abs (settings.interfaceScale() - 1.15f) < 0.01f, juce::dontSendNotification);
        larger.onClick = [this]
        {
            // after this click has been handled: every window, this one too, is laid out again
            juce::MessageManager::callAsync ([scale = onScale, on = larger.getToggleState()] { if (scale) scale (on ? 1.15f : 1.0f); });
        };
        larger.setEnabled (onScale != nullptr);
        addAndMakeVisible (larger);

        // D-62: where the edits and the audio dragged out are kept
        storageLabel.setText ("Your edits are kept in the app's library file, without a copy of the audio.", juce::dontSendNotification);
        addAndMakeVisible (storageLabel);
        storage.onClick = [this] { showStorage (model, draggedAudioFolder()); };
        addAndMakeVisible (storage);

        // D-24: scroll bars follow the macOS setting unless chosen here.
        scrollLabel.setText ("Scroll bars", juce::dontSendNotification);
        addAndMakeVisible (scrollLabel);
        scroll.addItem ("Follow the macOS setting", 1);
        scroll.addItem ("Always show", 2);
        scroll.addItem ("Show only under the pointer", 3);
        scroll.setSelectedId (settings.scrollBars() + 1, juce::dontSendNotification);
        scroll.onChange = [this]
        {
            const int mode = scroll.getSelectedId() - 1;
            settings.setScrollBars (mode);
            Theme::setScrollBars ((Theme::ScrollBars) mode);
            if (onChanged) onChanged();
        };
        addAndMakeVisible (scroll);

        // Round 4, Q2: provisional DC offset thresholds (linear, on |dc| - uncertainty).
        dcLabel.setText ("DC offset levels (informational, potential, warning, significant)", juce::dontSendNotification);
        addAndMakeVisible (dcLabel);
        const auto t = model.dcThresholds;
        const double values[] = { t.info, t.potential, t.warning, t.significant };
        for (int i = 0; i < 4; ++i)
        {
            dc[i].setText (juce::String (values[i], 3), false);
            dc[i].setInputRestrictions (6, "0123456789.");
            dc[i].onFocusLost = dc[i].onReturnKey = [this] { applyDc(); };
            addAndMakeVisible (dc[i]);
        }
        setSize (620, selector ? 614 : 254);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (8);
        auto dcRow = r.removeFromBottom (30);
        for (int i = 3; i >= 0; --i) { dc[i].setBounds (dcRow.removeFromRight (80)); dcRow.removeFromRight (6); }
        r.removeFromBottom (4);
        dcLabel.setBounds (r.removeFromBottom (24));
        r.removeFromBottom (6);
        auto sRow = r.removeFromBottom (30);
        scrollLabel.setBounds (sRow.removeFromLeft (120));
        scroll.setBounds (sRow.removeFromLeft (300));
        r.removeFromBottom (6);
        larger.setBounds (r.removeFromBottom (32));
        r.removeFromBottom (6);
        naming.setBounds (r.removeFromBottom (32));
        r.removeFromBottom (6);
        auto stRow = r.removeFromBottom (30);
        storage.setBounds (stRow.removeFromRight (110));
        storageLabel.setBounds (stRow);
        if (selector) selector->setBounds (r);
    }
private:
    void applyDc()
    {
        sv::analysis::DcThresholds t;
        double v[4];
        for (int i = 0; i < 4; ++i) v[i] = dc[i].getText().getDoubleValue();
        if (! (v[0] > 0 && v[0] < v[1] && v[1] < v[2] && v[2] < v[3] && v[3] < 1.0))
        {
            const auto cur = model.dcThresholds;
            const double back[] = { cur.info, cur.potential, cur.warning, cur.significant };
            for (int i = 0; i < 4; ++i) dc[i].setText (juce::String (back[i], 3), false);
            return;   // each level must be larger than the one before
        }
        t.info = v[0]; t.potential = v[1]; t.warning = v[2]; t.significant = v[3];
        model.dcThresholds = t;
        settings.setDcThresholds (t);
        if (onChanged) onChanged();
    }
    AppModel& model;
    Settings& settings;
    std::function<void()> onChanged;
    std::function<void (float)> onScale;
    std::unique_ptr<juce::AudioDeviceSelectorComponent> selector;
    juce::ToggleButton naming, larger;
    juce::Label scrollLabel, dcLabel, storageLabel;
    juce::TextButton storage { juce::String::fromUTF8 ("Storage\xE2\x80\xA6") };
    juce::ComboBox scroll;
    juce::TextEditor dc[4];
};

// What this test build does and does not do (§21: implemented functionality and placeholders must be
// clearly distinguished). The integrated build (integration/2026-12-14): Phase 1 plus Stream B's organisation,
// Stream C's sample editor and Stream F's export (D-51), which the app links; Stream E's similarity service is
// linked (the inspector's Similar tab, D-51) and Stream D's suggestions run in the scan; no AI model engine is linked.
// Each new "works" line is backed by a test or a self-test check; the Phase 1 lines keep the wording of the
// accepted Phase 1 build, and the few with no automated test are named in the integration-work/A-status record. Keep in
// step with docs/parallel/TESTING-THE-INTEGRATED-BUILD.md (and docs/phase-1/TESTING-ON-YOUR-MAC.md for
// the Phase 1 lines). Plain ASCII: juce::String reads a const char* as ASCII.
const char* const buildStatusText =
    "THIS BUILD: " SV_PRODUCT_NAME " " SV_VERSION " " SV_BUILD_NAME "\n\n"
    "A beta test build: Phase 1 with the library organisation, the sample editor, suggestions from the audio, duplicates "
    "and similar sounds, and export added. Nothing after Phase 1 is accepted yet. This list says what you can use and "
    "what is only shown.\n\n"
    "WORKS IN THIS BUILD\n\n"
    "Library (as in Phase 1)\n"
    "- Add library folders. They are only read: the app never changes, moves, renames or tags your files.\n"
    "- Background scanning: format, peak, RMS, loudness, true peak, silence, clipping and pitch; tempo and root note from "
    "names, folders and embedded chunks. Pause, resume, rescans of new and changed files, missing and offline drives.\n"
    "- Browser: list, compact, waveforms, grid and cards views, with keyboard navigation.\n"
    "- Search: words, categories, tempo ranges (165-180, around 170) and notes (F#).\n"
    "- Audition: click or use the arrow keys; Space plays and stops; loop and volume.\n"
    "- Inspector: evidence and measurements; edit category, content type, root note, tempo, key, rating, favourite, tags "
    "and notes. Your edits survive rescans. The Analysis tab says which method measured each value and whether it is current.\n"
    "- Favourites, duplicates and missing files: the icons in the rail at the far left. The Review tab lists samples with "
    "conflicting or weak evidence.\n"
    "- Updates after a new version: names, folders and content types are reclassified without decoding (with progress), "
    "and only measurements whose method changed are redone.\n"
    "- Drag a sample out of the browser (not yet tested in DAWs; please report what happens).\n"
    "- Library Health window (Library menu): overview, analysis status by stage, decode failures (with what was tried), "
    "unsupported, missing, offline drives, duplicates, audio quality warnings and performance, with search, Reveal in Finder, "
    "Retry Analysis, Retry All Failed and export.\n"
    "- Library purpose (samples, reference music, mixed) and management: right-click a library to rename, rescan, "
    "re-analyse, reveal, change location, disable or remove it. Removing never deletes audio.\n"
    "- Database backup, audio and MIDI settings, C3 or C4 note naming.\n"
    "- View menu: list columns, waveform row height, large waveform in the module rack, interface size.\n"
    "- Panels: drag the thin gaps between panels to resize them, double-click a gap to hide or show a panel, "
    "or use the View menu. Sizes, window position, view and volume are remembered.\n"
    "- Evidence: Help > Run Performance Check, Help > Run 100,000-Sample Search Benchmark and\n"
    "  Help > Export Health and Engineering Report.\n\n"
    "Libraries, Groups and Collections\n"
    "- Libraries, with their folders, are at the top left and their samples beside them. Groups are below, with the samples of "
    "the folder you chose there. Drag the bar between the two halves up or down; double-click it for equal halves.\n"
    "- Drag folders from the Finder onto Libraries to add them. The files stay where they are.\n"
    "- In Groups, + makes a divider or a folder. A divider is a heading that you can close; it holds folders, and folders hold "
    "folders and samples. Right-click a row to rename it, give it a colour, an icon (built in, or a PNG of your own) or a "
    "description, duplicate, move or delete it.\n"
    "- Drag rows to reorder or nest them. Drag samples onto a folder in Groups: from a library they are added, from another "
    "folder in Groups they are moved (Option copies). Closed dividers and folders open while you drag over them.\n"
    "- The Collections tab has your collections, smart folders, song projects and pack projects.\n"
    "- Smart folders: rules (category, tempo, root note, genre, rating, words, where) matching all or any of them, with a live count and preview.\n"
    "- Saved searches: the magnifier at the left of the search field.\n"
    "- Every organisation change is one step of Edit > Undo and Redo. Organising never changes, moves or copies your audio files.\n"
    "- File > Back Up Organisation and Restore Organisation. A restore is added as a new group unless you choose to replace.\n"
    "- In a folder or collection, right-click a sample: Remove from it (or press Delete), Move to or Copy to another; an edited sample "
    "can also be added elsewhere as a linked reference (one edited sample in both places), and made independent again. Removing "
    "never deletes audio. Play in order (beside Order: Manual) plays the rows one after another. After you click a row "
    "in Groups, Return renames it.\n"
    "- File > Export Collection and Import Collection: a collection as a file to share (without the audio).\n"
    "- Edited samples and slices (virtual samples) in a folder or collection: listed with their own name, length, root and tempo "
    "and marked Virtual (Source offline when their source's drive is offline). Click one or press Space to hear it (it is rendered "
    "first); Cmd-E or a double-click opens it in the sample editor. Selecting one shows its Info in the inspector: change its "
    "name, rating, favourite, colour and notes there.\n\n"
    "Sample editor\n"
    "- Edit > Open in Sample Editor (Cmd-E) opens the selected sample in the sample editor. Edits are recipes: "
    "the original file is never changed.\n"
    "- Crop (drag the region markers), reverse, transpose by speed (pitch and length change together) and normalise "
    "to -0.3 dBFS. Each edit is one step of the editor's own history: Cmd-Z in the editor undoes only the editor's edits.\n"
    "- Fades, gain, the equaliser and stereo width: click the Fades or Gain row, or an equaliser or a stereo width, to "
    "set fade lengths, curves and tension, gain in dB, the equaliser's bands and the width. Each change is one step of "
    "the editor's history. An edit that cannot be made is refused, and the reason is shown over the waveform. How these "
    "settings look is not approved by you yet (PB-1 to PB-10).\n"
    "- Vintage sampler: + Add in the Effects header adds it; click it to choose the SP-1200, MPC60 or S1000 style and set "
    "Drive and Mix. The styles are inspired by those samplers and measured against Sonic Vault's own specification; no "
    "hardware emulation is claimed. How its settings look is not approved by you yet (PB-11).\n"
    "- Save writes a new version to your library; earlier versions are listed and can be opened again.\n"
    "- Save & Add makes a new, separate edited sample and puts it in the folder, collection or pack you choose, in one step of Edit > Undo. "
    "A new folder can be made there. The folder used last is offered; nothing is added until you press the button.\n"
    "- Opening an original starts a new edit of it; its edited versions are named at the top and open with a click. An edited sample opens as you left it.\n"
    "- The editor opens inside the main window, beside your folders, when there is room for all its controls; else in a window of its own. "
    "A button moves it from one to the other.\n"
    "- Play the processed result (A) or the original (B), with loop.\n"
    "- The editor opens stopped: a sample that was playing in the lists ends. While the editor lies over the lists, Play and Stop in the "
    "strip below it are the editor's.\n"
    "- Open Original starts a new edit of the original file and leaves this one open as it is. Locate Original shows its row in the "
    "library's list. Reveal Original in Finder shows the file. Storage says where your edits and the audio dragged out are kept.\n"
    "- The Spectrogram tab shows the processed result (A) or the original (B) as a spectrogram. Its design is not approved "
    "by you yet.\n"
    "- Drag the tile under Save & Add onto a folder in Groups or a collection to put the edited sample there. A saved edited sample with "
    "unsaved changes asks to save first. One step of Edit > Undo.\n"
    "- Drag the same tile out to the Finder or a DAW: it gives a 24-bit WAV copy of your edits as they are now, saved or not.\n"
    "- Slicing: markers by Transients, Beat grid or Equal division, or placed by hand. Detecting again keeps the markers "
    "you placed. Markers are saved with the sample. \"Slices -> N virtual samples\" makes one edited sample per slice and can "
    "put them in a folder or collection; Edit > Undo in the main window takes them away again.\n"
    "- Keyboard: the on-screen keys, the computer keyboard (A W S E D F T G Y H U J K O L P ; with Z and X for the octave) "
    "and MIDI (to the editor window used last) play the sample transposed from its root note, or its slices "
    "(Keys play Slices). Up to 16 notes sound at once, each at its velocity: MIDI's, 100 for the computer keys, "
    "and for the on-screen keys by where you press (lower is louder).\n\n"
    "Suggestions from the audio (Stream D)\n"
    "- Tempo, key and root note measured from the audio, and a check of the measured pitch's octave. New and changed "
    "files are measured as part of their scan. Your existing library is measured only when you choose Library > Measure "
    "Suggestions, or with a full rescan: opening the app never starts it (provisional, your question D-11). "
    "The Analysis tab lists them under \"Suggested from the audio (not applied)\", with the method and version that made "
    "each one and its raw score. They are suggestions only: they never change a value, yours or automatic. They were "
    "tested on generated sounds only, so their accuracy on real samples is not known yet.\n\n"
    "Duplicates and similar sounds (experimental; the inspector's Similar tab)\n"
    "- After a scan, each decoded sound is analysed for similarity in the background, paused while a scan runs or analysis "
    "is paused. The files are only read.\n"
    "- Copies of the selected sample: the tab says first whether there are identical files (the same bytes) or files with the "
    "same audio (other bytes, the same decoded audio), then lists each with its library, folder and drive state. Library > "
    "Review Duplicates lists every such group in all your libraries; \"Keep this one\" there is a note to yourself. Nothing "
    "is ever deleted, moved, replaced or merged.\n"
    "- Experimental suggestions, one switch in the tab, off unless you turn it on: near duplicates, repitched copies and other "
    "notes. They were tested on computer-generated sounds only and can suggest sounds that are not copies. Near duplicate is "
    "the same sound after a gain change, trim, sample-rate conversion or re-encoding, checked with an audio fingerprint and "
    "shown with its score; Not a duplicate, Is a duplicate and Undo record your decision, which is kept and wins over later "
    "analysis. Identical files, same audio and closest matches do not depend on the switch.\n"
    "- Closest matches: the sounds nearest to the selected one, compared by Spectral or Pitch-independent features. These "
    "are DSP measurements, not an AI model; how well they find musically similar sounds has not been measured on real "
    "libraries. Click a match to hear it.\n"
    "- Repitched copies and other notes (with the experimental suggestions on): Repitched copy (the same sound played faster or slower, so its pitch and length "
    "changed together) and Same sound, other note (the same sound at another pitch with its length kept, or another note "
    "of one instrument), found among the closest sounds and checked by decoding both. The note names are shown only when "
    "you set the root notes. Hide Same sound, other note with its own switch. Experimental: measured on generated audio only.\n\n"
    "Export and sample packs (Stream F; the export screens are built to the proposed designs, not yet approved)\n"
    "- File > Export exports the collection, pack project, smart folder or folder chosen in the sidebar, or the browser's library "
    "folder; File > Export Selection the selected sample or edited version; the editor's Export Audio writes your edits as they are now, "
    "saved or not, and its export screen takes the saved version. The Pack builder "
    "tab lists your pack projects and collections with Export and Kit builder.\n"
    "- Target profiles: a generic folder, SFZ and Decent Sampler, and draft profiles for the MPC, Polyend Tracker, M8, Push 3, "
    "P-6 and MC-101/707. Every device profile is UNTESTED ON THE DEVICE: the screens, the manifest and the report say so, "
    "and Sonic Vault does not claim that a device loads the export.\n"
    "- Keep every file as it is (copied byte for byte), or convert only what the target does not take (sample rate, bit depth; "
    "TPDF dither only when reducing). Folder or ZIP; names for the target's file system; clashes add _2, skip or stop; the "
    "manifest inside, beside or not written. Edited versions are rendered from their recipes.\n"
    "- Programs beside the samples: SFZ, Decent Sampler and MPC (.xpm). MPC programs are written from public format knowledge "
    "only: HARDWARE COMPATIBILITY UNVERIFIED (your reference .xpm files have not arrived).\n"
    "- Checks before anything is written (space, not inside a library, name case on the destination, clashes, path lengths, "
    "pack QA), with the reasons when the export cannot start. The export runs in the background with progress and Stop; "
    "afterwards every written file is read back and checked against the plan (format, length, rate, word length, checksum), "
    "and the job is recorded in your library.\n"
    "- Kit builder (File > Kit Builder): 16 pads from a collection or folder, velocity layers, round robins, issues, SFZ, Decent Sampler "
    "or MPC program. Drop samples from the browser or the Finder onto a pad to add them.\n"
    "- Previews (the export sheet's Previews button): each file as the export will write it, rendered once into the render cache "
    "and reused by the export; Source and As exported switch while playing, level matched.\n"
    "- Right-click a folder, collection, project or smart folder in the sidebar, or a library's folder: Export.\n\n"
    "SHOWN BUT NOT WORKING YET (placeholders)\n\n"
    "- Collections tab (top of the window): only a message. Collections, folders and projects are made and used in the "
    "sidebar.\n"
    "- Export: mono conversion is not offered yet (its method is not validated).\n"
    "- Export: the pack metadata editor, naming templates and batch variations, and the "
    "kept-renders cleanup are not in the window yet. In the editor, Render to store is unavailable, with its reason.\n"
    "- Edited samples and slices are shown only in the folders and collections you put them in: not under their original, "
    "in the library list or in search yet. They cannot be deleted yet, only removed from a folder or collection.\n"
    "- A shared collection file does not carry the audio yet.\n"
    "- Transparent time stretching and pitch shift that keeps the length: unavailable until the stretcher passes its quality test (S-5). "
    "Classic Akai style is a character effect: the pitch is not guaranteed, and above \xc3\x97" "1 the end can have gaps. No hardware emulation is claimed. The vintage sampler's S950 and Amiga "
    "styles are listed but unavailable until you decide their sample rate (C-16).\n"
    "- Editor effects other than fades, gain, the equaliser, stereo width, the filter and the vintage sampler: the compressor, saturation and the "
    "soft clipper are not implemented. The transient shaper cannot be added or switched on yet: it has no controls. A sample that already "
    "has one is played and exported with it. DC removal is unavailable.\n"
    "- The keyboard's root note is the sample's own, or C3 (MIDI 60) when it has none; the editor cannot set it yet, "
    "and the playable zone is fixed at an octave each way.\n"
    "- The module rack and the keyboard in the main window show the original only and do not play; editing and "
    "keyboard playback are in the sample editor.\n"
    "- Find Similar Sounds: Overall and the other Compare by modes (they need an audio embedding model), the similarity "
    "map, the threshold slider, filters and A/B compare are not available.\n"
    "- AI classification: not connected to the app in this build. Key, tempo and root note from the audio are "
    "suggestions only (see above); they cannot be applied with one click yet.\n"
    "- Named saved layouts, density settings and column reordering.\n";

/** --build-info: what this executable is, for checking a packaged app against its commit. */
int printBuildInfo()
{
    std::printf ("SONIC-VAULT %s\ncommit %s\nschema %d\n", SV_VERSION, SV_GIT_COMMIT, sv::db::builtinMigrations().back().version);
   #if JUCE_MAC
    int translated = 0;                                          // Review 14, ruling 3: what THIS process runs as. No answer: not translated (Apple's rule)
    size_t size = sizeof translated;
    if (sysctlbyname ("sysctl.proc_translated", &translated, &size, nullptr, 0) != 0) translated = 0;
    #if defined (__arm64__)
    std::printf ("process arm64, %s\n", translated == 1 ? "translated" : "native");
    #else
    std::printf ("process x86_64, %s\n", translated == 1 ? "translated by Rosetta" : "native");
    #endif
   #endif
    std::fflush (stdout);
    return 0;
}

/** --check-database FILE: opens a library database exactly as the app does at start-up (an older
    schema is backed up, then upgraded; a newer one is refused and left untouched) and reports the
    result. Used by CI on the app taken out of the final DMG. Exit 0 when opened, 3 when refused. */
int checkDatabase (const std::string& file)
{
    try
    {
        sv::db::MigrationReport r;
        auto db = sv::db::openLibraryDatabase (file, &r);
        std::printf ("schema %d -> %d (this build: %d)\n", r.fromVersion, r.toVersion, sv::db::builtinMigrations().back().version);
        if (r.backup) std::printf ("backup %s\n", r.backup->string().c_str());
        std::printf ("samples %lld\n", (long long) db->scalarInt ("SELECT count(*) FROM sample_files"));
        std::fflush (stdout);
        return 0;
    }
    catch (const std::exception& e)
    {
        std::fprintf (stderr, "refused: %s\n", e.what());
        return 3;
    }
}

/** The start-up error, with this executable's identity so an older copy of the app is easy to spot. */
juce::String databaseOpenError (const std::string& what)
{
    juce::String t (what);
    t << "\n\nThis copy of SONIC-VAULT: build " << SV_GIT_COMMIT << ", database schema " << sv::db::builtinMigrations().back().version << ".";
    if (juce::String (what).contains ("newer than this build"))
        t << "\n\nYour library was upgraded by a newer SONIC-VAULT build. You are opening an older copy of the app."
             " Quit it and open the newer one (its Help › About This Build shows the commit), for example the one installed from the latest disk image.";
    t << "\n\nNothing has been changed. The database is in your Application Support folder.";
    return t;
}

juce::String aboutText()
{
    juce::String t;
    t << SV_PRODUCT_NAME << " " << SV_VERSION << " (" << SV_BUILD_NAME << ")\n\n"
      << "Git commit: " << SV_GIT_COMMIT << "\n"
      << "Database schema: " << sv::db::builtinMigrations().back().version << "\n"
#if defined(__arm64__) || defined(__aarch64__)
      << "Architecture: Apple Silicon (arm64)\n"
#else
      << "Architecture: x86_64\n"
#endif
      << "Requires: macOS 13 Ventura or later\n"
      << "Running on: " << juce::SystemStats::getOperatingSystemName() << "\n\n"
      << "Library database, settings and log: " << juce::String (sv::platform::appDataFolder().string()) << "\n"
      << "Waveform cache: " << juce::String (sv::platform::cacheFolder().string()) << "\n\n"
      << "Your sample folders are only read. The app makes no network connections.\n"
      << "Private, closed-source, personal-use software by Twisted Genetics.";
    return t;
}

class TextPanel final : public juce::Component
{
public:
    explicit TextPanel (const juce::String& text)
    {
        editor.setMultiLine (true);
        editor.setReadOnly (true);
        editor.setScrollbarsShown (true);
        editor.setCaretVisible (false);
        editor.setFont (theme().font (F::body));
        editor.setColour (juce::TextEditor::backgroundColourId, theme().colour (C::panel));
        editor.setColour (juce::TextEditor::textColourId, theme().colour (C::ink));
        editor.setColour (juce::TextEditor::outlineColourId, theme().colour (C::line));
        editor.setText (text, false);
        addAndMakeVisible (editor);
        setSize (680, 560);
    }
    void resized() override { editor.setBounds (getLocalBounds().reduced (8)); }
private:
    juce::TextEditor editor;
};

class MainWindow final : public juce::DocumentWindow, public juce::MenuBarModel
{
public:
    MainWindow (const juce::String& name, AppModel& m, Settings& st)
        : DocumentWindow (name, theme().colour (C::base), DocumentWindow::allButtons), model (m), settings (st)
    {
        setUsingNativeTitleBar (true);
        exports = std::make_unique<ExportHost> (model);   // Stream F (D-51): export, kits and the render store
        content = std::make_unique<MainComponent> (model);
        content->makePackBuilder = [this] () -> std::unique_ptr<juce::Component>   // Stream F hook (D-51)
        {
            auto panel = std::make_unique<PackBuilderPanel> (*exports, [this] (sv::exp::ExportScope s) { showExport (std::move (s)); },
                                                             [this] (std::vector<sv::exp::ItemRef> items, std::string name) { showKitBuilder (std::move (items), std::move (name)); },
                                                             [this] { return exportScope (true); });
            panel->onChooseInBrowse = [this]
            {
                // Leaving the tab deletes the panel, and with it this function and what it captured: only the local is used after.
                auto& main = *content;
                main.topBar().activeTab = 0;
                main.selectTab (0);
                main.topBar().repaint();
                main.browser().grabKeyboardFocus();
            };
            return panel;
        };
        content->browser().onExportSelection = [this] { if (auto scope = exportScope (true)) showExport (std::move (*scope)); };   // SV-BETA-022
        content->sidebarView().onAddLibrary = [this] { menuItemSelected (1, 0); };   // D-61: the plus of the Libraries heading
        content->sidebarView().onExportNode = [this] (std::int64_t node, std::string name)   // Stream F (D-51): right-click > Export
        {
            sv::exp::ExportScope scope;
            scope.kind = sv::exp::ExportScope::Kind::node;
            scope.node = { node };
            scope.label = std::move (name);
            showExport (std::move (scope));
        };
        content->sidebarView().onExportLibraryFolder = [this] (std::int64_t library, std::string relPath, std::string name)
        {
            sv::exp::ExportScope scope;
            scope.kind = sv::exp::ExportScope::Kind::libraryFolder;
            scope.libraryId = library;
            scope.relPath = std::move (relPath);
            scope.label = std::move (name);
            showExport (std::move (scope));
        };
        // D-61: the lower sample list and the Groups tree
        content->groupsBrowser().onExportSelection = content->browser().onExportSelection;
        content->setPanelLayout (settings.panelLayout());
        content->onLayoutChanged = [this] { settings.setPanelLayout (content->panelLayout()); menuItemsChanged(); };
        content->onOpenEditor = [this] { openEditor(); };   // E-6: Command-E on the browser
        // SV-BETA-010: the Similar tab's way to the library-wide review, and to a copy in the browser
        content->inspector().similarPanel().onReviewDuplicates = [this] (std::optional<std::int64_t> sample) { reviewDuplicates (sample); };
        model.onSamplesRemoved = [this]                        // SV-ENG-005: windows of their own list samples too
        {
            if (health && health->isVisible()) health->refresh();      // a hidden one reads again when it is shown
            if (duplicateReview && duplicateReview->isVisible()) duplicateReview->refresh();
            content->inspector().similarPanel().refresh();
        };
        content->inspector().similarPanel().onShowInBrowser = [this] (std::int64_t sample) { showInBrowser (sample); };
        content->onEditorTileDropped = [this] (std::int64_t token, std::int64_t node) { editorTileDropped (token, node); };   // doc 10
        if (auto* groups = content->groupsPanel())                  // D-61: the tile dropped in Groups, on a divider with the new folder's name
            groups->onEditorTileTo = [this] (std::int64_t token, sv::virt::Destination where)
            {
                for (auto& e : editors) if (e->tileToken() == token) { e->addTo (where); return; }
            };
        if (auto* groups = content->groupsPanel())                  // SV-ENG-023
            groups->onEditorTileAnswered = [this] (std::int64_t token)
            {
                for (auto& e : editors) if (e->tileToken() == token && ! e->docked()) { e->bringForward(); return; }
            };
        EditorHost::prefersWindow = settings.editorInWindow();      // D-61
        EditorHost::windowPlace = settings.editorWindowPlace();
        content->onEditorAreaChanged = [this]
        {
            // after this layout: an editor that no longer fits leaves the window, which lays it out again
            juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MainWindow> (this)]
            {
                if (safe == nullptr) return;
                safe->fitListsToEditor();
                for (auto& e : safe->editors) e->dockAreaChanged();
            });
        };
        model.editorTransport = [this] (bool toggle)       // D-62: the strip below an editor inside this window is that editor's
        {
            for (auto& e : editors) if (e->docked()) { if (toggle) e->togglePlay(); else e->stopPlaying(); return true; }
            return false;
        };
        model.beforeLibraryGoes = [this] (std::int64_t library, std::function<void (bool)> then)     // D-63
        {
            std::vector<juce::Component::SafePointer<EditorHost>> of;
            for (auto& e : editors)
                if (model.database().scalarInt ("SELECT library_id FROM sample_files WHERE id = " + std::to_string (e->sampleId())) == library) of.emplace_back (e.get());
            EditorHost::confirmQuit (std::move (of), std::move (then));
        };
        content->onKeysForEditor = [this] { for (auto& e : editors) if (e->docked()) e->keysChanged(); };     // SV-ENG-042
        content->onSpaceForEditor = [this] { for (auto& e : editors) if (e->docked()) { e->spacePressed(); return; } };     // R06-01
        content->onChosenBehindEditor = [this]
        {
            for (auto& e : editors) if (e->docked()) e->editorWindow().showHint ("The lists show it when you close the sample editor.");
        };
        setContentNonOwned (content.get(), false);
        setResizable (true, true);
        setResizeLimits (1200, 760, 10000, 10000);
        centreWithSize (1600, 1000);
        if (settings.windowState().isNotEmpty()) restoreWindowStateFromString (settings.windowState());
#if JUCE_MAC
        juce::MenuBarModel::setMacMainMenu (this);
#else
        setMenuBar (this);
#endif
        setVisible (true);
        content->browser().grabKeyboardFocus();
    }
    ~MainWindow() override
    {
        model.editorTransport = nullptr;
        model.beforeLibraryGoes = nullptr;
        editors.clear();
        health.reset();
        duplicateReview.reset();
        settings.setWindowState (getWindowStateAsString());
        settings.setPanelLayout (content->panelLayout());
        {
            const AppModel::ListScope here (model, ListId::library);     // the Groups list has a view of its own
            settings.setView ((int) model.currentView());
        }
        settings.setVolume (model.getVolume());
        settings.setMiddleC4 (model.c4IsMiddleC());
        // Stream 2: saved only once the user has used the switch, so a later change of the default still reaches everyone else
        if (auto* sim = model.similarity(); sim != nullptr && model.experimentalNearDuplicatesChosen())
            settings.setExperimentalNearDuplicates (sim->experimentalNearDuplicates());
        settings.save();
#if JUCE_MAC
        juce::MenuBarModel::setMacMainMenu (nullptr);
#else
        setMenuBar (nullptr);
#endif
    }
    void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    // SV-ENG-044: after a change of windows the frame itself can have the keyboard. The keys are the content's then; otherwise it has had them already
    bool keyPressed (const juce::KeyPress& k) override { return hasKeyboardFocus (false) && content != nullptr ? content->keyPressed (k) : juce::DocumentWindow::keyPressed (k); }
    bool keyStateChanged (bool isDown) override { if (hasKeyboardFocus (false) && content != nullptr) (void) content->keyStateChanged (isDown); return juce::DocumentWindow::keyStateChanged (isDown); }

    /** Integration self-test (D-48, integration-work/C): the open sample editors and the window's content. */
    void openEditedFor (std::int64_t id, std::int64_t virtualId) { openEditorOn (id, virtualId); }     // the saved-state test
    std::vector<EditorHost*> openEditors() const
    {
        std::vector<EditorHost*> v;
        for (auto& e : editors) v.push_back (e.get());
        return v;
    }
    MainComponent& mainContent() { return *content; }
    /** SV-ENG-004, the similarity self-test: Review Duplicates as the menu opens it, and the messages shown since the last call. */
    DuplicateReviewWindow* openDuplicateReview (std::int64_t sample) { reviewDuplicates (sample); return duplicateReview.get(); }
    DuplicateReviewWindow* duplicateReviewWindow() { return duplicateReview.get(); }
    juce::StringArray takeNotices() { juce::StringArray n; n.swapWith (notices); return n; }

    // ---- Stream F (D-51): export, the kit builder ----
    ExportSheet* showExport (sv::exp::ExportScope scope) { return ExportSheet::show (*content, *exports, std::move (scope)); }
    KitBuilderSheet* showKitBuilder (std::vector<sv::exp::ItemRef> items, std::string name)
    {
        auto* k = KitBuilderSheet::show (*content, *exports, std::move (items), std::move (name));
        k->onExportKit = [this] (sv::exp::ExportScope s) { showExport (std::move (s)); };
        return k;
    }
    ExportHost& exportHost() { return *exports; }
    /** What File > Export exports: the sidebar's collection, pack project, smart folder or folder node, or the
        library folder the browser shows; with selectionOnly (or when the browser shows neither) the samples and
        virtual samples the person selected (AppModel::selection: by identity, never by row; SV-BETA-011, 022).
        Nothing when there is none: a row that is only shown, not selected, is never exported. */
    std::optional<sv::exp::ExportScope> exportScope (bool selectionOnly)
    {
        sv::exp::ExportScope scope;
        const auto& src = model.source();
        if (! selectionOnly && src.nodeId != 0)
        {
            scope.kind = sv::exp::ExportScope::Kind::node;
            scope.node = { src.nodeId };
            scope.label = src.label;
            return scope;
        }
        if (! selectionOnly && src.kind == SourceKind::folder && src.libraryId != 0)
        {
            scope.kind = sv::exp::ExportScope::Kind::libraryFolder;
            scope.libraryId = src.libraryId;
            scope.relPath = src.relPath;
            scope.label = src.label;
            return scope;
        }
        const auto samples = model.selectedSampleIds();
        const std::set<std::int64_t> there (samples.begin(), samples.end());
        for (const auto& r : model.selection().items())
        {
            if (r.kind == RowKind::original && there.count (r.id)) scope.items.push_back ({ sv::exp::ItemRef::Kind::sample, r.id });
            else if (r.kind == RowKind::virtualSample) scope.items.push_back ({ sv::exp::ItemRef::Kind::virtualSample, -r.id });
        }
        if (scope.items.empty()) return std::nullopt;
        // D-59: where they were picked, for the pack's name; without a collection or folder there the export window asks for one.
        if (src.nodeId != 0) scope.node = { src.nodeId };
        else if (src.kind == SourceKind::folder && src.libraryId != 0) { scope.libraryId = src.libraryId; scope.relPath = src.relPath; }
        return scope;
    }
    /** The items of a scope, for the kit builder (a library folder's samples, at most 64). */
    std::vector<sv::exp::ItemRef> scopeItems (const sv::exp::ExportScope& scope)
    {
        using K = sv::exp::ExportScope::Kind;
        if (scope.kind == K::items) return scope.items;
        std::vector<sv::exp::ItemRef> items;
        if (scope.kind == K::node)
        {
            auto store = sv::virt::makeDatabaseStore (model.database(), model.vocabulary());
            if (auto r = store->items (scope.node, 0, 64)) items = *r;
            return items;
        }
        auto st = model.database().prepare ("SELECT id FROM sample_files WHERE library_id = ?1 AND status = 'analysed'"
                                            " AND (?2 = '' OR substr (rel_path, 1, length (?2) + 1) = ?2 || '/') ORDER BY rel_path LIMIT 64");
        st.bind (1, scope.libraryId).bind (2, scope.relPath);
        while (st.step()) items.push_back ({ sv::exp::ItemRef::Kind::sample, st.int64 (0) });
        return items;
    }

    /** Quit (Command-Q, the window's close button, the system): first each sample editor with unsaved
        changes asks whether to save them; Cancel in any of them keeps the app open (rule 4). */
    void requestQuit()
    {
        if (quitRequested) return;   // a prompt is already up
        std::vector<juce::Component::SafePointer<EditorHost>> open;
        for (auto& e : editors) open.emplace_back (e.get());
        quitRequested = true;
        juce::Component::SafePointer<MainWindow> safe (this);
        EditorHost::confirmQuit (std::move (open), [safe] (bool quit)
        {
            if (safe != nullptr) safe->quitRequested = false;
            if (quit) juce::JUCEApplication::quit();
        }, &model);
    }

    juce::StringArray getMenuBarNames() override { return { "File", "Edit", "View", "Library", "Window", "Help" }; }
    juce::PopupMenu getMenuForIndex (int index, const juce::String&) override
    {
        juce::PopupMenu m;
        if (index == 0)
        {
            // SV-BETA-001 (D-57): the same choices as the sidebar's New row, always available.
            juce::PopupMenu fresh;
            fresh.addItem (110, "Group");
            fresh.addItem (111, "Collection", model.organisation().capabilities().collectionKind);
            fresh.addItem (112, "Folder");
            fresh.addItem (113, "Song Project");
            fresh.addItem (114, "Sample Pack Project");
            m.addSubMenu ("New", fresh);
            m.addSeparator();
            m.addItem (1, juce::String::fromUTF8 ("Add Library Folder\xE2\x80\xA6"));
            m.addItem (6, juce::String::fromUTF8 ("Back Up Database\xE2\x80\xA6"));
            m.addItem (12, juce::String::fromUTF8 ("Back Up Organisation\xE2\x80\xA6"));
            m.addItem (13, juce::String::fromUTF8 ("Restore Organisation\xE2\x80\xA6"));
            // D-51, doc 10 §5 (Stream B). 17 and 18, not 14 and 15: those are Stream F's Export and Kit Builder below, and
            // menuItemSelected is given the ID alone (the integration self-test checks every ID is used once).
            m.addItem (17, juce::String::fromUTF8 ("Export Collection\xE2\x80\xA6"), canExportPortableCollection (model));
            m.addItem (18, juce::String::fromUTF8 ("Import Collection\xE2\x80\xA6"));
            m.addSeparator();
            // Stream F (D-51): export of the sidebar's collection or project, the browser's folder or the selection
            m.addItem (14, juce::String::fromUTF8 ("Export\xE2\x80\xA6"));
            const auto chosen = (int) model.selection().size();
            m.addItem (16, (chosen > 1 ? "Export Selection (" + juce::String (chosen) + ")" : juce::String ("Export Selection")) + juce::String::fromUTF8 ("\xE2\x80\xA6"), chosen > 0);
            m.addItem (15, juce::String::fromUTF8 ("Kit Builder\xE2\x80\xA6"));
            m.addSeparator();
            m.addItem (7, juce::String::fromUTF8 ("Audio, MIDI and Preferences\xE2\x80\xA6"));
        }
        else if (index == 1)
        {
            // SV-R24: session undo of metadata edits (the persistent journal is F-06, Phase 2).
            juce::PopupMenu::Item undoItem (model.canUndo() ? "Undo " + juce::String (model.undoLabel()) : juce::String ("Undo"));
            undoItem.itemID = 90; undoItem.isEnabled = model.canUndo(); undoItem.shortcutKeyDescription = juce::String::fromUTF8 ("\xE2\x8C\x98Z");
            m.addItem (undoItem);
            juce::PopupMenu::Item redoItem (model.canRedo() ? "Redo " + juce::String (model.redoLabel()) : juce::String ("Redo"));
            redoItem.itemID = 91; redoItem.isEnabled = model.canRedo(); redoItem.shortcutKeyDescription = juce::String::fromUTF8 ("\xE2\x87\xA7\xE2\x8C\x98Z");
            m.addItem (redoItem);
            m.addSeparator();
            // SV-BETA-022 (D-57): in the browser; a text field keeps its own Command-A
            juce::PopupMenu::Item allItem ("Select All Results");
            allItem.itemID = 96; allItem.isEnabled = model.resultCount() > 0; allItem.shortcutKeyDescription = juce::String::fromUTF8 ("\xE2\x8C\x98" "A");
            m.addItem (allItem);
            m.addItem (97, "Clear Selection", ! model.selection().empty());
            m.addSeparator();
            // E-6: the sample editor (variant A, D-36) on the selected sample
            juce::PopupMenu::Item editItem (juce::String::fromUTF8 ("Open in Sample Editor"));
            editItem.itemID = 95; editItem.isEnabled = model.selectedId().has_value();
            editItem.shortcutKeyDescription = juce::String::fromUTF8 ("\xE2\x8C\x98" "E");
            m.addItem (editItem);
        }
        else if (index == 2)
        {
            const char* names[] = { "List", "Compact list", "Waveforms", "Grid", "Cards" };
            for (int i = 0; i < 5; ++i) m.addItem (20 + i, names[i], true, (int) model.currentView() == i);
            m.addSeparator();
            using P = MainComponent::Panel;
            m.addItem (30, "Show Sidebar", true, ! content->panelHidden (P::sidebar));
            m.addItem (31, "Show Inspector", true, ! content->panelHidden (P::inspector));
            m.addItem (32, "Show Module Rack", true, ! content->panelHidden (P::rack));
            m.addItem (33, "Reset Panel Sizes");
            m.addSeparator();
            // SV-R17 display options. The defaults reproduce the approved design.
            juce::PopupMenu cols;
            const auto& p = model.prefs;
            cols.addItem (60, "Type (sample, loop, track...)", true, p.colType);
            cols.addItem (61, "Format", true, p.colFormat);
            cols.addItem (62, "Sample rate / bits", true, p.colRate);
            cols.addItem (63, "Library", true, p.colLibrary);
            cols.addItem (64, "Folder", true, p.colFolder);
            m.addSubMenu ("List Columns", cols);
            juce::PopupMenu rows;
            rows.addItem (65, "Standard", true, p.waveformRowSize == 1);
            rows.addItem (66, "Tall", true, p.waveformRowSize == 2);
            rows.addItem (67, "Extra Tall", true, p.waveformRowSize == 3);
            m.addSubMenu ("Waveform Row Height", rows);
            m.addItem (68, "Large Waveform in Module Rack", true, p.rackWaveform);
            juce::PopupMenu size;
            const float sc = juce::Desktop::getInstance().getGlobalScaleFactor();
            const float scales[] = { 1.0f, 1.15f, 1.3f, 1.5f };
            const char* sizeNames[] = { "100%", "115%", "130%", "150%" };
            for (int i = 0; i < 4; ++i) size.addItem (70 + i, sizeNames[i], true, std::abs (sc - scales[i]) < 0.01f);
            m.addSubMenu ("Interface Size", size);
        }
        else if (index == 4)
        {
            // R06-02 (D-63): the open sample editors, in the order they were opened. What an ID stands for is kept, so that a choice made while
            // an editor opened or closed never reaches another one.
            windowMenu.clear();
            for (auto& e : editors)
            {
                int before = 0;
                for (auto& other : windowMenu) if (other != nullptr && other->menuName() == e->menuName()) ++before;
                windowMenu.emplace_back (e.get());
                auto name = e->menuName() + (before > 0 ? " (" + juce::String (before + 1) + ")" : juce::String());
                if (e->unsaved()) name << juce::String::fromUTF8 (" \xE2\x80\x94 Edited");             // as in its title
                m.addItem (200 + (int) windowMenu.size() - 1, name, true, e->usedLast());
            }
            if (windowMenu.empty()) m.addItem (199, "No sample editor is open", false);
        }
        else if (index == 5)
        {
            m.addItem (40, model.performanceCheck().running ? juce::String::fromUTF8 ("Performance Check Running\xE2\x80\xA6")
                                                            : juce::String ("Run Performance Check"), ! model.benchmarkRunning());
            m.addItem (44, model.syntheticBenchmark().running ? juce::String::fromUTF8 ("100,000-Sample Benchmark Running\xE2\x80\xA6")
                                                              : juce::String ("Run 100,000-Sample Search Benchmark"), ! model.benchmarkRunning());
            m.addItem (41, juce::String::fromUTF8 ("Export Health and Engineering Report\xE2\x80\xA6"));
            m.addSeparator();
            m.addItem (45, juce::String::fromUTF8 ("About This Build\xE2\x80\xA6"));
            m.addItem (42, juce::String::fromUTF8 ("What Works in This Build\xE2\x80\xA6"));
            m.addItem (43, "Show App Data Folder (log, settings)");
        }
        else
        {
            m.addItem (11, "Show All Samples (search every library)", true, model.source().kind == SourceKind::all);   // SV-R43
            m.addSeparator();
            m.addItem (2, "Rescan New and Changed Files", ! model.scanRunning());
            m.addItem (3, "Full Rescan (re-analyse everything)", ! model.scanRunning());
            // D-11 option b (provisional): the existing library's suggestions are measured when you ask
            m.addItem (19, "Measure Suggestions (tempo, key, root note)", ! model.scanRunning());
            m.addItem (4, model.analysisPaused() ? "Resume Analysis" : "Pause Analysis");
            m.addItem (8, "Cancel Scan", model.scanRunning());
            m.addItem (10, "Retry All Failed Files");
            m.addSeparator();
            m.addItem (5, juce::String::fromUTF8 ("Library Health\xE2\x80\xA6"));
            m.addItem (120, juce::String::fromUTF8 ("Review Duplicates\xE2\x80\xA6"));   // SV-BETA-010
            m.addItem (9, "Rename, purpose, location or removal: right-click a library in the sidebar", false);
        }
        return m;
    }
    void menuItemSelected (int id, int) override
    {
        if (id == 90) { model.undo(); return; }
        if (id >= 200 && id < 200 + (int) windowMenu.size()) { if (auto& e = windowMenu[(std::size_t) id - 200]; e != nullptr) e->enter(); return; }
        if (id == 95) { openEditor(); return; }
        if (id == 120) { reviewDuplicates ({}); return; }   // SV-BETA-010
        if (id == 96) { model.selectAll(); return; }
        if (id == 97) { model.clearSelection(); return; }
        if (id >= 110 && id <= 114 && content)
        {
            const sv::virt::NodeKind kinds[] = { sv::virt::NodeKind::group, sv::virt::NodeKind::collection, sv::virt::NodeKind::folder, sv::virt::NodeKind::songProject, sv::virt::NodeKind::packProject };
            if (content->panelHidden (MainComponent::Panel::sidebar)) content->setPanelHidden (MainComponent::Panel::sidebar, false);
            (void) NodeRows { *content, model }.createAtRoot (kinds[id - 110]);   // D-61: in Groups or the Collections tab when Groups is on
            return;
        }
        if (id == 11) { model.setSource (Source()); content->refreshAll(); return; }   // SV-R43
        if (id == 91) { model.redo(); return; }
        if (id == 12 && content) { OrganisationBackupDialog::showBackup (*content, model); return; }   // screen 08
        if ((id == 14 || id == 16) && content)   // Stream F (D-51)
        {
            if (auto scope = exportScope (id == 16)) showExport (std::move (*scope));
            else juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Nothing to export",
                     "Select one or more samples in the browser, or choose a collection, pack project or folder in the sidebar, then choose Export again.");
            return;
        }
        if (id == 15 && content)   // Stream F (D-51)
        {
            auto scope = exportScope (false);
            const auto items = scope ? scopeItems (*scope) : std::vector<sv::exp::ItemRef> {};
            if (items.empty())
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Nothing to build a kit from",
                                                        "Choose a collection or folder of samples in the sidebar, then choose Kit Builder again.");
            else
            {
                std::string from = scope->label;             // a collection's or folder's name; a selection: its one sample's, or their number
                if (scope->kind == sv::exp::ExportScope::Kind::items)
                {
                    const auto names = itemNames (model, items);
                    from = items.size() == 1 && ! names.empty() ? names.begin()->second : std::to_string (items.size()) + " samples";
                }
                showKitBuilder (items, from.empty() ? std::string ("Kit") : from + " Kit");
            }
            return;
        }
        if (id == 13 && content)
        {
            restoreChooser = std::make_unique<juce::FileChooser> ("Choose an organisation backup", juce::File(), "*.svorg.json;*.json");
            restoreChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
            {
                if (fc.getResult() != juce::File() && content) OrganisationBackupDialog::showRestore (*content, model, fc.getResult().getFullPathName().toStdString());
            });
            return;
        }
        if (id == 17 && content) { exportPortableCollection (*content, model, restoreChooser); return; }   // D-51 (Stream B), doc 10 §5
        if (id == 18 && content) { importPortableCollection (*content, model, restoreChooser); return; }
        if (id >= 20 && id < 25) { model.setView ((View) (id - 20)); return; }
        if (id >= 60 && id <= 68)
        {
            auto& p = model.prefs;
            switch (id)
            {
                case 60: p.colType = ! p.colType; break;
                case 61: p.colFormat = ! p.colFormat; break;
                case 62: p.colRate = ! p.colRate; break;
                case 63: p.colLibrary = ! p.colLibrary; break;
                case 64: p.colFolder = ! p.colFolder; break;
                case 65: case 66: case 67: p.waveformRowSize = id - 64; break;
                case 68: p.rackWaveform = ! p.rackWaveform; break;
                default: break;
            }
            settings.setBrowserPrefs (p);
            content->refreshAll();
            menuItemsChanged();
            return;
        }
        if (id >= 70 && id <= 73)
        {
            const float scales[] = { 1.0f, 1.15f, 1.3f, 1.5f };
            chooseInterfaceScale (scales[id - 70]);
            return;
        }
        using P = MainComponent::Panel;
        switch (id)
        {
            case 30: content->setPanelHidden (P::sidebar, ! content->panelHidden (P::sidebar)); return;
            case 31: content->setPanelHidden (P::inspector, ! content->panelHidden (P::inspector)); return;
            case 32: content->setPanelHidden (P::rack, ! content->panelHidden (P::rack)); return;
            case 33: content->resetPanelSizes(); return;
            case 40: runPerformanceCheck(); return;
            case 44: runSyntheticBenchmark(); return;
            case 41: createEvidenceReport(); return;
            case 42: showText ("What works in this build", buildStatusText); return;
            case 45: showText ("About this build", aboutText()); return;
            case 43: juce::File (juce::String (sv::platform::appDataFolder().string())).revealToUser(); return;
            default: break;
        }
        switch (id)
        {
            case 1:
                chooser = std::make_unique<juce::FileChooser> ("Choose a sample library folder (it will only be read)", juce::File(), "");
                chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this] (const juce::FileChooser& fc)
                {
                    const auto f = fc.getResult();
                    if (f == juce::File()) return;
                    askPurposeAndAdd (f);
                });
                break;
            case 2: model.rescan (false, 0, "Rescan New and Changed Files (Library menu)"); break;
            case 3: model.rescan (true, 0, "Re-analyse Every File (Library menu)"); break;
            case 19: model.measureSuggestions(); break;   // D-11
            case 4: model.pauseAnalysis (! model.analysisPaused()); break;
            case 5:
                if (! health) health = std::make_unique<HealthWindow> (model);
                health->refresh();
                health->setVisible (true);
                health->toFront (true);
                break;
            case 8: model.cancelScan(); menuItemsChanged(); break;
            case 10:
            {
                const auto n = model.retryAllFailed();
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Retry all failed files",
                    juce::String (n) + (n == 1 ? " file is" : " files are") + " queued to be tried again. Library > Library Health shows the result and the reason for any that still fail.");
                break;
            }
            case 6:
                chooser = std::make_unique<juce::FileChooser> ("Save a database backup", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("sonic-vault-backup.sqlite"), "*.sqlite");
                chooser->launchAsync (juce::FileBrowserComponent::saveMode, [this] (const juce::FileChooser& fc)
                {
                    const auto f = fc.getResult();
                    if (f == juce::File()) return;
                    try { model.database().backupTo (f.getFullPathName().toStdString()); }
                    catch (const std::exception& e) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Backup failed", e.what()); }
                });
                break;
            case 7: showPreferences(); break;
            default: break;
        }
    }

    /** The user's choice of size (the View menu, or Preferences): applied at once and remembered. */
    void chooseInterfaceScale (float scale)
    {
        applyInterfaceScale (scale);
        settings.setInterfaceScale (scale);
        menuItemsChanged();
    }
    /** Interface size (SV-R17). The minimum window size is in interface units, so it is relaxed at
        larger sizes to keep the window on a laptop screen. */
    void applyInterfaceScale (float scale)
    {
        juce::Desktop::getInstance().setGlobalScaleFactor (scale);
        int minW = 1200, minH = 760;
        if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        {
            minW = std::min (minW, (int) d->userBounds.getWidth() - 40);
            minH = std::min (minH, (int) d->userBounds.getHeight() - 40);
        }
        setResizeLimits (minW, minH, 10000, 10000);
        if (auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (getBounds()))
            setBounds (getBounds().constrainedWithin (d->userBounds.toNearestInt()));
    }

private:
    /** SV-R13: what the folder holds decides how its files are classified and whether sample searches include them. */
    void askPurposeAndAdd (const juce::File& folder)
    {
        auto* w = new juce::AlertWindow ("What is in \"" + folder.getFileName() + "\"?",
            "Samples: one-shots, loops and breaks; classified by name, folder and sound.\n\n"
            "Reference music: complete tracks and DJ mixes; kept out of sample searches and never given instrument labels "
            "(find them by browsing the library or searching for \"tracks\").\n\n"
            "Mixed: both; each file is classified as a sample or as music. You can change this later by right-clicking the library.",
            juce::MessageBoxIconType::QuestionIcon);
        w->addButton ("Samples", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Reference Music", 2);
        w->addButton ("Mixed", 3);
        w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([this, folder] (int r)
        {
            if (r == 0) return;
            try { model.addLibrary (folder.getFullPathName().toStdString(), r == 2 ? "reference" : r == 3 ? "mixed" : "samples"); content->refreshAll(); }
            catch (const std::exception& e)
            { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Could not add the folder", e.what()); }
        }), true);
    }

    void showText (const juce::String& title, const juce::String& text)
    {
        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned (new TextPanel (text));
        o.dialogTitle = title;
        o.dialogBackgroundColour = theme().colour (C::panel);
        o.useNativeTitleBar = true;
        o.resizable = true;
        o.launchAsync();
    }

    void runPerformanceCheck()
    {
        model.startPerformanceCheck ([this]
        {
            menuItemsChanged();
            const auto& p = model.performanceCheck();
            juce::String msg;
            if (! p.error.empty()) msg = "The check failed: " + juce::String (p.error);
            else
            {
                msg << "Searched " << juce::String (p.samples) << " samples, " << p.runs << " timed runs per query"
                    << (p.scanWasRunning ? " (a scan was running)" : "") << ".\n\n";
                for (auto& r : p.results)
                    msg << juce::String (r.name) << ": p95 " << juce::String (r.p95Ms, 1) << " ms (" << juce::String (r.matches) << " matches)\n";
                msg << "\nUse Help > Export Health and Engineering Report to save these results.";
            }
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Performance check finished", msg);
        });
        menuItemsChanged();
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Performance check started",
            "Seven searches run 30 times each on your library, on a separate read-only connection. "
            "You can keep working; a message appears when it finishes (usually under a minute).");
    }

    void runSyntheticBenchmark()
    {
        model.startSyntheticBenchmark ([this]
        {
            menuItemsChanged();
            const auto& p = model.syntheticBenchmark();
            juce::String msg;
            if (! p.error.empty()) msg = "The benchmark failed: " + juce::String (p.error);
            else
            {
                double worst = 0;
                int wrong = 0;
                for (auto& r : p.results) { worst = std::max (worst, r.p95Ms); if (! r.correct || ! r.expected) ++wrong; }
                if (wrong > 0) msg << wrong << " of " << (int) p.results.size() << " queries returned the wrong number of results: the benchmark does not pass.\n\n";
                else msg << "All " << (int) p.results.size() << " queries returned the expected results.\n\n";
                msg << "100,000 synthetic samples, " << p.runs << " timed runs per query. Slowest query p95: " << juce::String (worst, 1)
                    << " ms (target: below 100 ms).\n\nUse Help > Export Health and Engineering Report to save the full results.";
            }
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "100,000-sample benchmark finished", msg);
        });
        menuItemsChanged();
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "100,000-sample benchmark started",
            "A temporary database with 100,000 generated sample rows is built in the cache folder, searched 50 times per query, "
            "then deleted. Your library is not touched. It usually takes one to three minutes; a message appears when it finishes.");
    }

    void createEvidenceReport()
    {
        // SV-R26: the library counts are read on a worker thread; the files are written when ready.
        model.reportAsync ([this] (std::string markdown, std::string jsonText, std::string error)
        {
            if (! error.empty()) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Could not save the report", error); return; }
            writeEvidenceReport (markdown, jsonText);
        });
    }

    void writeEvidenceReport (const std::string& markdown, const std::string& jsonText)
    {
        try
        {
            const auto folder = model.evidenceFolder();
            std::filesystem::create_directories (folder);
            const auto stamp = juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H%M%S");
            const juce::File dir (juce::String (folder.string()));
            const auto md = dir.getChildFile ("SONIC-VAULT health and engineering report " + stamp + ".md");
            const auto js = dir.getChildFile ("SONIC-VAULT health and engineering report " + stamp + ".json");
            if (! md.replaceWithText (juce::String::fromUTF8 (markdown.c_str())) || ! js.replaceWithText (juce::String::fromUTF8 (jsonText.c_str())))
                throw std::runtime_error ("could not write to " + folder.string());
            md.revealToUser();
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Report saved",
                "Two files were saved (" + md.getFileName() + " and the matching .json) in " + dir.getFileName() + ".\n\n"
                "They contain counts and timings only: no file names, folder names or paths. Attach both when you send your results.");
        }
        catch (const std::exception& e)
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Could not save the report", e.what());
        }
    }

    void showPreferences()
    {
        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned (new PreferencesPanel (model, settings, [this] { content->refreshAll(); content->repaint(); },
            [safe = juce::Component::SafePointer<MainWindow> (this)] (float scale) { if (safe != nullptr) safe->chooseInterfaceScale (scale); }));
        o.dialogTitle = "Audio, MIDI and Preferences";
        o.dialogBackgroundColour = theme().colour (C::panel);
        o.useNativeTitleBar = true;
        o.resizable = false;
        o.launchAsync();
    }

    void showNotice (juce::MessageBoxIconType icon, const juce::String& title, const juce::String& text)
    {
        notices.add (text);
        if (notices.size() > 20) notices.remove (0);
        juce::AlertWindow::showMessageBoxAsync (icon, title, text);
    }
    juce::StringArray notices;

    /** SV-BETA-010: the library-wide duplicate review, at the sample's group when one is given and it has one. */
    void reviewDuplicates (std::optional<std::int64_t> sample)
    {
        if (! duplicateReview)
        {
            duplicateReview = std::make_unique<DuplicateReviewWindow> (model);
            duplicateReview->onShowInBrowser = [this] (std::int64_t id) { if (showInBrowser (id)) toFront (true); };
            duplicateReview->onOpenInEditor = [this] (std::int64_t id) { openEditorOn (id, std::nullopt); };   // by identity: whatever the browser lists
        }
        duplicateReview->refresh (sample);
        duplicateReview->setVisible (true);
        duplicateReview->toFront (true);
    }
    /** SV-BETA-010, SV-ENG-004: Browse with no search words, where this sample is listed (All Samples, else its own
        library), and the sample selected. When it cannot be listed: says why, and leaves the browser as it was. */
    bool showInBrowser (std::int64_t id)
    {
        const auto place = model.placeToShow (id);
        if (! place.source)
        {
            showNotice (juce::MessageBoxIconType::InfoIcon, juce::String::fromUTF8 (place.title.c_str()), juce::String::fromUTF8 (place.problem.c_str()));
            return false;
        }
        content->selectTab (0);
        content->topBar().searchField().setText ({}, false);
        model.setQueryText ({});
        model.setSource (*place.source);
        const bool found = model.selectSample (id);
        content->refreshAll();
        return found;
    }

    /** E-6: opens the sample editor on the selected sample (decoded off the message thread); a sample
        already open is brought to the front instead. doc 10 (integration-work/A-virtual): on a virtual
        sample's row of a saved order, the editor opens that virtual sample's current version. */
    void openEditor()
    {
        std::optional<std::int64_t> virtualId = model.selectedVirtualId();
        std::optional<std::int64_t> id;
        if (virtualId)
        {
            for (auto& e : editors)
                if (e->document().virtualSample() && e->document().virtualSample()->id == *virtualId) { e->enter(); return; }
            id = model.virtualSampleSource (*virtualId);
            if (! id)
            {
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Could not open the sample editor",
                                                        "This virtual sample is no longer in the library.");
                return;
            }
        }
        else
        {
            id = model.selectedId();
            if (! id) return;
        }
        openEditorOn (*id, virtualId);
    }
    /** Opens the editor on a catalogue sample by its id (SV-ENG-004: it need not be listed), or on a virtual sample made from it. */
    void openEditorOn (std::int64_t id, std::optional<std::int64_t> virtualId, bool another = false)   // another: a new edit beside the one there is (D-62)
    {
        if (! virtualId && ! another)
            for (auto& e : editors)
                if (e->sampleId() == id && ! e->openedVirtualId() && ! e->document().virtualSample()   // saved meanwhile: that editor is about its own version now, the original starts a new edit (D-61)
                    && model.stillThere ({ id, RowKind::original, e->document().source().sampleUuid })) { e->enter(); return; }   // SV-ENG-005
        // A second request while the first is still decoding (two quick double-clicks) opens one editor, not two.
        const auto key = std::make_pair (id, virtualId.value_or (0));
        if (! opening.insert (key).second) return;
        model.stopBrowserSound();       // D-62: at once, not when the file has been decoded
        juce::Component::SafePointer<MainWindow> safe (this);
        EditorHost::openAsync (model, id, [safe, key] (std::unique_ptr<EditorHost> host, std::string error)
        {
            if (safe == nullptr) return;
            safe->opening.erase (key);
            if (! host)
            {
                safe->showNotice (juce::MessageBoxIconType::WarningIcon, "Could not open the sample editor", juce::String::fromUTF8 (error.c_str()));
                return;
            }
            host->connectExport ([safe] (std::int64_t virtualId, std::string name)   // Stream F (D-51)
            {
                if (safe == nullptr) return;
                sv::exp::ExportScope scope;
                scope.items = { { sv::exp::ItemRef::Kind::virtualSample, virtualId } };
                scope.label = name;
                safe->toFront (true);
                safe->showExport (std::move (scope));
            });
            host->connectBreakOut (*safe->exports);   // D-74
            host->onClosed = [safe] (EditorHost* closed)
            {
                if (safe == nullptr) return;
                // deleted after this callback returns (the window's own button or alert called it)
                juce::MessageManager::callAsync ([safe, closed]
                {
                    if (safe == nullptr) return;
                    auto& list = safe->editors;
                    list.erase (std::remove_if (list.begin(), list.end(), [closed] (const auto& e) { return e.get() == closed; }), list.end());
                });
            };
            safe->connectSaveAndAdd (*host);
            safe->editors.push_back (std::move (host));
        }, virtualId, editorDock());
    }

    // ---- D-61 (stream S): the editor inside this window, and Save & Add's way back to the lists --------------------
    EditorDock editorDock()
    {
        EditorDock d;
        d.area = [this]
        {
            if (! content->groupsArea()) return juce::Rectangle<int>();
            auto a = content->editorArea();
            // before one is there: with the folder lists as narrow as they may become for it
            if (content->editorView() == nullptr && ! content->panelHidden (MainComponent::Panel::sidebar))
                a = a.withLeft (a.getX() - juce::jmax (0, content->sidebarView().getWidth() - listsForEditor (a.getRight())));
            return a;
        };
        d.show = [this] (juce::Component* c)
        {
            if (c != nullptr) { content->setEditorView (c); fitListsToEditor(); return; }
            content->setEditorView (nullptr);
            if (! listsBefore) return;
            auto l = content->panelLayout();
            if (l.sidebar == listsNarrowed) { l.sidebar = *listsBefore; content->setPanelLayout (l); settings.setPanelLayout (l); }   // not the narrow width meanwhile saved with something else
            listsBefore.reset();
        };
        d.folderLists = [this]
        {
            if (! content->groupsArea() || ! content->isShowing()) return juce::Rectangle<int>();
            return content->localAreaToGlobal (juce::Rectangle<int> (0, 0, content->sidebarView().isVisible() ? content->sidebarView().getRight() : content->railBar().getRight(), content->getHeight()));
        };
        d.taken = [this] { return content->editorView() != nullptr; };
        return d;
    }
    /** The folder lists' width beside an editor: as they were, or narrower for its smallest layout, not below their smallest width. */
    int listsForEditor (int right) const
    {
        const int narrowest = juce::roundToInt (theme().px (S::sidebarWidth) * 0.7f);              // MainComponent's limit for them
        const int before = listsBefore && *listsBefore >= 0 ? *listsBefore : listsBefore ? theme().px (S::sidebarWidth) : content->sidebarView().getWidth();
        const int room = right - sv::editor::gui::EditorWindowA::dockedMinimumWidth - theme().px (S::gap) - content->sidebarView().getX();
        return juce::jlimit (juce::jmin (narrowest, before), before, room);
    }
    void fitListsToEditor()
    {
        if (content->editorView() == nullptr || content->panelHidden (MainComponent::Panel::sidebar)) return;
        auto l = content->panelLayout();
        if (listsBefore && l.sidebar != listsNarrowed) listsBefore = l.sidebar;                    // the person set another width meanwhile: that is what comes back
        const int wanted = listsForEditor (content->editorArea().getRight());
        if (wanted == content->sidebarView().getWidth()) return;
        if (! listsBefore) listsBefore = l.sidebar;
        l.sidebar = listsNarrowed = wanted;
        content->setPanelLayout (l);
    }
    std::optional<int> listsBefore;      // the folder lists' width (PanelLayout::sidebar) while an editor has them narrower
    int listsNarrowed = 0;
    /** D-62, Open Original: a new edit of the file `from` is made from; `from` stays open as it is, with what is not saved. */
    void openOriginal (EditorHost& from)
    {
        if (from.untouched()) { from.editorWindow().showHint ("This is the original. Nothing is edited yet."); return; }
        for (auto& e : editors) if (e->sampleId() == from.sampleId() && ! e->openedVirtualId() && e->untouched()) { e->enter(); return; }
        openEditorOn (from.sampleId(), std::nullopt, true);
    }
    /** D-62, Locate Original: its row in the library's list, chosen and in view. An editor that lies over the list goes to a window of its own. */
    void locateOriginal (EditorHost& from)
    {
        if (! showInBrowser (from.sampleId())) return;                    // it has said why
        if (from.docked()) from.setDocked (false);
        toFront (true);
        content->browser().ensureSelectionVisible();
        content->browser().grabKeyboardFocus();
    }
    void connectSaveAndAdd (EditorHost& host)
    {
        juce::Component::SafePointer<MainWindow> safe (this);
        const juce::Component::SafePointer<EditorHost> itself (&host);
        host.connectOriginal ([safe, itself] { if (safe != nullptr && itself != nullptr) safe->openOriginal (*itself); },
                              [safe, itself] { if (safe != nullptr && itself != nullptr) safe->locateOriginal (*itself); });
        host.onShowThere = [safe] (std::int64_t node, sv::virt::ItemRef item) { if (safe != nullptr) { safe->toFront (true); safe->showInFolder (node, item, 0); } };
        host.onPlacementChosen = [safe] { if (safe != nullptr) { safe->settings.setEditorInWindow (EditorHost::prefersWindow); safe->settings.setEditorWindowPlace (EditorHost::windowPlace); } };
        host.onOpenVariation = [safe, editor = juce::Component::SafePointer<EditorHost> (&host)] (std::int64_t virtualId, bool replace)
        {
            if (safe == nullptr || editor == nullptr) return;
            const auto source = editor->sampleId();
            if (replace) { editor->giveUpDock(); if (editor->onClosed) editor->onClosed (editor.getComponent()); }
            for (auto& e : safe->editors)
                if (e->document().virtualSample() && e->document().virtualSample()->id == virtualId) { e->enter(); return; }
            safe->openEditorOn (source, virtualId);
        };
    }
    /** The folder in the list that shows its kind, with the item chosen there once its rows have come. */
    void showInFolder (std::int64_t node, sv::virt::ItemRef item, int tries)
    {
        const auto area = sv::virt::areaOf (model.organisation(), sv::virt::NodeId { node });
        const bool lower = content->groupsArea() && area && *area == sv::virt::Area::groups;
        const auto which = lower ? ListId::groups : ListId::library;
        if (tries == 0)
        {
            if (lower) content->showInGroups (node);
            else
            {
                const AppModel::ListScope here (model, ListId::library);
                model.setSource (sourceOfNode (model, node));
                content->refreshAll();
            }
        }
        const AppModel::ListScope here (model, which);
        if (model.source().nodeId != node) return;                                     // the person went somewhere else meanwhile
        const bool edited = item.kind == sv::virt::ItemRef::Kind::virtualSample;
        const RowIdentity wanted { edited ? -item.id : item.id, edited ? RowKind::virtualSample : RowKind::original };   // an edited sample's row has its id negative
        for (int i = 0; i < (int) model.resultCount(); ++i)
            if (const auto r = model.identityAt (i); r && *r == wanted)
            {
                model.select (i, false);
                auto& list = lower ? content->groupsBrowser() : content->browser();
                list.grabKeyboardFocus();
                return;
            }
        if (tries < 40)
            juce::Timer::callAfterDelay (50, [safe = juce::Component::SafePointer<MainWindow> (this), node, item, tries] { if (safe != nullptr) safe->showInFolder (node, item, tries + 1); });
    }

public:
    /** doc 10: the tile of editor `token` was dropped on folder or collection `node` (the sidebar's drop, and
        the integration self-test); that editor adds its virtual sample, asking to save first if needed. */
    void editorTileDropped (std::int64_t token, std::int64_t node)
    {
        for (auto& e : editors)
            if (e->tileToken() == token) { e->addToOrganisation (node); return; }
    }
private:

    AppModel& model;
    Settings& settings;
    std::unique_ptr<ExportHost> exports;   // Stream F (D-51); declared before the content, so the sheets go first
    std::unique_ptr<MainComponent> content;
    std::unique_ptr<juce::FileChooser> restoreChooser;
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<HealthWindow> health;
    std::unique_ptr<DuplicateReviewWindow> duplicateReview;   // SV-BETA-010
    std::vector<std::unique_ptr<EditorHost>> editors;   // E-6: open sample editors
    std::set<std::pair<std::int64_t, std::int64_t>> opening;   // sample and virtual sample of the editors being made
    bool quitRequested = false;
    std::vector<juce::Component::SafePointer<EditorHost>> windowMenu;   // the Window menu as it was shown last: 200 is the first
};


/** Integration (D-48, INTEGRATION-TESTS.md "Organisation and editor GUI"; integration-work/C): the real main
    window (Stream B's organisation sidebar) and the sample editor (Stream C) opened from it with Command-E,
    on a library whose Amen break sits in a B collection and a B smart folder. Checks that saving an editor
    version neither moves the sample nor changes its collection membership or the smart folder's results,
    and that undo stays per window: Command-E and Command-Z go to the window that has the keyboard focus, as
    the system's key window does (the menu's shortcuts are display text only; JUCE sets menu key
    equivalents only for command-manager items). Keys are delivered through each window's own peer after
    focusing a component in it. Renders both windows to OUTDIR.
    SonicVault --integration-selftest OUTDIR --db FILE --peaks FILE */
class IntegrationSelfTest final : private juce::Timer
{
public:
    IntegrationSelfTest (const juce::StringArray& args, std::function<void (int)> finish) : done (std::move (finish))
    {
        out = fs::absolute (sv::utf8ToPath (argValue (args, "--integration-selftest").toStdString()));
        fs::create_directories (out);
        AppModel::Options o;
        o.database = argValue (args, "--db").toStdString();
        o.peaks = argValue (args, "--peaks").toStdString();
        o.audio = false;
        o.simulatedAudio = true;
        o.watchFolders = false;
        o.autoUpdate = false;
        model = std::make_unique<AppModel> (o);
        model->setOrganisationSidebar (true);
        settings = std::make_unique<Settings> (out / "settings.xml");
        // This test is about two windows, the editor's and the main one, and which of them a key reaches; every assertion is as before D-61.
        // The editor inside the main window has a test of its own (--save-add-selftest).
        settings->setEditorInWindow (true);
        if (! model->selectBySubstring ("Amen_Break") || ! model->selectedId()) { fail ("no Amen_Break sample"); return; }
        amen = *model->selectedId();
        // the organisation the sample sits in (Stream B's model): a collection holding it and a smart folder whose
        // rules match it, in a group of their own (made through the Organiser, before the test's own steps)
        auto& org = model->organisation();
        check (org.capabilities().collectionKind, "the integrated schema has collections (migration 9)");
        sv::virt::NewNode g;
        g.kind = sv::virt::NodeKind::group;
        g.name = "Integration";
        auto group = org.create (g);
        if (! group) { fail ("group: " + group.error().message); return; }
        sv::virt::NewNode c;
        c.kind = sv::virt::NodeKind::collection;
        c.name = "Integration set";
        c.parent = *group;
        auto coll = org.create (c);
        if (! coll) { fail ("collection: " + coll.error().message); return; }
        collection = *coll;
        if (auto added = org.addItems (collection, { sv::virt::ItemRef { sv::virt::ItemRef::Kind::sample, amen } }); ! added)
        { fail ("add: " + added.error().message); return; }
        smartQuery.text = "amen";
        auto smart = org.createSmartFolder ("Amen breaks", *group, smartQuery);
        if (! smart) { fail ("smart folder: " + smart.error().message); return; }
        smartFolder = *smart;
        model->rebuildTree();
        Source s;
        s.kind = SourceKind::collection;
        s.nodeId = collection.value;
        s.label = "Integration set";
        model->setSource (s);
        model->selectBySubstring ("Amen_Break");
        before = snapshotState();
        sourceHash = sv::xxh3_128 (before.bytes.getData(), before.bytes.getSize()).hex();
        check (before.collectionItems.size() == 1 && before.membership.size() >= 1 && std::find (before.smartResults.begin(), before.smartResults.end(), amen) != before.smartResults.end(),
               "the sample sits in the collection \"Integration set\" and in the results of the smart folder \"Amen breaks\"");
        window = std::make_unique<MainWindow> ("SONIC-VAULT", *model, *settings);
        checkMenuIds();
        checkChromeFollowsSource();
        checkSuggestionsOnRequest();
        checkOwnerFindings();
        startTimer (100);
    }
    ~IntegrationSelfTest() override { stopTimer(); window.reset(); settings.reset(); model.reset(); }

private:
    struct State
    {
        std::string sampleRow;                     // library, folder, path, name, size, modification time
        juce::MemoryBlock bytes;
        std::vector<std::string> collectionItems;  // the collection's items: id, kind, sample, order key
        std::vector<std::int64_t> membership;      // every node holding the original
        std::vector<std::int64_t> smartResults;    // the smart folder's results, in order
    };
    State snapshotState()
    {
        State st;
        auto& db = model->database();
        auto r = db.prepare ("SELECT library_id, folder_id, rel_path, filename, size_bytes, mtime_ns FROM sample_files WHERE id = ?");
        r.bind (1, amen);
        if (r.step()) st.sampleRow = std::to_string (r.int64 (0)) + "|" + std::to_string (r.int64 (1)) + "|" + r.text (2) + "|" + r.text (3) + "|"
                                     + std::to_string (r.int64 (4)) + "|" + std::to_string (r.int64 (5));
        juce::File (juce::String (model->absolutePath (amen).string())).loadFileAsData (st.bytes);
        if (auto items = model->organisation().items (collection))
            for (const auto& it : *items)
                st.collectionItems.push_back (std::to_string (it.itemId) + ":" + std::to_string ((int) it.ref.kind) + ":" + std::to_string (it.ref.id) + ":" + it.sortKey);
        auto m = db.prepare ("SELECT node_id FROM collection_items WHERE item_kind = 'original' AND sample_id = ? ORDER BY node_id");
        m.bind (1, amen);
        while (m.step()) st.membership.push_back (m.int64 (0));
        const auto vocab = sv::library::Vocabulary::load (db);
        sv::search::Engine engine (db, vocab);
        const auto compiled = sv::search::compile (smartQuery, db, vocab);
        if (compiled.ok()) st.smartResults = sv::search::resultIds (engine, compiled);
        return st;
    }
    void check (bool ok, const std::string& what)
    {
        std::fprintf (stdout, "%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
        if (! ok) ++failures;
    }
    /** The owner's acceptance test (D-57), through the real window: SV-BETA-013 search, 018 root note, 017 category
        menu, 008 evidence. Every edit is undone; the source, the search and the selection are put back. */
    void checkOwnerFindings()
    {
        auto& main = window->mainContent();
        auto& top = main.topBar();
        auto& inspector = main.inspector();
        auto& db = model->database();
        const Source was = model->source();
        Source all;
        all.kind = SourceKind::all;
        model->setSource (all);
        auto typeSearch = [&] (const juce::String& t) { top.searchField().setText (t, false); model->setQueryText (t); top.resized(); main.refreshAll(); };
        // 013: every file of the library is the first result for its own name.
        std::vector<std::pair<std::int64_t, std::string>> files;
        { auto st = db.prepare ("SELECT id, filename FROM sample_files WHERE status <> 'trashed'"); while (st.step()) files.push_back ({ st.int64 (0), st.text (1) }); }
        int first = 0;
        std::string missed;
        for (auto& [id, name] : files)
        {
            typeSearch (juce::String::fromUTF8 (name.substr (0, name.rfind ('.')).c_str()));
            const auto* r = model->row (0);
            if (r != nullptr && r->filename == name) ++first; else missed += " " + name;
        }
        check (! files.empty() && first == (int) files.size(), "SV-BETA-013: typing a file's name lists that file first, for " + std::to_string (first) + " of " + std::to_string (files.size()) + " files" + missed);
        typeSearch ("Test123");
        check (model->chips().empty(), "SV-BETA-013: \"Test123\" makes no filter");
        // At a width where every filter has room, whatever the font, and so narrow that the tempo is behind the "+N" mark. The bar is given
        // its width here: a small display (the Mac of the CI has 1024 points) narrows the window itself.
        const auto barWas = top.getBounds();
        for (const int width : { 2400, 1000 })
        {
            top.setSize (width, barWas.getHeight());
            typeSearch ({});                                      // a filter once removed stays away for the same text
            typeSearch ("breaks 165-180 F#");
            top.setSize (width, barWas.getHeight());
            const auto chips = model->chips();
            top.createComponentSnapshot (top.getLocalBounds(), true, 1.0f);
            const auto areas = top.chipAreas();
            const int behind = top.chipsBehindMore();
            std::string tempoId;
            for (auto& c : chips) if (c.kind == "tempo") tempoId = c.id;
            bool shown = false;
            for (auto& [id, area] : areas) shown = shown || id == tempoId;
            const bool offered = ! tempoId.empty() && shown != top.behindMore (tempoId);   // in one of the two places, not in both
            if (offered) top.removeFilter (tempoId);
            bool tempoLeft = false;
            for (auto& c : model->chips()) tempoLeft = tempoLeft || c.kind == "tempo";
            check (chips.size() == 3 && (int) areas.size() - (behind > 0 ? 1 : 0) + behind == 3 && offered && ! tempoLeft && model->chips().size() == 2 && (width == 2400 ? behind == 0 : ! shown),
                   "SV-BETA-013: at " + std::to_string (width) + " points every filter can be removed (" + std::to_string (behind) + " of 3 behind the \"+N\" mark, the tempo " + (shown ? "shown" : "in its menu") + "); removing the tempo leaves the other two");
        }
        top.setBounds (barWas);
        typeSearch ({});
        typeSearch ("breaks 165-180 F#");
        main.createComponentSnapshot (main.getLocalBounds(), true, 1.0f);
        snap (main, "d57-search-chips.png");
        std::fprintf (stdout, "      this window is %d points wide: %d of 3 filters behind the \"+N\" mark\n", top.getWidth(), top.chipsBehindMore());
        typeSearch ({});
        typeSearch ("breaks 165-180 F#");
        model->setSearchMode (sv::search::TypedMode::text);
        const bool textOk = model->chips().empty();
        model->setSearchMode (sv::search::TypedMode::smart);
        check (textOk && model->chips().size() == 3 && ! top.modeArea().isEmpty(), "SV-BETA-013: Text makes no filter; Smart makes them again");
        typeSearch ({});

        // 018: a sample whose root note is empty.
        auto stored = [&] (std::int64_t id) { return db.scalarText ("SELECT COALESCE((SELECT source || ' ' || COALESCE(CAST(value_num AS INTEGER), 'none') FROM sample_attributes WHERE attr_key = 'root_note' AND sample_id = " + std::to_string (id) + "), 'empty')"); };
        const auto emptyId = db.scalarInt ("SELECT COALESCE((SELECT s.id FROM sample_files s WHERE s.status = 'analysed' AND NOT EXISTS (SELECT 1 FROM sample_attributes a WHERE a.sample_id = s.id AND a.attr_key = 'root_note') LIMIT 1), 0)");
        auto show = [&] (std::int64_t id) { for (int i = 0; i < (int) model->resultCount(); ++i) if (const auto* r = model->row (i); r && r->id == id) { model->select (i, false); main.refreshAll(); return i; } return -1; };
        const int emptyRow = show (emptyId);
        inspector.setTab (0);
        check (emptyId > 0 && emptyRow >= 0 && inspector.rootField().getText().isEmpty(), "SV-BETA-018: a sample with no root note shows an empty field");
        if (emptyId > 0 && emptyRow >= 0)
        {
            auto typeRoot = [&] (const char* t) { inspector.rootField().setText (t, false); if (inspector.rootField().onTextChange) inspector.rootField().onTextChange(); };
            const auto labelBefore = model->undoLabel();
            typeRoot ("F");
            inspector.rootField().onReturnKey();
            const bool explained = inspector.rootMessage().find ("octave") != std::string::npos && inspector.rootField().getText() == "F" && stored (emptyId) == "empty" && model->undoLabel() == labelBefore;
            snap (inspector, "d57-root-note-refused.png");
            check (explained, "SV-BETA-018: \"F\" alone is not saved, stays in the field, and the reason is shown (\"" + inspector.rootMessage() + "\")");
            const int f1 = model->c4IsMiddleC() ? 29 : 41;
            typeRoot ("F1");
            inspector.rootField().onReturnKey();
            check (stored (emptyId) == "user_override " + std::to_string (f1) && inspector.rootMessage().empty(), "SV-BETA-018: F1 typed in an empty field is saved as yours (" + stored (emptyId) + ")");
            model->clearField (emptyId, "root_note");
            const auto cleared = stored (emptyId);
            model->resetField (emptyId, "root_note");
            check (cleared == "user_override none" && stored (emptyId) == "empty", "SV-BETA-018: Clear sets none, by you; Reset returns to the automatic value (none here)");
            // Typed, then another sample chosen: saved for the first one, never for the second.
            typeRoot ("G2");
            const int other = emptyRow == 0 ? 1 : 0;
            const auto otherId = model->row (other) != nullptr ? model->row (other)->id : 0;
            const auto otherBefore = stored (otherId);
            model->select (other, false);
            const bool saved = stored (emptyId) == "user_override " + std::to_string (f1 + 14) && stored (otherId) == otherBefore;
            check (saved, "SV-BETA-018: a note typed before choosing another sample is saved for the sample it was typed for (" + stored (emptyId) + "), not the other");
            for (int i = 0; i < 8 && model->undoLabel() != labelBefore && model->canUndo(); ++i) model->undo();
            check (stored (emptyId) == "empty" && model->undoLabel() == labelBefore, "SV-BETA-018: Undo takes the root note edits back");
        }

        // 017: the category menu.
        {
            auto& box = inspector.categoryBox();
            const int chosen = box.getSelectedId();
            box.showPopup();
            auto* panel = box.openPanel();
            bool finds = false, moves = false;
            if (panel != nullptr)
            {
                panel->type ("sound");
                const auto texts = panel->shownTexts();
                finds = panel->highlightedText() == "Sound effects" && texts.contains ("Riser") && texts.contains ("Foley") && ! texts.contains ("Kick");
                snap (main, "d57-category-menu.png");
                panel->keyPressed (juce::KeyPress (juce::KeyPress::downKey));
                moves = panel->highlightedText() == "Impact";
                panel->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
            }
            check (panel != nullptr && finds && moves, "SV-BETA-017: typing \"sound\" highlights Sound effects and lists what is under it; the down arrow moves to the next entry");
            check (box.openPanel() == nullptr && box.getSelectedId() == chosen, "SV-BETA-017: Escape closes the menu without a change");
            const auto labelBefore = model->undoLabel();
            const auto id = model->selectedId().value_or (0);
            box.showPopup();
            if (auto* p = box.openPanel()) { p->type ("sound"); if (p->field().onReturnKey) p->field().onReturnKey(); }
            const auto slug = db.scalarText ("SELECT COALESCE((SELECT t.slug || ' ' || l.source FROM sample_labels l JOIN taxonomy t ON t.id = l.taxon_id WHERE l.is_primary = 1 AND l.sample_id = " + std::to_string (id) + "), '')");
            check (slug == "fx user_override", "SV-BETA-017: Return chooses the highlighted entry (" + slug + ")");
            if (model->undoLabel() != labelBefore) model->undo();
        }

        // 008: the evidence rows; Accept on the measured pitch.
        {
            const auto id = db.scalarInt ("SELECT COALESCE((SELECT sample_id FROM assertions WHERE subject = 'root_note' AND source = 'dsp' AND superseded_at IS NULL LIMIT 1), 0)");
            const bool shown = id > 0 && show (id) >= 0;
            const auto beforeAccept = stored (id);
            const auto labelBefore = model->undoLabel();
            const auto d = model->detail (id);
            bool hz = false;
            for (auto& r : d.rootReview) hz = hz || (r.label == "Measured" && r.meta.find ("Hz") != std::string::npos && r.value.find ("MIDI") != std::string::npos);
            snap (inspector, "d57-root-evidence.png");
            const bool pressed = shown && inspector.pressReview ("Measured", true);
            const auto accepted = stored (id);
            if (model->undoLabel() != labelBefore) model->undo();
            check (shown && hz && pressed && accepted.rfind ("user_override ", 0) == 0 && stored (id) == beforeAccept,
                   "SV-BETA-008: the measured pitch has its own row (Hz and MIDI number); Accept makes it yours (" + beforeAccept + " to " + accepted + "); Undo takes it back");
        }
        // D-57 section 5: the browser's menu offers to analyse exactly the selected samples.
        {
            model->selectAll();
            const auto n = (int) model->selectedSampleIds().size();
            bool offered = false;
            auto menu = main.browser().selectionMenu();
            for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
                offered = offered || (it.getItem().text.startsWith ("Analyse " + juce::String (n) + " Selected Samples") && it.getItem().isEnabled);
            check (n == (int) files.size() && offered, "D-57: with every sample selected, the menu offers \"Analyse " + std::to_string (n) + " Selected Samples\"");
            model->clearSelection();
        }
        model->setSource (was);
        model->selectBySubstring ("Amen_Break");
        main.refreshAll();
    }
    /** Organisation screen 01 deviation 7 and screen 07 deviation 4: the rail's highlight and the highlighted tab follow
        what is browsed. The window opens on the collection "Integration set". */
    void checkChromeFollowsSource()
    {
        auto& main = window->mainContent();
        auto& rail = main.railBar();
        auto& top = main.topBar();
        const Source coll = model->source();
        main.syncChromeToSource();   // the window was made after the source was set
        check (rail.active == 1 && top.activeTab == 0 && top.shownTab() == 1,
               "browsing a collection: the rail highlights Collections and the Collections tab is the highlighted one, with Browse's content shown");
        Source smart;
        smart.kind = SourceKind::smart; smart.nodeId = smartFolder.value; smart.label = "Amen breaks";
        model->setSource (smart);
        const bool smartOk = rail.active == 2 && top.shownTab() == 0;
        Source fav;
        fav.kind = SourceKind::favourites; fav.label = "Favourites";
        model->setSource (fav);
        const bool favOk = rail.active == 3 && top.shownTab() == 0;
        model->setSource (Source());
        const bool allOk = rail.active == 0 && top.shownTab() == 0;
        check (smartOk && favOk && allOk, "a smart folder highlights the rail's Smart folders, Favourites its own icon, All Samples the Libraries icon; the Browse tab is highlighted for each");
        model->setSource (coll);
        model->selectBySubstring ("Amen_Break");
        // a click on the highlighted Collections tab changes nothing (it already shows this collection); Browse goes to All Samples
        const auto at = [&top] (int tab) { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), top.tabBounds (tab).getCentre(), juce::ModifierKeys(),
                                                                    0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &top, &top, juce::Time::getCurrentTime(),
                                                                    top.tabBounds (tab).getCentre(), juce::Time::getCurrentTime(), 1, false); };
        top.mouseUp (at (1));
        const bool stays = model->source() == coll && top.activeTab == 0 && top.shownTab() == 1 && rail.active == 1;
        top.mouseUp (at (0));
        const bool toAll = model->source().kind == SourceKind::all && top.shownTab() == 0 && rail.active == 0;
        check (stays && toAll, "a click on the highlighted Collections tab keeps the collection; a click on Browse goes to All Samples");
        model->setSource (coll);
        // A rail icon that only scrolls the sidebar (Libraries, Collections, Smart folders) does not change what is browsed,
        // so the highlight stays on the source's icon.
        {
            const auto click = [&rail] (int i) { const auto c = rail.buttonBounds (i).getCentre();
                                                 return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), c, juce::ModifierKeys(), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                                                          &rail, &rail, juce::Time::getCurrentTime(), c, juce::Time::getCurrentTime(), 1, false); };
            rail.mouseUp (click (2));
            const bool smartScroll = rail.active == 1 && model->source() == coll;
            rail.mouseUp (click (0));
            const bool librariesScroll = rail.active == 1 && model->source() == coll;
            rail.mouseUp (click (3));
            const bool favourites = rail.active == 3 && model->source().kind == SourceKind::favourites;
            model->setSource (coll);
            check (smartScroll && librariesScroll && favourites && rail.active == 1,
                   "the rail's Smart folders and Libraries icons only scroll the sidebar: the highlight stays on Collections; Favourites changes what is browsed and takes it");
        }
        // The collection's row hidden in the sidebar (its group folded): the Collections tab is still the highlighted one.
        {
            auto& org = model->organisation();
            const auto parent = org.node (collection);
            const bool folded = parent && parent->parent && org.setCollapsed (*parent->parent, true).ok();
            model->rebuildTree();
            const bool rowVisible = NodeRows { window->mainContent(), *model }.visibleNow (collection.value);
            model->setSource (Source());
            model->setSource (coll);
            const bool ok = top.shownTab() == 1 && rail.active == 1;
            if (folded) (void) org.setCollapsed (*parent->parent, false);
            model->rebuildTree();
            check (folded && ! rowVisible && ok, "with the collection's group folded in the sidebar (its row not shown), browsing it still highlights the Collections tab");
        }
        model->selectBySubstring ("Amen_Break");
        check (model->source() == coll && model->selectedId() == std::optional<std::int64_t> (amen) && rail.active == 1 && top.shownTab() == 1,
               "back on the collection with the Amen break selected, the chrome follows again");
    }
    /** menuItemSelected is given an item's ID alone, so two items with one ID run one command. The D-51 merge gave
        Stream B's Export Collection and Import Collection the IDs of Stream F's Export and Kit Builder (14 and 15). */
    /** Owner question D-11, option b (the provisional default; owner package Q72). On a scratch library of the self-test's
        own (its folder and database under OUTDIR, never the showcase), analysed as an earlier build left it, without
        suggestions: opening it starts no scan; a rescan measures the new file only; Library > Measure Suggestions
        measures the rest. The switch's other position (option a) is checked through the start-up rule. */
    void checkSuggestionsOnRequest()
    {
        namespace lib = sv::library;
        const auto dir = out / "d11-scratch";
        std::error_code ec;
        fs::remove_all (dir, ec);
        const auto root = dir / "Samples", dbFile = dir / "data" / "library.sqlite", peaks = dir / "data" / "peaks.sqlite";
        svault::generateLibrary (root, 4, 11u);
        auto stagesUnder = [&] (sv::db::Database& db, const std::string& prefix)
        {
            return db.scalarInt ("SELECT count(*) FROM analysis_stages a JOIN sample_files s ON s.id = a.sample_id WHERE s.rel_path LIKE '" + prefix
                                 + "%' AND a.stage IN ('tempo', 'key', 'root_note', 'octave_check')");
        };
        {
            auto db = sv::db::openLibraryDatabase (dbFile);
            lib::registerLibrary (*db, root, "D-11 scratch");
            lib::ScanOptions so;
            so.threads = 2;
            so.peaksDatabase = peaks;
            so.reason = "integration self-test: the scan of an earlier build (no suggestions)";
            lib::Scanner scan (dbFile, so);
            scan.start();
            scan.wait();
            const auto without = lib::outdatedSuggestionCount (*db);
            check (scan.lastError().empty() && scan.progress().analysed.load() == 4 && without == 4,
                   "D-11: the scratch library's 4 files are analysed, without suggestions (" + std::to_string (without) + " without)");
            check (AppModel::startUpUpdateReason (*db, true, true).empty(), "D-11 option b: at start-up, files that only lack suggestions give no reason to scan");
            const auto a = AppModel::startUpUpdateReason (*db, true, false);
            check (a.find ("4 with outdated suggestions") != std::string::npos, "D-11, the switch off (option a): start-up would scan for them (" + a + ")");
        }
        AppModel::Options o;
        o.database = dbFile;
        o.peaks = peaks;
        o.audio = false;
        o.watchFolders = false;
        o.autoUpdate = true;   // as the app opens a library
        auto m = std::make_unique<AppModel> (o);
        check (m->suggestionsOnRequest() && ! m->scanRunning() && m->unmeasuredSuggestionCount() == 4,
               "D-11 option b: opening the library starts no scan, and its 4 files stay without suggestions");
        auto finished = [&m]
        {
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            while (m->scanRunning() && juce::Time::getMillisecondCounterHiRes() - t0 < 120000.0) { m->poll(); juce::Thread::sleep (20); }
            m->poll();
            return ! m->scanRunning();
        };
        svault::generateLibrary (root / "New", 1, 12u);
        m->rescan (false, 0, "integration self-test: a new file (Rescan New and Changed Files)");
        const bool scanned = finished();
        check (scanned && stagesUnder (m->database(), "New/") == 4 && m->unmeasuredSuggestionCount() == 4,
               "D-11 option b: Rescan New and Changed Files measures the new file's suggestions (" + std::to_string (stagesUnder (m->database(), "New/"))
                   + " of 4 stages) and none of the 4 existing files' (" + std::to_string (m->unmeasuredSuggestionCount()) + " still without)");
        // D-57 section 5: Analyse Selected Samples measures one chosen file of the four, with its progress panel.
        {
            const auto chosen = m->database().scalarInt ("SELECT id FROM sample_files WHERE rel_path LIKE 'Pack 1/%' ORDER BY id LIMIT 1");
            MeasurePanel panel (*m);
            panel.place ({ 0, 0, 900, 700 });
            m->measureSamples ({ chosen, chosen });
            panel.update();
            const bool shown = panel.isVisible() && panel.button().getButtonText() == "Cancel";
            const bool one = finished();
            panel.update();
            const auto result = m->measuring();
            snap (panel, "d57-measure-selected.png");
            check (shown && one && m->unmeasuredSuggestionCount() == 3 && panel.text() == "1 sample measured" && result.skipped.empty() && panel.button().getButtonText() == "Close",
                   "D-57: Analyse Selected Samples measures the chosen sample only (" + std::to_string (m->unmeasuredSuggestionCount()) + " of 4 still without; \"" + panel.text().toStdString() + "\")");
            panel.button().onClick();
            check (! panel.isVisible(), "D-57: Close puts the progress panel away");
        }
        m->measureSuggestions();
        const bool measured = finished();
        check (measured && m->unmeasuredSuggestionCount() == 0 && stagesUnder (m->database(), "Pack 1/") == 16,
               "D-11: Library > Measure Suggestions measures the existing library (" + std::to_string (m->unmeasuredSuggestionCount()) + " files left)");
        m.reset();
    }
    void checkMenuIds()
    {
        juce::MenuBarModel& bar = *window;
        const auto names = bar.getMenuBarNames();
        std::map<int, std::string> seen;
        std::string clashes;
        int items = 0;
        for (int i = 0; i < names.size(); ++i)
        {
            auto menu = bar.getMenuForIndex (i, names[i]);
            for (juce::PopupMenu::MenuItemIterator it (menu, true); it.next();)
            {
                const auto& item = it.getItem();
                if (item.itemID == 0) continue;   // separators, headers, submenu titles
                const auto label = (names[i] + " > " + item.text).toStdString();
                ++items;
                if (const auto [at, fresh] = seen.emplace (item.itemID, label); ! fresh)
                    clashes += " " + std::to_string (item.itemID) + " is " + at->second + " and " + label + ";";
            }
        }
        check (items > 20 && clashes.empty(), "every menu item has its own ID (" + std::to_string (items) + " items in "
                                                   + std::to_string (names.size()) + " menus), so each runs its own command" + clashes);
    }
    void fail (const std::string& why)
    {
        std::fprintf (stderr, "integration self-test failed: %s\n", why.c_str());
        juce::MessageManager::callAsync ([this] { done (1); });
    }
    /** A key pressed while `focus` (inside `win`) has the keyboard focus: delivered by that window's peer. */
    bool press (juce::Component& win, juce::Component& focus, juce::KeyPress key, const std::string& where)
    {
        focus.grabKeyboardFocus();
        auto* f = juce::Component::getCurrentlyFocusedComponent();
        check (f != nullptr && (f == &win || win.isParentOf (f)), "the keyboard focus is in the " + where);
        auto* peer = win.getPeer();
        return peer != nullptr && peer->handleKeyPress (key);
    }
    EditorHost* editor() { auto v = window->openEditors(); return v.empty() ? nullptr : v.front(); }
    void event (EditorHost& h, sv::editor::gui::EditorWindowA::Event e) { if (h.editorWindow().onEvent) h.editorWindow().onEvent (e); }
    std::string collectionName()
    {
        auto n = model->organisation().node (collection);
        return n ? n->name : std::string ("?");
    }
    void snap (juce::Component& c, const std::string& name)
    {
        const auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
        juce::File file (juce::String ((out / name).string()));
        file.deleteFile();
        juce::FileOutputStream f (file);
        if (f.openedOk()) juce::PNGImageFormat().writeImageToStream (img, f);
    }

    void timerCallback() override
    {
        const auto cmdE = juce::KeyPress ('e', juce::ModifierKeys::commandModifier, 0);
        const auto cmdZ = juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 0);
        auto& main = window->mainContent();
        if (vphase > 0) { virtualStep(); return; }   // doc 10, after the steps below
        if (step == 0)
        {
            // The app must be the active app with the main window key before a key can reach it, as for a person
            // using it. A process started from a shell, as on CI's hosted Mac, is not made active by macOS (Finder
            // and the Dock do that at launch). So the self-test does what a click on the window does: JUCE's click
            // path makes the app the foreground process (NSViewComponentPeer::redirectMouseDown), and the window
            // is brought to the front as the key window (toFront (true): makeKeyAndOrderFront). Activation is
            // asynchronous, so the test waits for the window to be focused (up to 10 s), and reports what it found.
            auto* peer = window->getPeer();
            const bool focused = peer != nullptr && peer->isFocused();
            if (focusTicks == 0)
            {
                std::printf ("main window at the start: app %s, window %s\n", juce::Process::isForegroundProcess() ? "active" : "not active",
                             focused ? "focused" : "not focused");
                std::fflush (stdout);
            }
            if (! focused && focusTicks % 20 == 0)
            {
                if (! juce::Process::isForegroundProcess()) juce::Process::makeForegroundProcess();
                window->toFront (true);
            }
            if (! focused && ++focusTicks < 100) return;
            std::printf ("main window before Command-E: app %s, window %s (after %d ticks of 100 ms)\n",
                         juce::Process::isForegroundProcess() ? "active" : "not active", focused ? "focused" : "not focused", focusTicks);
            std::fflush (stdout);
            // Command-E in the main window (the browser has the focus, as at start-up) opens the editor
            check (press (*window, main.browser(), cmdE, "main window (browser)"), "Command-E in the main window is handled there");
            step = 1;
            return;
        }
        if (editor() == nullptr && ++waits < 100) return;   // decoding on a worker (up to 10 s)
        stopTimer();
        {
            {
                auto* h = editor();
                check (h != nullptr && h->sampleId() == amen, "Command-E opened the sample editor on the selected sample (the collection's Amen break)");
                if (h == nullptr) { finish(); return; }
                const auto versions = model->database().scalarInt ("SELECT count(*) FROM virtual_recipe_history");
                event (*h, { "stage", 1, 0, "4" });   // Reverse
                event (*h, { "save" });
                check (model->database().scalarInt ("SELECT count(*) FROM virtual_recipe_history") == versions + 1 && ! h->document().modified(),
                       "Save in the editor wrote a version of the virtual sample");
                const auto after = snapshotState();
                check (! after.sampleRow.empty() && after.sampleRow == before.sampleRow && after.bytes == before.bytes,
                       "saving a version did not move, rename or write the sample (its row and its bytes are unchanged)");
                check (after.collectionItems == before.collectionItems && after.membership == before.membership,
                       "saving a version did not change the collection's items or the sample's membership in any folder or collection");
                check (after.smartResults == before.smartResults,
                       "saving a version did not change the smart folder's results (" + std::to_string (after.smartResults.size()) + " samples)");
                const auto virtualId = h->document().virtualSample() ? h->document().virtualSample()->id : 0;
                check (model->database().scalarInt ("SELECT count(*) FROM collection_items WHERE item_kind = 'virtual' AND virtual_id = " + std::to_string (virtualId)) == 0,
                       "the saved virtual sample was not put into any collection by the editor");
                snap (*window, "integration-main.png");
                snap (*h, "integration-editor.png");
                // one step in each window: an organisation step in the main window, an edit in the editor
                renamedFrom = collectionName();
                // The rename runs before the label is read: in one call, argument order is unspecified (found by stream B).
                const bool renamed = model->organise ("Rename", [this] { return model->organisation().rename (collection, "Integration set (renamed)"); })
                                     && collectionName() == "Integration set (renamed)";
                check (renamed && ! model->undoLabel().empty(),
                       "an organisation step in the main window (rename the collection; Edit > Undo: " + model->undoLabel() + ")");
                event (*h, { "stage", 0, 0, "4" });   // Reverse off
                editorSteps = (int) h->editorWindow().content().history.size();
                editorCurrent = h->editorWindow().content().historyCurrent;
                organisationUndo = model->undoLabel();
                // Command-Z in the editor undoes the editor's step only
                check (press (*h, h->editorWindow(), cmdZ, "editor window"), "Command-Z in the editor window is handled there");
                check (h->document().controller().recipe().region.reverse && h->editorWindow().content().historyCurrent == editorCurrent - 1,
                       "Command-Z in the editor undid the editor's own last step (Reverse off)");
                check (collectionName() == "Integration set (renamed)" && model->undoLabel() == organisationUndo,
                       "Command-Z in the editor left the organisation step alone (the collection keeps its new name)");
                editorCurrent = h->editorWindow().content().historyCurrent;
                // Command-Z in the main window undoes the organisation step only
                check (press (*window, main.browser(), cmdZ, "main window (browser)"), "Command-Z in the main window is handled there");
                check (collectionName() == renamedFrom, "Command-Z in the main window undid the organisation step (the rename)");
                check (h->editorWindow().content().historyCurrent == editorCurrent && h->document().controller().recipe().region.reverse,
                       "Command-Z in the main window left the editor's history alone");
                // Command-E in the editor opens nothing; in the main window it brings the open editor forward
                const bool used = press (*h, h->editorWindow(), cmdE, "editor window");
                check (! used && window->openEditors().size() == 1, "Command-E in the editor window does nothing (no second editor, not passed to the main window)");
                check (press (*window, main.browser(), cmdE, "main window (browser)") && window->openEditors().size() == 1,
                       "Command-E in the main window on a sample already open brings its editor forward (no second editor)");
                // after the editor's undo its recipe is the saved one again: nothing unsaved, nothing to ask on quit
                check (! h->document().modified(), "after the editor's undo nothing is unsaved (the saved recipe again)");

                // D-40: slices made in the editor are virtual samples of the library (Stream B's commands), put in no
                // collection, and one organisation step that Command-Z in the main window undoes
                event (*h, { "slices-detected", 4, 2, "50" });   // Equal, 4 slices
                const auto virtuals = [this] { return model->database().scalarInt ("SELECT count(*) FROM virtual_samples"); };
                const auto virtualsBefore = virtuals();
                std::size_t made = 0;
                const auto why = h->makeSlicesNow (made);   // stores the markers first, then makes the slices
                check (! why && made == 4 && virtuals() == virtualsBefore + 4,
                       "Slices \xe2\x86\x92 4 virtual samples saved the markers and made four slices" + (why ? ": " + *why : std::string()));
                const auto sliced = h->document().virtualSample() ? h->document().virtualSample()->id : 0;
                check (model->database().scalarInt ("SELECT count(*) FROM virtual_samples WHERE variation_of_id = " + std::to_string (sliced)
                                                    + " AND id IN (SELECT slice_virtual_id FROM virtual_slices WHERE virtual_id = " + std::to_string (sliced) + ")") == 4
                           && model->database().scalarInt ("SELECT count(*) FROM collection_items WHERE item_kind = 'virtual' AND virtual_id IN "
                                                           "(SELECT slice_virtual_id FROM virtual_slices WHERE virtual_id = " + std::to_string (sliced) + ")") == 0,
                       "each slice is a variation of the sliced sample, linked to its marker, and in no collection");
                const auto sliceState = snapshotState();
                const auto hashAfter = sv::xxh3_128 (sliceState.bytes.getData(), sliceState.bytes.getSize()).hex();
                check (sliceState.sampleRow == before.sampleRow && hashAfter == sourceHash && sliceState.bytes == before.bytes,
                       "making slices did not move, rename or write the sample (its row, and its bytes: xxh3-128 " + hashAfter + ")");
                check (sliceState.collectionItems == before.collectionItems && sliceState.membership == before.membership && sliceState.smartResults == before.smartResults,
                       "making slices changed no collection's items, no membership and no smart folder's results");
                // moving a marker that has a slice: Save offers a new version of that slice and of the one before it
                // (whose end moved); the window asks with these names first ("Save new versions of slices?")
                {
                    auto& session = h->document().controller().session();
                    const auto from = session.slices().size() > 1 ? session.slices()[1] : 0;
                    const auto to = from + 2205;   // 50 ms later
                    const auto ids = session.sliceIds();   // [0] the region start's slice, [2] the moved marker's
                    const bool moved = session.moveSlice (1, to).ok();
                    const auto names = h->movedSliceNames();
                    const std::string name = h->document().name();
                    check (moved && names == std::vector<std::string> { name + " S02", name + " S03" },
                           "moving the marker of slice S03 names S02 and S03 for a new version (S02's end moved with it)");
                    auto historyOf = [this] (std::optional<std::int64_t> id)
                    { return id ? model->database().scalarInt ("SELECT count(*) FROM virtual_recipe_history WHERE virtual_id = " + std::to_string (*id)) : -1; };
                    const auto h2 = historyOf (ids[1]), h3 = historyOf (ids[2]);
                    const auto saved = h->saveNow();
                    sv::editor::RecipeStore store (model->database());
                    auto regionOf = [&] (std::optional<std::int64_t> id) -> std::pair<std::int64_t, std::int64_t>
                    {
                        if (! id) return { -1, -1 };
                        auto q = model->database().prepare ("SELECT recipe_id FROM virtual_samples WHERE id = ?");
                        q.bind (1, *id);
                        if (! q.step()) return { -1, -1 };
                        auto r = store.recipe (q.int64 (0));
                        return r ? std::make_pair (r->region.startFrame, r->region.endFrame) : std::make_pair<std::int64_t, std::int64_t> (-1, -1);
                    };
                    auto marker = model->database().prepare ("SELECT detector, COALESCE(slice_virtual_id, 0) FROM virtual_slices WHERE virtual_id = ? AND start_frame = ?");
                    marker.bind (1, sliced);
                    marker.bind (2, to);
                    const bool stored = marker.step() && marker.text (0) == "user" && ids[2] && marker.int64 (1) == *ids[2];
                    check (! saved && stored && historyOf (ids[1]) == h2 + 1 && historyOf (ids[2]) == h3 + 1
                               && regionOf (ids[2]).first == to && regionOf (ids[1]).second == to,
                           "Save made a new version of S02 and S03 (their regions now end and start at the moved marker, to the frame); the marker moved, still linked"
                               + (saved ? ": " + *saved : std::string()));
                    check (press (*window, main.browser(), cmdZ, "main window (browser)") && historyOf (ids[1]) == h2 && historyOf (ids[2]) == h3
                               && regionOf (ids[2]).first == from,
                           "Command-Z in the main window undid the new versions (S03 starts at the marker's first frame again)");
                }
                check (press (*window, main.browser(), cmdZ, "main window (browser)"), "Command-Z in the main window is handled there");
                h->refreshSliceLinks();
                check (virtuals() == virtualsBefore && h->editorWindow().content().slicesToMake == 4
                           && model->database().scalarInt ("SELECT count(*) FROM virtual_slices WHERE virtual_id = " + std::to_string (sliced) + " AND slice_virtual_id IS NOT NULL") == 0,
                       "Command-Z in the main window undid making the slices (they and their links are gone); the editor offers four again");

                // follow-ups 3, 2 and 1 (lead, 20:04): a made slice whose end marker changes, stored markers outside the
                // region, and Undo and Redo of a marker save in the main window
                {
                    auto& session = h->document().controller().session();
                    const std::string name = h->document().name();
                    std::size_t remade = 0;
                    const auto again = h->makeSlicesNow (remade);
                    check (! again && remade == 4, "the four slices made again" + (again ? ": " + *again : std::string()));
                    auto idOf = [&] (const std::string& slice) -> std::int64_t
                    {
                        auto q = model->database().prepare ("SELECT id FROM virtual_samples WHERE variation_of_id = ? AND name = ? ORDER BY id DESC LIMIT 1");
                        q.bind (1, sliced);
                        q.bind (2, slice);
                        return q.step() ? q.int64 (0) : 0;
                    };
                    const auto s02 = idOf (name + " S02");
                    auto versionsOf = [this] (std::int64_t id) { return model->database().scalarInt ("SELECT count(*) FROM virtual_recipe_history WHERE virtual_id = " + std::to_string (id)); };
                    sv::editor::RecipeStore store (model->database());
                    auto endOf = [&] (std::int64_t id) -> std::int64_t
                    {
                        auto q = model->database().prepare ("SELECT recipe_id FROM virtual_samples WHERE id = ?");
                        q.bind (1, id);
                        if (! q.step()) return -1;
                        auto r = store.recipe (q.int64 (0));
                        return r ? r->region.endFrame : -1;
                    };
                    auto stored = [this, sliced] (std::int64_t frame)
                    {
                        return model->database().scalarInt ("SELECT count(*) FROM virtual_slices WHERE virtual_id = " + std::to_string (sliced)
                                                            + " AND start_frame = " + std::to_string (frame)) == 1;
                    };
                    // 3: a marker without a slice added inside S02, then moved: S02's end changes each time
                    const auto m0 = session.slices()[0], m1 = session.slices()[1];
                    const auto x = (m0 + m1) / 2;
                    const auto v0 = versionsOf (s02);
                    const bool added = session.addSlice (x).ok();
                    const auto namesAdded = h->movedSliceNames();
                    const auto savedAdded = h->saveNow();
                    check (added && namesAdded == std::vector<std::string> { name + " S02" } && ! savedAdded && versionsOf (s02) == v0 + 1 && endOf (s02) == x && stored (x),
                           "a marker without a slice added inside S02 ends it earlier: Save makes a new version of S02 (its end at the new marker, to the frame)");
                    const auto xi = (std::size_t) (std::find (session.slices().begin(), session.slices().end(), x) - session.slices().begin());
                    const bool movedX = session.moveSlice (xi, x + 441).ok();
                    const auto namesMoved = h->movedSliceNames();
                    const auto savedMoved = h->saveNow();
                    check (movedX && namesMoved == std::vector<std::string> { name + " S02" } && ! savedMoved && versionsOf (s02) == v0 + 2 && endOf (s02) == x + 441
                               && stored (x + 441) && ! stored (x),
                           "moving that marker (it has no slice, it ends S02) offers S02 again: a new version, its end at the moved marker");
                    // 2: the region ends at the moved marker: it and the markers after it lie outside the region now
                    const auto& r = h->document().controller().recipe();
                    const auto end = x + 441;
                    event (*h, { "region", r.region.startFrame, end });
                    event (*h, { "region-done" });
                    const auto outside = h->outsideMarkers (false).size(), outsideMade = h->outsideMarkers (true).size();
                    event (*h, { "save" });   // the window's Save asks first
                    auto* prompt = dynamic_cast<juce::AlertWindow*> (juce::Component::getCurrentlyModalComponent());
                    check (outside == 1 && outsideMade == 2 && prompt != nullptr && prompt->getName() == "Keep markers outside the region?",
                           "with the region ending at that marker, Save asks \"Keep markers outside the region?\" (1 without a slice; the 2 with slices stay anyway)");
                    if (prompt != nullptr) prompt->exitModalState (0);   // Cancel: nothing saved now
                    const auto kept = h->saveNow (true);
                    check (! kept && stored (end) && stored (m1) && h->outsideMarkers (false).size() == 1,
                           "Keep: the marker outside the region stays stored" + (kept ? ": " + *kept : std::string()));
                    const auto removed = h->saveNow (false);
                    check (! removed && ! stored (end) && stored (m1) && h->outsideMarkers (false).empty() && h->outsideMarkers (true).size() == 2,
                           "Remove: it is removed; the markers outside the region that have slices stay" + (removed ? ": " + *removed : std::string()));
                    // 1: Command-Z in the main window undoes that removal; the editor reads the markers again, so its next
                    // Save keeps the marker; Command-Shift-Z redoes the removal and the editor follows
                    check (press (*window, main.browser(), cmdZ, "main window (browser)") && stored (end), "Command-Z in the main window undoes the removal");
                    h->refreshSliceLinks();
                    const auto afterUndo = h->saveNow();
                    check (! afterUndo && stored (end) && h->outsideMarkers (false).size() == 1,
                           "the editor reads the restored marker; its next Save does not remove it again");
                    const auto cmdShiftZ = juce::KeyPress ('z', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 0);
                    check (press (*window, main.browser(), cmdShiftZ, "main window (browser)") && ! stored (end), "Command-Shift-Z in the main window redoes the removal");
                    h->refreshSliceLinks();
                    check (h->outsideMarkers (false).empty() && ! h->unsaved(), "the editor follows the redo (the marker is gone there too)");
                }
            }
        }
        beginVirtualPhase();
    }

    // ---- doc 10 (integration-work/A-virtual): virtual samples in a collection ---------------------------------
    // The editor's own virtual sample is added to the collection by its tile's drop (with unsaved changes, so it
    // asks to save first), and two of the slices made above by the organiser call that drop uses; a virtual
    // sample whose recipe the renderer refuses is added too. The browser lists them with their own fields; one
    // slice is auditioned (rendered on a worker, played by the engine's single sound, as long as its render),
    // then again from the render cache; the refused one plays nothing and says why; the other slice opens in
    // the editor from its row; Edit > Undo takes the three additions away; the source is unchanged.
    int vphase = 0, vwaits = 0, vRenders = 0;
    std::size_t vEditors = 0;
    std::int64_t vSliced = 0, vS1 = 0, vS2 = 0, vRefused = 0;
    std::string vName1, vName2, vRefusal;
    std::int64_t vVersions = 0, vNewMarker = 0;
    int playFirst = -1, playNext = -1;                 // D-51: Play in order (screen 07)
    std::unique_ptr<OrderPlayer> player;
    double vExpected = 0;
    State vBefore;
    bool vWait (bool ready)   // true while not ready, for up to 10 s; then the step's checks fail
    {
        if (ready || ++vwaits > 100) { vwaits = 0; return false; }
        return true;
    }
    bool inCollection (std::int64_t virtualId)
    {
        return model->database().scalarInt ("SELECT count(*) FROM collection_items WHERE item_kind = 'virtual' AND node_id = " + std::to_string (collection.value)
                                            + " AND virtual_id = " + std::to_string (virtualId)) == 1;
    }
    int rowOf (std::int64_t virtualId)
    {
        for (int i = 0; i < (int) model->resultCount(); ++i)
            if (auto* r = model->row (i); r && r->id == -virtualId) return i;
        return -1;
    }
    std::int64_t historyCount (std::int64_t virtualId)
    {
        return model->database().scalarInt ("SELECT count(*) FROM virtual_recipe_history WHERE virtual_id = " + std::to_string (virtualId));
    }
    void beginVirtualPhase()
    {
        auto* h = editor();
        if (h == nullptr || ! h->document().virtualSample()) { check (false, "virtual samples: the editor is open on a saved virtual sample"); finish(); return; }
        vSliced = h->document().virtualSample()->id;
        {
            auto q = model->database().prepare ("SELECT id, name FROM virtual_samples WHERE trashed_at IS NULL AND id IN "
                                                "(SELECT slice_virtual_id FROM virtual_slices WHERE virtual_id = ?) ORDER BY name LIMIT 2");
            q.bind (1, vSliced);
            if (q.step()) { vS1 = q.int64 (0); vName1 = q.text (1); }
            if (q.step()) { vS2 = q.int64 (0); vName2 = q.text (1); }
        }
        if (vS1 == 0 || vS2 == 0) { check (false, "virtual samples: two slices of the sliced sample exist"); finish(); return; }
        vBefore = snapshotState();
        // an unsaved change, then the tile dropped on the collection: "Save before adding?", answered Save and Add
        event (*h, { "stage", h->document().controller().recipe().region.reverse ? 0 : 1, 0, "4" });
        vVersions = historyCount (vSliced);
        // the drop as the sidebar receives it from the tile's drag (the editor's own description, at a row's centre)
        const NodeRows rows { window->mainContent(), *model };
        auto dropOn = [&] (sv::virt::NodeId node) { return rows.dropItem (node.value, h->tileDragDescription(), &h->editorWindow()); };
        const bool onSmart = dropOn (smartFolder);
        check (onSmart && juce::Component::getCurrentlyModalComponent() == nullptr && ! inCollection (vSliced)
                   && model->database().scalarInt ("SELECT count(*) FROM collection_items WHERE virtual_id = " + std::to_string (vSliced)) == 0,
               "the tile dropped on a smart folder is refused by the sidebar (it fills itself from its rules): nothing asked, nothing added");
        const bool onCollection = dropOn (collection);
        auto* prompt = dynamic_cast<juce::AlertWindow*> (juce::Component::getCurrentlyModalComponent());
        check (onCollection && h->unsaved() && prompt != nullptr && prompt->getName() == "Save before adding?" && ! inCollection (vSliced),
               "the editor's tile dropped on the sidebar's collection with an unsaved change asks \"Save before adding?\" and adds nothing yet");
        if (prompt != nullptr) prompt->exitModalState (1);   // Save and Add
        vphase = 1;
        startTimer (100);
    }
    void virtualStep()
    {
        const auto cmdE = juce::KeyPress ('e', juce::ModifierKeys::commandModifier, 0);
        auto& main = window->mainContent();
        auto* h = editor();
        switch (vphase)
        {
            case 1:
            {
                if (vWait (inCollection (vSliced))) return;
                check (inCollection (vSliced) && historyCount (vSliced) == vVersions + 1 && h != nullptr && ! h->unsaved() && ! model->undoLabel().empty(),
                       "Save and Add saved a version, then added the editor's virtual sample to the collection (one organisation step)");
                // a new marker, then "Slices -> 1 virtual sample..." answered with "Put them in" the collection
                const auto& marks = h->editorWindow().content().slices;
                vNewMarker = marks.size() >= 2 ? (marks[0] + marks[1]) / 2 : 0;
                event (*h, { "slice-add", vNewMarker });
                event (*h, { "slices-to-virtual", 1 });
                auto* prompt = dynamic_cast<juce::AlertWindow*> (juce::Component::getCurrentlyModalComponent());
                auto* box = prompt != nullptr ? prompt->getComboBoxComponent ("place") : nullptr;
                int chosen = -1;
                const int byDefault = box != nullptr ? box->getSelectedItemIndex() : -1;
                if (box != nullptr)
                    for (int i = 0; i < box->getNumItems(); ++i)
                        if (box->getItemText (i).endsWith ("Integration set")) { chosen = i; box->setSelectedItemIndex (i); }
                check (prompt != nullptr && prompt->getName() == "Make slices?" && box != nullptr && byDefault == 0 && chosen > 0,
                       "\"Make slices?\" offers \"Put them in\" (not in a folder or collection by default; the collection listed)");
                if (prompt != nullptr) prompt->exitModalState (1);   // Make Slices
                vphase = 2;
                return;
            }
            case 2:
            {
                std::int64_t made = 0;
                {
                    auto q = model->database().prepare ("SELECT COALESCE(slice_virtual_id, 0) FROM virtual_slices WHERE virtual_id = ? AND start_frame = ?");
                    q.bind (1, vSliced);
                    q.bind (2, vNewMarker);
                    if (q.step()) made = q.int64 (0);
                }
                if (vWait (made > 0 && inCollection (made))) return;
                check (made > 0 && inCollection (made) && h != nullptr && h->editorWindow().content().slicesToMake == 0,
                       "Make Slices made the new slice and put it in the collection (one more organisation step)");
                // the organiser call the tile's drop makes, for two slices at once; then a recipe the renderer refuses
                const bool added = model->addVirtualSamples (collection.value, { vS1, vS2 });
                check (added && inCollection (vS1) && inCollection (vS2), "two slices added to the collection as one organisation step");
                sv::editor::RecipeStore store (model->database());
                auto rec = store.recipe (store.virtualSample (vS1) ? store.virtualSample (vS1)->recipeId : 0);
                if (rec)
                {
                    auto refusedRecipe = *rec;
                    refusedRecipe.pitch.mode = sv::recipe::PitchMode::shift;   // pitch shift keeping the length: refused until S-5
                    refusedRecipe.pitch.transposeSemitones = 3;
                    const auto problems = sv::render::checkRenderable (refusedRecipe);
                    vRefusal = problems.empty() ? std::string() : problems.front().message;
                    auto made = store.create (amen, "Refused pitch shift", refusedRecipe);
                    if (made) vRefused = made->id;
                }
                check (vRefused > 0 && ! vRefusal.empty() && model->addVirtualSamples (collection.value, { vRefused }),
                       "a virtual sample whose recipe the renderer refuses (" + vRefusal + ") added to the collection");
                // the browser on the collection: each virtual sample with its own name, length, root and tempo
                Source s;
                s.kind = SourceKind::collection;
                s.nodeId = collection.value;
                s.label = "Integration set";
                model->setSource (s);
                main.refreshAll();
                bool fields = true;
                for (auto id : { vS1, vS2, vSliced })
                {
                    const int i = rowOf (id);
                    const auto* r = i >= 0 ? model->row (i) : nullptr;
                    const auto* kind = i >= 0 ? model->manualRow (i) : nullptr;
                    auto q = model->database().prepare ("SELECT name, COALESCE(out_duration_ms, -1), out_root_midi, out_bpm FROM virtual_samples WHERE id = ?");
                    q.bind (1, id);
                    const bool found = q.step();
                    fields = fields && found && r != nullptr && kind != nullptr && kind->kind == AppModel::ManualRow::Kind::virtualSample
                             && r->filename.rfind (q.text (0), 0) == 0 && r->durationMs == q.int64 (1) && r->status == "virtual"
                             && r->rootMidi == (q.optInt (2) ? std::optional<int> ((int) *q.optInt (2)) : std::nullopt) && r->bpm == q.optReal (3);
                }
                const auto& info = model->manualInfo();
                check (fields && info && info->originals == 1 && info->virtualItems == 5,
                       "the browser lists the collection's five virtual samples beside its original, each with its own name, length, root and tempo");
                snap (main.browser(), "virtual-rows.png");
                {
                    const auto view = model->currentView();
                    model->setView (View::list);   // the list draws the "Virtual" tag in the saved order
                    main.refreshAll();
                    snap (main.browser(), "virtual-rows-list.png");
                    model->setView (view);
                    main.refreshAll();
                }
                // audition: rendered on a worker, then the engine's single sound
                vExpected = -1;
                if (auto recipe = store.recipe (store.virtualSample (vS1) ? store.virtualSample (vS1)->recipeId : 0); recipe && h != nullptr)
                    if (auto audio = sv::render::renderAudio (*h->document().pcm(), *recipe, {}, {}); audio && audio->sampleRate > 0)
                        vExpected = (double) audio->frames() / audio->sampleRate;   // the slice's render, independently of the app's cache
                vRenders = model->virtualRendersMade();
                model->select (rowOf (vS1), true);
                vphase = 3;
                return;
            }
            case 3:
            {
                if (vWait (model->playing() && model->playingClipId() == -vS1)) return;
                const double rate = model->auditionDeviceRate();
                char b[128];
                std::snprintf (b, sizeof b, "%.4f s (its render %.4f s)", model->lengthSeconds(), vExpected);
                check (model->playing() && model->playingClipId() == -vS1 && vExpected > 0 && std::abs (model->lengthSeconds() - vExpected) <= 2.0 / rate
                           && model->virtualRendersMade() == vRenders + 1,
                       std::string ("selecting the slice's row renders it on a worker and the engine plays it: ") + b);
                model->stop();
                model->select (rowOf (vS1), true);   // again: from the render cache, no new render
                vphase = 4;
                return;
            }
            case 4:
            {
                if (vWait (model->playing() && model->playingClipId() == -vS1)) return;
                check (model->playing() && model->playingClipId() == -vS1 && model->virtualRendersMade() == vRenders + 1 && model->virtualRendersKept() >= 1,
                       "selected again, it plays from the render cache (" + std::to_string (model->virtualRendersMade()) + " render made, "
                           + std::to_string (model->virtualRendersKept()) + " kept)");
                model->stop();
                model->select (rowOf (vRefused), true);
                check (! vRefusal.empty() && model->auditionProblem().find (vRefusal) != std::string::npos && model->statusText() == model->auditionProblem()
                           && model->virtualRendersMade() == vRenders + 1,
                       "the refused recipe plays nothing; the status gives the renderer's reason: " + model->auditionProblem());
                check (model->auditionProblem().find ("original, " + model->editedFrom (vRefused)) != std::string::npos && ! model->editedFrom (vRefused).empty(),
                       "D-73: and names the original, which was not played in its place");
                // doc 10's offline badge: with the source's library offline the row says so and plays nothing
                {
                    const auto library = model->database().scalarInt ("SELECT library_id FROM sample_files WHERE id = " + std::to_string (amen));
                    const auto state = model->database().scalarText ("SELECT state FROM libraries WHERE id = " + std::to_string (library));
                    model->database().exec ("UPDATE libraries SET state = 'offline' WHERE id = " + std::to_string (library));
                    model->refresh (false);
                    const int i = rowOf (vS2);
                    const auto* r = i >= 0 ? model->row (i) : nullptr;
                    const bool offline = r != nullptr && ! r->libraryOnline;
                    if (i >= 0) model->select (i, true);
                    const auto why = model->auditionProblem();
                    model->database().exec ("UPDATE libraries SET state = '" + state + "' WHERE id = " + std::to_string (library));
                    model->refresh (false);
                    check (offline && why.find ("offline") != std::string::npos && ! (model->playing() && model->playingClipId() == -vS2),
                           "with its source's library offline, the virtual row is marked offline and plays nothing: " + why);
                }
                // the other slice opens in the editor from its row (Command-E; a double-click does the same)
                model->select (rowOf (vS2), false);
                vEditors = window->openEditors().size();
                check (press (*window, main.browser(), cmdE, "main window (browser)"), "Command-E on the virtual sample's row is handled");
                vphase = 5;
                return;
            }
            case 5:
            {
                EditorHost* opened = nullptr;
                for (auto* e : window->openEditors()) if (e->openedVirtualId() == vS2) opened = e;
                if (vWait (opened != nullptr)) return;
                check (opened != nullptr && window->openEditors().size() == vEditors + 1 && opened->document().virtualSample()
                           && opened->document().virtualSample()->id == vS2 && opened->document().name() == vName2 && ! opened->document().versions().empty(),
                       "Command-E opened the editor on that virtual sample's current version (" + vName2 + ")");
                main.browser().grabKeyboardFocus();
                press (*window, main.browser(), cmdE, "main window (browser)");
                check (window->openEditors().size() == vEditors + 1, "Command-E on it again brings that editor forward (no second editor)");
                // Edit > Undo takes the last two additions away, newest first (the tile's and the question's stay)
                const auto label = model->undoLabel();
                model->undo();
                const bool refusedGone = ! inCollection (vRefused) && inCollection (vS1) && inCollection (vS2);
                model->undo();
                const bool slicesGone = ! inCollection (vS1) && ! inCollection (vS2) && inCollection (vSliced);
                const auto after = snapshotState();
                check (! label.empty() && refusedGone && slicesGone,
                       "Edit > Undo (\"" + label + "\") takes the additions away one step at a time, newest first");
                const auto hash = sv::xxh3_128 (after.bytes.getData(), after.bytes.getSize()).hex();
                check (after.sampleRow == vBefore.sampleRow && after.bytes == vBefore.bytes && hash == sourceHash,
                       "the source sample is unchanged after adding, auditioning and opening its virtual samples (xxh3-128 " + hash + ")");
                vphase = 6;
                return;
            }
            case 6:
            {
                // Stream B, D-51: the virtual sample's own Info tab (AV-7), the saved order's row commands (Delete,
                // the row menu's Copy to) and D-09's independent copies made by Stream C's recipe store, through the
                // real window and model, on the tile's virtual sample left in the collection.
                auto& main = window->mainContent();
                auto& db = model->database();
                auto nameOf = [&] (std::int64_t id) { return db.scalarText ("SELECT COALESCE((SELECT name FROM virtual_samples WHERE id = " + std::to_string (id) + "), '')"); };
                const int row = rowOf (vSliced);
                check (row >= 0, "D-51: the tile's virtual sample is listed in the collection");
                if (row < 0) { finish(); return; }
                model->select (row, false);
                main.inspector().setTab (0);
                auto& vi = main.inspector().virtualInspector();
                check (vi.hasVirtual() && vi.isVisible(), "D-51 (AV-7): selecting the virtual row shows the virtual sample's own Info tab");
                snap (*window, "d51-virtual-info.png");      // the owner question's preview (docs/parallel/owner-questions/B)
                // Its name typed into the Name field and confirmed with Return: one undo step, shown in the list.
                juce::TextEditor* nameField = nullptr;
                for (auto* c : vi.getChildren())
                    if (auto* te = dynamic_cast<juce::TextEditor*> (c); te != nullptr && te->getTitle() == "Name of the virtual sample") nameField = te;
                const auto oldName = nameOf (vSliced);
                if (nameField != nullptr && nameField->onReturnKey) { nameField->setText ("Amen D-51", false); nameField->onReturnKey(); }
                const int renamedRow = rowOf (vSliced);
                const auto* rr = renamedRow >= 0 ? model->row (renamedRow) : nullptr;
                check (nameField != nullptr && nameOf (vSliced) == "Amen D-51" && rr != nullptr && rr->filename.rfind ("Amen D-51", 0) == 0
                           && model->undoLabel() == "Rename \xE2\x80\x9C" + oldName + "\xE2\x80\x9D",
                       "D-51 (AV-7): the name typed in the Info tab is saved (one undo step, \"" + model->undoLabel() + "\") and the row shows it");
                check (model->selectedVirtualId() == std::optional<std::int64_t> (vSliced) && vi.hasVirtual(),
                       "after the rename the renamed virtual sample is still the selected row (the list is made again; the selection does not jump to the first row)");
                model->undo();
                check (nameOf (vSliced) == oldName, "D-51 (AV-7): Edit > Undo gives the virtual sample its name back");
                check (model->selectedVirtualId() == std::optional<std::int64_t> (vSliced), "after Edit > Undo it is still the selected row");
                // In the sorted view (Order: Name) a rename moves the row: the selection moves with it, so a second edit in the
                // Info tab changes the same virtual sample. A move is refused there (the saved order is not changed).
                {
                    model->setManualView (false);
                    model->select (rowOf (vSliced), false);
                    const int before = model->selectedIndex();
                    const auto itemsBefore = snapshotState().collectionItems;
                    auto rename = [&] (const std::string& to)
                    {
                        sv::virt::VirtualSampleEdit e; e.name = to;
                        return model->organise ("Could not rename", [&] { return sv::virt::editVirtualSample (model->organisation(), [this] { return model->writesBlocked(); }, vSliced, e); });
                    };
                    const bool first = rename ("0000 first by name");
                    const int atFirst = model->selectedIndex();
                    const bool keptFirst = model->selectedVirtualId() == std::optional<std::int64_t> (vSliced) && atFirst == rowOf (vSliced);
                    const bool last = rename ("zzzz last by name");
                    const int atLast = model->selectedIndex();
                    const bool keptLast = model->selectedVirtualId() == std::optional<std::int64_t> (vSliced) && atLast == rowOf (vSliced);
                    sv::virt::VirtualSampleEdit rate; rate.rating = std::optional<int> (5);
                    const bool rated = model->organise ("Could not rate", [&] { return sv::virt::editVirtualSample (model->organisation(), [this] { return model->writesBlocked(); }, vSliced, rate); });
                    const bool ratedSame = db.scalarInt ("SELECT COALESCE(rating, 0) FROM virtual_samples WHERE id = " + std::to_string (vSliced)) == 5
                                           && model->selectedVirtualId() == std::optional<std::int64_t> (vSliced);
                    model->moveManualItem (atLast, 0);
                    const bool moveRefused = snapshotState().collectionItems == itemsBefore && model->selectedIndex() == atLast;
                    model->undo(); model->undo(); model->undo();
                    const bool undone = nameOf (vSliced) == oldName && model->selectedVirtualId() == std::optional<std::int64_t> (vSliced);
                    model->setManualView (true);
                    model->select (rowOf (vSliced), false);
                    check (first && last && rated && keptFirst && keptLast && atFirst != atLast && ratedSame && moveRefused && undone,
                           "Order: Name: a renamed virtual sample moves in the list (row " + std::to_string (before) + " to " + std::to_string (atFirst) + ", then "
                           + std::to_string (atLast) + ") and stays the selected row; the next edit changes it, not another row; a move is refused; three Undos restore it");
                }
                // The Delete key on the row removes the reference only; Edit > Undo puts it back.
                model->select (rowOf (vSliced), false);
                const bool handled = press (*window, main.browser(), juce::KeyPress (juce::KeyPress::deleteKey), "main window (browser)");
                const bool removed = ! inCollection (vSliced) && nameOf (vSliced) == oldName;
                const auto removeLabel = model->undoLabel();
                model->undo();
                check (handled && removed && inCollection (vSliced) && removeLabel.rfind ("Remove ", 0) == 0,
                       "D-51: Delete removes the row's reference from the collection, never the virtual sample (\"" + removeLabel + "\"); Edit > Undo puts it back");
                // The row menu's Copy to: an independent copy (D-09) in another folder, made by Stream C's recipe store.
                auto& org = model->organisation();
                sv::virt::NewNode tf; tf.name = "D-51 copies";
                auto target = org.create (tf);
                model->rebuildTree();
                juce::PopupMenu menu;
                addItemCommands (*model, rowOf (vSliced), menu, {});
                bool invoked = false;
                int seen = 0;                 // the first "D-51 copies" is Move to's, the second Copy to's
                for (juce::PopupMenu::MenuItemIterator it (menu, true); it.next();)
                    if (it.getItem().text == "D-51 copies" && it.getItem().action && ! invoked && ++seen == 2) { it.getItem().action(); invoked = true; }
                std::int64_t copied = 0;
                if (target)
                    copied = db.scalarInt ("SELECT COALESCE((SELECT virtual_id FROM collection_items WHERE node_id = " + std::to_string (target->value) + "), 0)");
                const bool independent = copied > 0 && copied != vSliced && inCollection (vSliced) && historyCount (copied) == 1
                    && db.scalarInt ("SELECT recipe_id FROM virtual_samples WHERE id = " + std::to_string (copied))
                       == db.scalarInt ("SELECT recipe_id FROM virtual_samples WHERE id = " + std::to_string (vSliced));
                const auto copyLabel = model->undoLabel();
                model->undo();
                check (target.ok() && invoked && independent && copyLabel.rfind ("Copy ", 0) == 0 && db.scalarInt ("SELECT count(*) FROM virtual_samples WHERE id = " + std::to_string (copied)) == 0,
                       "D-51 (D-09): the row menu's Copy to makes an independent virtual sample (own identity and first version, same recipe) in the other folder (\""
                           + copyLabel + "\"); Edit > Undo removes it");
                // Duplicating the collection copies each of its virtual samples independently too (refused before the copier,
                // screen 02 deviation 3): one new virtual sample per distinct virtual sample in it.
                const auto vsBefore = db.scalarInt ("SELECT count(*) FROM virtual_samples");
                const auto distinct = db.scalarInt ("SELECT count(DISTINCT virtual_id) FROM collection_items WHERE node_id = " + std::to_string (collection.value));
                const bool duplicated = model->organise ("Could not duplicate it", [&]() -> sv::Result<void> { auto r = org.duplicate (collection); if (! r) return r.error(); return {}; });
                const auto vsAfter = db.scalarInt ("SELECT count(*) FROM virtual_samples");
                model->undo();
                check (duplicated && distinct > 0 && vsAfter == vsBefore + distinct && db.scalarInt ("SELECT count(*) FROM virtual_samples") == vsBefore,
                       "D-51 (D-09): duplicating the collection makes an independent copy of each of its " + std::to_string (distinct)
                           + " virtual samples; Edit > Undo removes them");
                // Recently deleted (doc 10 §2; B-4 answer (b), provisional): the row menu's Move to Recently Deleted hides the
                // row (its reference stays), the sidebar shows the Recently deleted row, its dialogue lists it, Put Back
                // restores it; Edit > Undo goes back through both steps.
                {
                    juce::PopupMenu menu2;
                    addItemCommands (*model, rowOf (vSliced), menu2, {});
                    bool moved = false;
                    for (juce::PopupMenu::MenuItemIterator it (menu2, true); it.next();)
                        if (it.getItem().text == "Move to Recently Deleted" && it.getItem().action && ! moved) { it.getItem().action(); moved = true; }
                    model->rebuildTree();
                    const bool hidden = moved && rowOf (vSliced) < 0 && inCollection (vSliced);
                    bool sidebarRow = false;
                    for (auto& t : model->tree()) if (t.id == recentlyDeletedRowId && t.count >= 1) sidebarRow = true;
                    RecentlyDeletedDialog dialog (*model);
                    const bool listed = dialog.rowCount() >= 1;
                    const auto movedLabel = model->undoLabel();
                    const bool putBack = model->organise ("Could not put it back", [&] { return sv::virt::putBackVirtualSamples (org, {}, { vSliced }); });
                    const bool back = rowOf (vSliced) >= 0;
                    model->undo();                                      // Put Back
                    const bool againHidden = rowOf (vSliced) < 0;
                    model->undo();                                      // Move to Recently Deleted
                    model->rebuildTree();
                    bool rowGone = true;
                    for (auto& t : model->tree()) if (t.id == recentlyDeletedRowId) rowGone = false;
                    check (hidden && sidebarRow && listed && movedLabel.rfind ("Move ", 0) == 0 && putBack && back && againHidden && rowOf (vSliced) >= 0 && rowGone,
                           "D-51 (doc 10 §2): Move to Recently Deleted hides the virtual row (\"" + movedLabel + "\"), the sidebar's Recently deleted row and dialogue list it, "
                           "Put Back restores it, and Edit > Undo steps back through both");
                }
                // Screen 05 deviation 4: the editor's "Put it in" box shows the chosen place's icon before its name, and every
                // place in its list carries its icon (the group the test made, its collection's parent, is chosen).
                {
                    const auto group = org.node (collection);
                    auto setup = SmartFolderEditor::forNew (*model, group && group->parent ? std::optional<std::int64_t> (group->parent->value) : std::nullopt);
                    auto* editor = SmartFolderEditor::show (main, *model, setup);
                    main.resized();
                    const bool shown = editor != nullptr && editor->placeIconShown();
                    const int withIcons = editor != nullptr ? editor->placesWithIcons() : 0;
                    if (editor != nullptr) snap (main, "d51-put-it-in.png");
                    delete editor;
                    check (shown && withIcons >= 1,
                           "D-51 (screen 05 deviation 4): \"Put it in\" shows the chosen place's icon before its name, and " + std::to_string (withIcons) + " places in its list carry their icons");
                }
                // Screen 07 deviation 5: a row dragged by its handle in the saved order carries its chip (screen 04's: icon and
                // name) at the pointer, with the insert line. Shown as a preview: nothing is moved.
                {
                    auto& browser = main.browser();
                    const auto viewBefore = model->currentView();
                    const auto sizesBefore = main.panelLayout();
                    if (main.groupsArea()) { auto l = sizesBefore; l.upperShare = 0.9; main.setPanelLayout (l); }   // D-61: the rows and the pointer under them in view
                    model->setView (View::list);                 // the saved order is a list (the test was in Grid)
                    browser.updateFromModel();
                    const int rows = (int) model->resultCount();
                    const auto beforeOrder = snapshotState().collectionItems;
                    const auto plain = browser.createComponentSnapshot (browser.getLocalBounds(), true, 1.0f);
                    const bool previewing = rows >= 2 && browser.previewReorder (0, rows);
                    const auto dragged = browser.createComponentSnapshot (browser.getLocalBounds(), true, 1.0f);
                    const auto chip = browser.reorderChipBounds();
                    // The chip's own fill (the theme's raised surface) at its left edge, where the plain list has none.
                    const auto inside = chip.getSmallestIntegerContainer().getIntersection (browser.getLocalBounds());
                    const bool drawn = previewing && chip.getWidth() > 60 && chip.getHeight() == 32.0f && browser.getLocalBounds().toFloat().contains (chip)
                                       && dragged.getPixelAt (inside.getX() + 5, inside.getCentreY()) == theme().colour (C::raised).withAlpha (1.0f)
                                       && plain.getPixelAt (inside.getX() + 5, inside.getCentreY()) != dragged.getPixelAt (inside.getX() + 5, inside.getCentreY());
                    if (previewing) snap (main, "d51-drag-row-chip.png");
                    browser.endReorderPreview();
                    const auto after = browser.createComponentSnapshot (browser.getLocalBounds(), true, 1.0f);
                    const bool gone = browser.reorderChipBounds().isEmpty() && after.getPixelAt (inside.getX() + 5, inside.getCentreY()) == plain.getPixelAt (inside.getX() + 5, inside.getCentreY());
                    check (drawn && gone && snapshotState().collectionItems == beforeOrder,
                           "D-51 (screen 07 deviation 5): a row dragged in the saved order shows its chip at the pointer (" + std::to_string ((int) chip.getWidth())
                           + " x " + std::to_string ((int) chip.getHeight()) + " px, " + std::to_string (rows) + " rows); the preview moves nothing and leaves no chip");
                    main.setPanelLayout (sizesBefore);
                    model->setView (viewBefore);
                    browser.updateFromModel();
                }
                // Stream 1 (D-53): a row drag carries what the row is (its id and kind), not the row numbers it had when the
                // button went down. The list is made again while the row is held (here: another row is removed, as a scan
                // ending or an edit elsewhere would do it); the release then moves the row that was picked up to the place the
                // line showed, moves nothing when the row that was picked up is gone, and nothing when the row the line stood
                // before is gone.
                {
                    auto& browser = main.browser();
                    const auto viewBefore = model->currentView();
                    model->setView (View::list);
                    browser.updateFromModel();
                    using Row = AppModel::RowIdentity;
                    auto order = [&]
                    {
                        std::vector<Row> v;
                        for (int i = 0; i < (int) model->resultCount(); ++i) if (const auto r = model->manualIdentity (i)) v.push_back (*r);
                        return v;
                    };
                    const auto start = order();
                    const auto itemsBefore = snapshotState().collectionItems;
                    // Rows that are items (not references kept from a backup): the last is dragged, one between is removed.
                    std::vector<int> movable;
                    if (const auto& info = model->manualInfo())
                        for (int i = 0; i < (int) info->itemIds.size(); ++i) if (info->itemIds[(std::size_t) i] > 0) movable.push_back (i);
                    bool ran = false, movedTheRowPickedUp = false, draggedGone = false, targetGone = false, restored = false;
                    if (movable.size() >= 3 && start.size() == model->resultCount() && movable.front() >= 0)
                    {
                        ran = true;
                        const int d = movable.back(), b = movable[movable.size() - 2];
                        const Row dragged = start[(std::size_t) d], bystander = start[(std::size_t) b];
                        auto without = [] (std::vector<Row> v, const Row& r) { v.erase (std::remove (v.begin(), v.end(), r), v.end()); return v; };
                        auto removeRow = [&] (const Row& r)
                        {
                            const int at = model->manualIndexOf (r);
                            const auto item = at >= 0 ? model->manualInfo()->itemIds[(std::size_t) at] : 0;
                            const bool ok = model->organise ("Could not remove", [&] { return model->organisation().removeItems ({ item }); });
                            browser.updateFromModel();
                            return ok;
                        };
                        // 1. Row d is dragged to before the first row; another row goes meanwhile.
                        bool ok = browser.previewReorder (d, 0) && removeRow (bystander);
                        browser.dropReorder();
                        browser.updateFromModel();
                        auto expected = without (without (start, bystander), dragged);
                        expected.insert (expected.begin(), dragged);
                        movedTheRowPickedUp = ok && order() == expected;
                        model->undo(); model->undo();
                        browser.updateFromModel();
                        restored = order() == start && snapshotState().collectionItems == itemsBefore;
                        // 2. The row that was picked up goes while it is held.
                        ok = browser.previewReorder (d, 0) && removeRow (dragged);
                        browser.dropReorder();
                        browser.updateFromModel();
                        draggedGone = ok && order() == without (start, dragged) && browser.reorderChipBounds().isEmpty();
                        model->undo();
                        browser.updateFromModel();
                        restored = restored && order() == start && snapshotState().collectionItems == itemsBefore;
                        // 3. The row the line stood before goes while the other is held.
                        ok = browser.previewReorder (d, b) && removeRow (bystander);
                        browser.dropReorder();
                        browser.updateFromModel();
                        targetGone = ok && order() == without (start, bystander);
                        model->undo();
                        browser.updateFromModel();
                        restored = restored && order() == start && snapshotState().collectionItems == itemsBefore;
                    }
                    check (ran && movedTheRowPickedUp && draggedGone && targetGone && restored,
                           "Row drag by identity (" + std::to_string (start.size()) + " rows): with another row removed while a row is held, the release moves the row that "
                           "was picked up to where the line stood" + (movedTheRowPickedUp ? "" : " [FAILED]") + "; with the held row removed nothing moves"
                           + (draggedGone ? "" : " [FAILED]") + "; with the line's row removed nothing moves" + (targetGone ? "" : " [FAILED]")
                           + "; Undo restores the saved order each time" + (restored ? "" : " [FAILED]") + (ran ? "" : " [not run: fewer than 3 item rows]"));
                    model->setView (viewBefore);
                    browser.updateFromModel();
                }
                // Screen 07 deviation 8: "Order: Name" lists the same rows as the saved order (virtual samples and references not
                // found too), by name; the catalogue samples stand as the database orders them by name; the saved order is kept.
                {
                    auto& browser = main.browser();
                    const auto viewBefore = model->currentView();
                    model->setView (View::list);
                    auto listed = [&]
                    {
                        std::vector<std::pair<std::int64_t, std::string>> rows;
                        for (int i = 0; i < (int) model->resultCount(); ++i) if (const auto* r = model->row (i)) rows.push_back ({ r->id, r->filename });
                        return rows;
                    };
                    const auto saved = listed();
                    const auto itemsBefore = snapshotState().collectionItems;
                    model->setManualView (false);
                    browser.updateFromModel();
                    const auto sorted = listed();
                    bool inNameOrder = true, kinds = true;
                    int virtualRows = 0;
                    std::vector<std::int64_t> catalogue, reference;
                    for (std::size_t i = 0; i < sorted.size(); ++i)
                    {
                        if (i > 0 && sv::virt::compareNoCase (sorted[i - 1].second, sorted[i].second) > 0) inNameOrder = false;
                        const auto* kind = model->manualRow ((int) i);
                        if (sorted[i].first > 0) catalogue.push_back (sorted[i].first);
                        else { ++virtualRows; kinds = kinds && kind != nullptr && kind->kind != AppModel::ManualRow::Kind::original; }
                    }
                    {
                        auto st = model->database().prepare ("SELECT s.id FROM collection_items c JOIN sample_files s ON s.id = c.sample_id WHERE c.node_id = ?1 ORDER BY s.filename COLLATE NOCASE, s.id");
                        st.bind (1, collection.value);
                        while (st.step()) reference.push_back (st.int64 (0));
                    }
                    auto a = saved, b = sorted;
                    std::sort (a.begin(), a.end()); std::sort (b.begin(), b.end());
                    const bool sameRows = a == b && ! saved.empty();
                    const bool reordered = sorted != saved;
                    if (! sorted.empty()) snap (main, "d51-sorted-view.png");
                    model->setManualView (true);
                    browser.updateFromModel();
                    const bool back = listed() == saved && snapshotState().collectionItems == itemsBefore;
                    check (sameRows && inNameOrder && kinds && virtualRows >= 1 && catalogue == reference && reordered && back,
                           "D-51 (screen 07 deviation 8): Order: Name lists all " + std::to_string (sorted.size()) + " rows of the saved order by name ("
                           + std::to_string (virtualRows) + " virtual, " + std::to_string (catalogue.size()) + " from the catalogue in the database's name order); "
                           "Order: Manual shows the saved order again, unchanged");
                    model->setView (viewBefore);
                    browser.updateFromModel();
                }
                // The Info tab of a slice with a long name: "A recipe applied to ..., made from ..." needs more than the two
                // lines reserved for it; all of it is drawn above the box (it ran over the box's first line before).
                {
                    const auto viewBefore = model->currentView();
                    const int selectedBefore = model->selectedIndex();
                    model->setView (View::list);
                    int longest = -1; std::size_t length = 0;
                    for (int i = 0; i < (int) model->resultCount(); ++i)
                        if (const auto* r = model->row (i); r && r->id < 0 && r->filename.size() > length) { longest = i; length = r->filename.size(); }
                    if (longest >= 0) model->select (longest, false);
                    main.inspector().setTab (0);
                    main.refreshAll();
                    auto& vi = main.inspector().virtualInspector();
                    const auto text = vi.sourceTextBounds();
                    const int lines = vi.sourceTextLines();
                    const bool clear = vi.hasVirtual() && lines >= 3 && text.getHeight() > 2 * 18.0f && text.getBottom() <= vi.detailsBoxTop() - 8.0f;
                    if (vi.hasVirtual()) snap (main.inspector(), "d51-info-source-text.png");
                    check (clear, "D-51 (Info tab): the source text of a virtual sample (" + std::to_string (lines) + " lines, to y " + std::to_string ((int) text.getBottom())
                                  + ") ends above the box under it (at y " + std::to_string ((int) vi.detailsBoxTop()) + ")");
                    if (selectedBefore >= 0) model->select (selectedBefore, false);
                    model->setView (viewBefore);
                    main.refreshAll();
                }
                // Screen 05 with screen 03's popover (deviation 6): a smart folder created with a colour and an icon is one undo step.
                {
                    const auto icon = org.builtinIcon ("genre.jungle");
                    std::string why;
                    const auto stepsBefore = db.scalarInt ("SELECT count(*) FROM command_journal WHERE command = 'organisation.change' AND undone = 0");
                    // the colour as the popover's first swatch writes it (the organisation palette, from the theme; AP-04)
                    const auto swatch = organisationSwatches (false)[1];
                    const std::string colour = swatch ? ("#" + swatch->toDisplayString (false).toUpperCase()).toStdString() : std::string();
                    const auto made = icon && ! colour.empty() ? model->createSmartFolder ("D-51 jungle", std::nullopt, smartQuery, colour, why, *icon) : std::nullopt;
                    const auto info = made ? org.node (sv::virt::NodeId { *made }) : sv::Result<sv::virt::NodeInfo> (sv::Error { "not_found", why });
                    const bool styled = info && info->colour == std::optional<std::string> (colour) && info->icon && info->icon->key == "genre.jungle";
                    const auto stepsAfter = db.scalarInt ("SELECT count(*) FROM command_journal WHERE command = 'organisation.change' AND undone = 0");
                    model->undo();
                    check (styled && stepsAfter == stepsBefore + 1 && made && ! org.node (sv::virt::NodeId { *made }).ok(),
                           "D-51 (screen 05 deviation 6): a smart folder made with a colour and an icon is one undo step; Edit > Undo removes it" + (why.empty() ? std::string() : ": " + why));
                }
                // Portable collections (doc 10 §5): the browsed collection can be exported; the file reads back, the
                // import's question says what was found, and importing adds it at the top level as one undo step.
                {
                    const bool exportable = canExportPortableCollection (*model);
                    const auto file = out / "d51-integration-set.svcollection";
                    sv::virt::CollectionExportOptions eo;
                    eo.iconFolder = model->iconFolder();
                    const auto written = sv::virt::writeCollectionFile (org, collection, file, eo);
                    auto read = written ? sv::virt::readCollectionFile (file) : sv::Result<sv::virt::VerifiedCollection> (written.error());
                    auto plan = read ? sv::virt::planCollectionImport (org, *read) : sv::Result<sv::virt::CollectionImportPlan> (read.error());
                    const auto question = plan ? portableImportSummary (*plan).toStdString() : std::string();
                    const auto top = org.children (std::nullopt);
                    const auto nodesBefore = db.scalarInt ("SELECT count(*) FROM collection_nodes");
                    const bool imported = plan && model->organise ("Could not import the collection", [&]() -> sv::Result<void>
                    {
                        sv::virt::CollectionImportOptions io; io.acceptUnresolved = true; io.iconFolder = model->iconFolder();
                        auto r = sv::virt::importCollection (org, *plan, io); if (! r) return r.error(); return {};
                    });
                    const auto topAfter = org.children (std::nullopt);
                    const bool added = imported && top && topAfter && topAfter->size() == top->size() + 1;
                    model->undo();
                    check (exportable && written.ok() && plan.ok() && question.find ("Integration set") != std::string::npos && question.find ("found in your libraries") != std::string::npos
                               && added && db.scalarInt ("SELECT count(*) FROM collection_nodes") == nodesBefore,
                           "D-51 (doc 10 §5): the collection exports as a portable collection; its import says what was found (\"" + question.substr (0, 80)
                               + "...\"), adds it at the top level as one step, and Edit > Undo removes it");
                }
                const auto after = snapshotState();
                const auto hash = sv::xxh3_128 (after.bytes.getData(), after.bytes.getSize()).hex();
                check (after.sampleRow == vBefore.sampleRow && after.bytes == vBefore.bytes && hash == sourceHash,
                       "D-51: the source sample is unchanged after the Info tab's edit, the removal, the copies, the portable collection and their undo (xxh3-128 " + hash + ")");
                // Screen 07's Play in order, from the Amen break's row: when it has played, the next row (the virtual sample) plays.
                playFirst = -1;
                for (int i = 0; i < (int) model->resultCount(); ++i) if (auto* r = model->row (i); r && r->id == amen) playFirst = i;
                playNext = rowOf (vSliced);
                check (playFirst >= 0 && playNext > playFirst, "D-51: the collection lists the Amen break, then the virtual sample");
                if (playFirst < 0 || playNext <= playFirst) { finish(); return; }
                model->select (playFirst, false);
                player = std::make_unique<OrderPlayer> (*model);
                player->start();
                check (player->active() && model->selectedIndex() == playFirst, "D-51 (screen 07): Play in order starts at the selected row");
                vphase = 7;
                return;
            }
            case 7:
            {
                if (vWait (model->selectedIndex() == playNext || ! player->active())) return;
                const bool advanced = model->selectedIndex() == playNext && player->active();
                player->stop();
                check (advanced && ! player->active(), "D-51 (screen 07): when the Amen break has played, Play in order plays the next row (the virtual sample); Stop ends it");
                // Screen 08 (D-51, owner question Q74 open): the backup dialogue says in words what a backup does not carry.
                {
                    backupFile = out / "d51-organisation.svorg.json";
                    sv::virt::BackupOptions bo;
                    bo.iconFolder = model->iconFolder();
                    bo.createdBy = std::string ("Sonic Vault ") + SV_VERSION;
                    const auto written = sv::virt::writeBackupFile (model->organisation(), backupFile, bo);
                    auto* d = OrganisationBackupDialog::showBackup (main, *model);
                    main.resized();
                    const auto note = d != nullptr ? d->shownNote() : juce::String();
                    bool names = true;
                    for (const char* word : { "virtual samples", "recipes", "slice markers", "Recently Deleted", "undo history", "audio files", "not found" }) names = names && note.contains (word);
                    const bool fits = d != nullptr && d->shownNoteFits();
                    if (d != nullptr) { snap (main, "d51-backup-not-included.png"); main.removeChildComponent (d); delete d; }
                    check (written.ok() && names && fits && note == OrganisationBackupDialog::notIncludedText(),
                           "D-51 (screen 08): the backup dialogue names what a backup does not carry (virtual samples, recipes, slice markers, Recently Deleted, undo history), all of it shown");
                    restoreItems = snapshotState().collectionItems;
                    restoreDialog = written.ok() ? OrganisationBackupDialog::showRestore (main, *model, backupFile) : nullptr;
                    if (restoreDialog == nullptr) { check (false, "D-51 (screen 08): the restore dialogue opens on the backup just made"); finish(); return; }
                }
                vphase = 8;
                return;
            }
            case 8:
            {
                // The restore report, checked on the worker; then "Replace my organisation" chosen (nothing is restored here).
                if (vWait (restoreDialog->reportShown())) return;
                const bool shown = restoreDialog->reportShown();
                main.resized();
                const bool addFits = shown && restoreDialog->shownNoteFits() && restoreDialog->shownNote().contains ("never moves, copies or deletes audio files");
                restoreDialog->chooseReplace (true);
                const auto note = restoreDialog->shownNote();
                const bool says = note == OrganisationBackupDialog::replaceConsequenceText() && note.contains ("not moved to Recently Deleted") && note.contains ("in no folder")
                                  && note.contains ("backed up first");
                const bool fits = restoreDialog->shownNoteFits() && restoreDialog->primaryButtonWhole();
                if (shown) snap (main, "d51-restore-replace-text.png");
                restoreDialog->chooseReplace (false);
                main.removeChildComponent (restoreDialog); delete restoreDialog; restoreDialog = nullptr;
                check (shown && addFits && says && fits && snapshotState().collectionItems == restoreItems,
                       "D-51 (screen 08): choosing Replace my organisation states that the replaced folders' own virtual samples stay in the library database, in no folder, "
                       "and are not moved to Recently Deleted; all of it is shown; nothing was restored");
                finish();
                return;
            }
            default: finish(); return;
        }
    }
    void finish()
    {
        stopTimer();
        std::fprintf (stdout, "%d check(s) failed\n", failures);
        const int rc = failures == 0 ? 0 : 1;
        juce::MessageManager::callAsync ([this, rc] { done (rc); });
    }

    fs::path out;
    fs::path backupFile;                                   // screen 08's texts (D-51)
    OrganisationBackupDialog* restoreDialog = nullptr;
    std::vector<std::string> restoreItems;
    std::unique_ptr<AppModel> model;
    std::unique_ptr<Settings> settings;
    std::unique_ptr<MainWindow> window;
    std::function<void (int)> done;
    std::int64_t amen = 0;
    sv::virt::NodeId collection, smartFolder;
    sv::search::SmartQuery smartQuery;
    State before;
    std::string renamedFrom, organisationUndo, sourceHash;
    int step = 0, waits = 0, failures = 0, editorSteps = 0, editorCurrent = 0;
    int focusTicks = 0;   // step 0: ticks waited for the main window to be focused (macOS activation)
};


/** D-51 (Stream F): export in the integrated app, run for real (CI's other self-tests run the same way, under
    a virtual display). On the showcase library: a virtual sample of the Amen break is saved through Stream C's
    RecipeStore, then the export sheet (File > Export's sheet) exports the break and the virtual sample to a
    folder under OUTDIR with SFZ and MPC programs, through the job engine on a worker, with progress and the
    final report. Every written file is read back by the app's validation and again here, independently: the
    copy byte for byte against its source, the render decoded and compared sample by sample with the source
    reversed at -6 dB. A destination inside the library is refused before anything is written. The kit
    builder plans a kit (SFZ; an MPC round robin is refused) and exports it as an MPC program. The Pack builder
    tab shows the projects. Every library file is hashed before and after (rule 1). Screens are rendered to
    OUTDIR for the owner's package.
    SonicVault --export-selftest OUTDIR --db FILE --peaks FILE */
class ExportSelfTest final : private juce::Timer
{
public:
    ExportSelfTest (const juce::StringArray& args, std::function<void (int)> finish) : done (std::move (finish))
    {
        // OUTDIR as an absolute path: CI passes a relative one, and an export goes only to a full path the person
        // chose (ExportService refuses a relative destination, which would resolve against the current folder).
        out = fs::absolute (sv::utf8ToPath (argValue (args, "--export-selftest").toStdString()));
        fs::create_directories (out);
        AppModel::Options o;
        o.database = argValue (args, "--db").toStdString();
        o.peaks = argValue (args, "--peaks").toStdString();
        o.audio = false;
        o.simulatedAudio = true;
        o.watchFolders = false;
        o.autoUpdate = false;
        model = std::make_unique<AppModel> (o);
        model->setOrganisationSidebar (true);
        settings = std::make_unique<Settings> (out / "settings.xml");
        if (! model->selectBySubstring ("Amen_Break") || ! model->selectedId()) { fail ("no Amen_Break sample"); return; }
        amen = *model->selectedId();
        for (const auto& l : model->libraries()) roots.push_back (l.root);
        before = hashLibraries();
        check (! before.empty(), "the library's files are hashed before the test (" + std::to_string (before.size()) + " files)");
        // A virtual sample of the break, saved as the editor's Save saves one (Stream C's RecipeStore)
        auto& db = model->database();
        auto st = db.prepare ("SELECT uuid, lower(hex(audio_hash)), sample_rate, channels, frames FROM sample_files WHERE id = ?1");
        st.bind (1, amen);
        if (! st.step()) { fail ("the break has no row"); return; }
        auto recipe = sv::recipe::makeNeutral ({ st.text (0), sv::contracts::hashText (st.text (1)), st.int64 (2), st.int64 (3), st.int64 (4) });
        recipe.region.reverse = true;
        recipe.level.gainDb = -6.0;
        auto made = sv::editor::RecipeStore (db).create (amen, "Amen reversed", recipe);
        if (! made) { fail ("virtual sample: " + made.error().message); return; }
        virtualId = made->id;
        amenFile = model->absolutePath (amen);
        destination = out / "exports";
        fs::create_directories (destination);
        window = std::make_unique<MainWindow> ("SONIC-VAULT", *model, *settings);
        startTimer (100);
    }
    ~ExportSelfTest() override { stopTimer(); window.reset(); settings.reset(); model.reset(); }

private:
    std::map<std::string, std::string> hashLibraries()
    {
        std::map<std::string, std::string> h;
        for (const auto& root : roots)
        {
            std::error_code ec;
            for (auto it = fs::recursive_directory_iterator (root, ec); ! ec && it != fs::recursive_directory_iterator(); it.increment (ec))
            {
                if (! it->is_regular_file()) continue;
                std::ifstream f (it->path(), std::ios::binary);
                const std::string bytes ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>());
                h[sv::pathToUtf8 (it->path())] = sv::sha256Hex (bytes);
            }
        }
        return h;
    }
    static std::string fileBytes (const fs::path& p)
    {
        std::ifstream f (p, std::ios::binary);
        return std::string ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>());
    }
    void check (bool ok, const std::string& what)
    {
        std::fprintf (stdout, "%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
        std::fflush (stdout);
        ++checks;
        if (! ok) ++failures;
    }
    void fail (const std::string& why)
    {
        std::fprintf (stderr, "export self-test failed: %s\n", why.c_str());
        juce::MessageManager::callAsync ([this] { done (1); });
    }
    void snap (const std::string& name)
    {
        auto& c = window->mainContent();
        const auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
        juce::File file (juce::String ((out / name).string()));
        file.deleteFile();
        juce::FileOutputStream f (file);
        const bool ok = f.openedOk() && juce::PNGImageFormat().writeImageToStream (img, f);
        std::fprintf (stdout, "%s %s (%d x %d)\n", ok ? "rendered" : "COULD NOT RENDER", name.c_str(), img.getWidth(), img.getHeight());
    }
    /** True when `ready`; otherwise waits (up to `limit` ticks of 100 ms), then fails the step. */
    bool waiting (bool ready, int limit, const std::string& what)
    {
        if (ready) { waits = 0; return false; }
        if (++waits < limit) return true;
        check (false, what + " (timed out)");
        finish();
        return true;
    }
    void finish()
    {
        stopTimer();
        if (step != 99)
        {
            step = 99;
            const auto after = hashLibraries();
            check (after == before, "every file of the library is unchanged after the exports (" + std::to_string (after.size()) + " files; rule 1)");
        }
        std::fprintf (stdout, "export self-test: %d of %d checks passed\n", checks - failures, checks);
        std::fflush (stdout);
        juce::MessageManager::callAsync ([this] { done (failures == 0 ? 0 : 1); });
    }
    bool hasIssue (const sv::exp::PreparedExport& p, const std::string& code)
    {
        return std::any_of (p.plan.issues.begin(), p.plan.issues.end(), [&] (const sv::exp::PlanIssue& i) { return i.code == code; });
    }
    void checkWrittenExport (const sv::exp::ExportOutcome& o)
    {
        namespace ex = sv::exp;
        check (o.report.state == ex::JobState::completed, std::string ("the export completed (") + ex::jobStateName (o.report.state) + ")");
        check (o.verify.passed(), "the app's validation read every written file back and every check passed: " + o.verify.summary());
        check (o.verify.files.size() == 5, "five files were read back: the break, the virtual sample, two programs and the manifest");
        check (o.renders == 0, "the export reused the preview's render from the render store (C6): no second render");
        const auto pack = o.report.target;
        // independent read-back: the copy is its source, byte for byte
        const auto copy = pack / amenFile.filename();
        check (fs::exists (copy) && sv::sha256Hex (fileBytes (copy)) == sv::sha256Hex (fileBytes (amenFile)),
               "the original was copied byte for byte (SHA-256 equal to the source's)");
        // the render, decoded by C1's reader: the source reversed at -6 dB, sample by sample
        auto src = sv::audio::PcmReader::open (amenFile);
        auto ren = sv::audio::PcmReader::open (pack / "Amen reversed.wav");
        check (src.ok() && ren.ok(), "the source and the rendered virtual sample decode");
        if (src.ok() && ren.ok())
        {
            const auto& si = (*src)->info();
            const auto& ri = (*ren)->info();
            check (ri.sampleRate == si.sampleRate && ri.channels == si.channels && ri.frames == si.frames,
                   "the render has the source's rate, channels and length (" + std::to_string (ri.frames) + " frames)");
            if (ri.frames == si.frames && ri.channels == si.channels && si.frames > 0)
            {
                const auto n = si.frames;
                const int ch = si.channels;
                std::vector<std::vector<float>> a ((std::size_t) ch, std::vector<float> ((std::size_t) n)), b = a;
                std::vector<float*> pa, pb;
                for (int c = 0; c < ch; ++c) { pa.push_back (a[(std::size_t) c].data()); pb.push_back (b[(std::size_t) c].data()); }
                const bool readA = (*src)->read (0, n, pa.data()).ok(), readB = (*ren)->read (0, n, pb.data()).ok();
                double worst = 0;
                const double gain = std::pow (10.0, -6.0 / 20.0);
                for (int c = 0; c < ch; ++c)
                    for (std::int64_t i = 0; i < n; ++i)
                        worst = std::max (worst, std::abs ((double) b[(std::size_t) c][(std::size_t) i] - gain * a[(std::size_t) c][(std::size_t) (n - 1 - i)]));
                char buf[64];
                std::snprintf (buf, sizeof buf, "%.2e", worst);
                check (readA && readB && worst < 1.0e-3, std::string ("the render is the source reversed at -6 dB, sample by sample (largest difference ") + buf
                                                       + ", within the word length's dither; limit 1e-3)");
            }
        }
        const auto xpm = fileBytes (pack / sv::utf8ToPath (sv::pathToUtf8 (pack.filename()) + ".xpm"));
        check (xpm.find ("HARDWARE COMPATIBILITY UNVERIFIED") != std::string::npos, "the MPC program says in the file that its hardware compatibility is unverified");
        const auto manifest = sv::json::parse (fileBytes (pack / sv::exp::manifestFileName));
        bool marked = false;
        if (manifest) for (const auto& i : (*manifest)["issues"].items()) marked = marked || i["code"].asString() == sv::exp::unverifiedIssueCode;
        check (marked, "the manifest marks the MPC program's hardware compatibility as unverified");
        auto& db = model->database();
        auto job = db.prepare ("SELECT state, json_extract (report_json, '$.verification.passed'), id FROM export_jobs WHERE uuid = ?1");
        job.bind (1, o.jobUuid);
        const bool row = job.step();
        check (row && job.text (0) == "completed" && job.int64 (1) == 1, "the job is recorded in the library (export_jobs: completed, with its validation)");
        if (row)
        {
            auto items = db.prepare ("SELECT count(*), sum (state = 'done') FROM export_items WHERE job_id = ?1");
            items.bind (1, job.int64 (2));
            check (items.step() && items.int64 (0) == 2 && items.int64 (1) == 2, "both items are recorded as done (export_items)");
        }
        check (db.scalarInt ("SELECT count(*) FROM cache_pins WHERE owner_kind = 'export_job'") == 0,
               "the job's render-store pins were released (cache_pins mirrored; ADR-0028)");
        check (db.scalarInt ("SELECT count(*) FROM cache_entries WHERE kind = 'preview_render'") >= 1, "the render is mirrored into cache_entries");
    }

    void timerCallback() override
    {
        namespace ex = sv::exp;
        switch (step)
        {
            case 0:
            {
                ex::ExportScope scope;
                scope.items = { { ex::ItemRef::Kind::sample, amen }, { ex::ItemRef::Kind::virtualSample, virtualId } };
                scope.label = "Self-Test Pack";
                sheet = window->showExport (scope);
                sheet->setDestination (destination);
                sheet->setPrograms ({ ex::ProgramFormat::sfz, ex::ProgramFormat::mpcXpm });
                step = 1;
                return;
            }
            case 1:
            {
                if (waiting (! sheet->planning() && sheet->prepared() != nullptr, 300, "the export was planned and checked")) return;
                const auto& p = *sheet->prepared();
                std::string why;
                for (const auto& b : p.blockers) why += "\n      blocked: " + b;
                check (p.canExport(), "the selection can be exported to the chosen folder (every check passed)" + why);
                check (p.copies == 1 && p.renders == 1, "the plan copies the original and renders the virtual sample");
                check (hasIssue (p, ex::unverifiedIssueCode), "the plan says that the MPC program's hardware compatibility is unverified");
                check (p.programPaths.size() == 2, "the SFZ and MPC programs are planned");
                snap ("export-01-settings.png");
                sheet->showPage (ExportSheet::Page::qa);
                step = 2;
                return;
            }
            case 2:
            {
                check (sheet->prepared()->qa.itemsChecked == 2, "pack QA checked both items of the plan");
                snap ("export-05-pack-qa.png");
                sheet->showPage (ExportSheet::Page::previews);   // screen 04
                sheet->previewItem (1, true);                    // the virtual sample, played as it will be written
                step = 20;
                return;
            }
            case 20:
            {
                const auto* pv = sheet->selectedPreview();
                // the engine reports playing once its (simulated) audio thread has taken the clip: wait for that too
                if (waiting (pv != nullptr && pv->item == 1 && ! sheet->previewBusy() && model->playing(), 300, "the virtual sample's preview was made and plays")) return;
                check (pv->madeNow && pv->preview.cacheEntry.has_value() && fs::exists (pv->preview.file),
                       "previews: the virtual sample was rendered through C4 into the render store (C6), as the export will write it");
                const double expected = 20.0 * std::log10 (1.0 / std::pow (10.0, -6.0 / 20.0));
                char buf[96];
                std::snprintf (buf, sizeof buf, "%.3f dB (expected %.3f)", pv->levelMatchDb, expected);
                check (std::abs (pv->levelMatchDb - expected) < 0.05, std::string ("previews: level matched by RMS, the render 6 dB quieter is brought up by ") + buf);
                check (model->playing(), "previews: the file as exported plays (B)");
                sheet->playSide (false);                         // A/B: switch to the source while it plays
                check (model->playing(), "previews: switching to the source (A) keeps playing");
                check (hashLibraries() == before, "previews: every file of the library is unchanged after the preview and the A/B switch (rule 1)");
                snap ("export-04-previews.png");
                sheet->showPage (ExportSheet::Page::settings);   // stops the preview
                sheet->setDestination (roots.front());   // inside the library: refused before anything is written
                step = 3;
                return;
            }
            case 3:
            {
                if (waiting (! sheet->planning() && sheet->prepared() != nullptr, 300, "the export to the library was planned")) return;
                const auto& p = *sheet->prepared();
                check (! p.canExport() && p.preflight.status.code == ex::errc::destinationInsideLibrary,
                       "a destination inside the library is refused while planning (destination_inside_library)");
                sheet->pressExport();
                check (sheet->page() == ExportSheet::Page::refusals, "pressing Export shows the refusals, not a running export");
                snap ("export-02-refusals.png");
                sheet->showPage (ExportSheet::Page::settings);
                sheet->setDestination (destination);
                step = 4;
                return;
            }
            case 4:
            {
                if (waiting (! sheet->planning() && sheet->prepared() != nullptr && sheet->prepared()->canExport(), 300,
                             "the export was planned again" + (sheet->prepared() && ! sheet->prepared()->blockers.empty() ? ": " + sheet->prepared()->blockers.front() : std::string()))) return;
                sheet->pressExport();
                check (sheet->page() == ExportSheet::Page::running, "Export starts the job on a worker; the sheet shows its progress and Stop");
                snap ("export-04-progress.png");
                step = 5;
                return;
            }
            case 5:
            {
                if (waiting (sheet->page() == ExportSheet::Page::report, 900, "the export finished")) return;
                snap ("export-06-report.png");
                if (! sheet->outcome()) { check (false, "the export has an outcome: " + sheet->statusLine().toStdString()); finish(); return; }
                checkWrittenExport (*sheet->outcome());
                sheet->close();
                // the kit builder: the break, its virtual sample and seven more samples of the library
                std::vector<ex::ItemRef> items { { ex::ItemRef::Kind::sample, amen }, { ex::ItemRef::Kind::virtualSample, virtualId } };
                auto st = model->database().prepare ("SELECT id FROM sample_files WHERE status = 'analysed' AND id <> ?1 ORDER BY rel_path LIMIT 7");
                st.bind (1, amen);
                while (st.step()) items.push_back ({ ex::ItemRef::Kind::sample, st.int64 (0) });
                kit = window->showKitBuilder (items, "Self-Test Kit");
                step = 6;
                return;
            }
            case 6:
            {
                if (waiting (! kit->planning() && kit->prepared() != nullptr, 300, "the kit was planned")) return;
                check (kit->prepared()->canExport(), "the kit (one sample per pad) can be exported with an SFZ program");
                kit->selectPad (0);
                kit->addLayer ({ ex::ItemRef::Kind::virtualSample, virtualId });
                kit->splitVelocityEvenly();
                step = 7;
                return;
            }
            case 7:
            {
                if (waiting (! kit->planning() && kit->prepared() != nullptr, 300, "the kit was planned with two velocity layers")) return;
                check (kit->prepared()->canExport() && kit->spec().pads[0].layers.size() == 2 && kit->spec().pads[0].layers[1].loVel == 64,
                       "pad 1 has two velocity layers (1-63, 64-127) and the kit can still be exported");
                snap ("export-03-kit-builder.png");   // also lays out the pads for the drops below
                {
                    // a library file dropped on pad 10 (empty) becomes its layer; a file outside every library is refused
                    std::int64_t other = 0;
                    auto st = model->database().prepare ("SELECT id FROM sample_files WHERE status = 'analysed' AND id <> ?1 ORDER BY rel_path DESC LIMIT 1");
                    st.bind (1, amen);
                    if (st.step()) other = st.int64 (0);
                    const auto at = kit->padArea (9).getCentre().roundToInt();
                    kit->filesDropped (juce::StringArray (juce::String (sv::pathToUtf8 (model->absolutePath (other)))), at.x, at.y);
                    const auto& pad = kit->spec().pads[9];
                    check (other != 0 && pad.layers.size() == 1 && pad.layers[0].item == ex::ItemRef { ex::ItemRef::Kind::sample, other },
                           "a sample dropped on pad 10 of the kit builder becomes its layer");
                    {
                        // the preview: pad 10 with the dropped sample, and the same file dragged over pad 11
                        const auto over = kit->padArea (10).getCentre().roundToInt();
                        const juce::StringArray dragged (juce::String (sv::pathToUtf8 (model->absolutePath (other))));
                        kit->fileDragEnter (dragged, over.x, over.y);
                        snap ("export-03-kit-drop.png");
                        kit->fileDragExit (dragged);
                    }
                    kit->filesDropped (juce::StringArray (juce::String (sv::pathToUtf8 (out / "settings.xml"))), at.x, at.y);
                    check (kit->spec().pads[9].layers.size() == 1 && kit->statusLine().contains ("not in a library"),
                           "a file outside every library is refused, and the kit builder says so");
                    kit->removeLayer();   // the drop selected pad 10: the kit exported below stays as it was
                    check (kit->spec().pads[9].layers.empty(), "Remove layer takes the dropped sample off pad 10 again");
                    check (hashLibraries() == before, "kit pads: every file of the library is unchanged after the drops (rule 1)");
                    kit->selectPad (0);   // back to pad 1 for the round robin below
                }
                kit->setFormat (ex::ProgramFormat::mpcXpm);
                kit->makeRoundRobin();
                step = 8;
                return;
            }
            case 8:
            {
                if (waiting (! kit->planning() && kit->prepared() != nullptr, 300, "the kit was planned as an MPC program")) return;
                const auto* p = kit->prepared();
                const bool refused = p->kit && std::any_of (p->kit->issues.begin(), p->kit->issues.end(), [] (const ex::KitIssue& i)
                                                            { return i.code == "program-refused" && i.severity == ex::KitIssue::Severity::error; });
                check (refused && ! p->canExport(), "an MPC program refuses a round robin (the cycle mode is not known from public sources): an error, never a silent change");
                snap ("export-03-kit-builder-mpc-refused.png");
                kit->splitVelocityEvenly();
                step = 9;
                return;
            }
            case 9:
            {
                if (waiting (! kit->planning() && kit->prepared() != nullptr && kit->prepared()->canExport(), 300, "the MPC kit was planned with velocity layers")) return;
                auto scope = ex::ExportScope {};
                scope.kind = ex::ExportScope::Kind::kit;
                scope.kit = kit->spec();
                scope.kit.pads.erase (std::remove_if (scope.kit.pads.begin(), scope.kit.pads.end(), [] (const ex::KitPad& pad) { return pad.layers.empty(); }), scope.kit.pads.end());
                scope.label = scope.kit.name;
                kit->close();
                sheet = window->showExport (scope);
                sheet->setDestination (destination);
                step = 10;
                return;
            }
            case 10:
            {
                if (waiting (! sheet->planning() && sheet->prepared() != nullptr, 300, "the kit export was planned")) return;
                check (sheet->prepared()->canExport() && hasIssue (*sheet->prepared(), ex::unverifiedIssueCode),
                       "the MPC kit can be exported, marked hardware compatibility unverified");
                sheet->pressExport();
                step = 11;
                return;
            }
            case 11:
            {
                if (waiting (sheet->page() == ExportSheet::Page::report, 900, "the kit export finished")) return;
                const auto& o = sheet->outcome();
                check (o && o->report.state == ex::JobState::completed && o->verify.passed(),
                       "the kit was exported and read back (" + (o ? o->verify.summary() : std::string ("no outcome")) + ")");
                if (o)
                {
                    const auto xpm = fileBytes (o->report.target / "Self-Test Kit.xpm");
                    check (xpm.find ("<Program type=\"Drum\">") != std::string::npos && xpm.find ("<VelStart>64</VelStart>") != std::string::npos,
                           "the kit's MPC drum program holds pad 1's two velocity layers");
                }
                sheet->close();
                // right-click > Export... on a pack project in the sidebar opens the export sheet for it
                {
                    auto store = sv::virt::makeDatabaseStore (model->database(), model->vocabulary());
                    std::function<std::optional<ex::NodeId> (std::optional<ex::NodeId>)> find = [&] (std::optional<ex::NodeId> parent) -> std::optional<ex::NodeId>
                    {
                        auto kids = store->children (parent);
                        if (! kids) return std::nullopt;
                        for (const auto& id : *kids)
                        {
                            if (auto i = store->info (id); i && i->kind == ex::NodeKind::packProject) return id;
                            if (auto deeper = find (id)) return deeper;
                        }
                        return std::nullopt;
                    };
                    packNode = find (std::nullopt);
                }
                if (! packNode) { check (false, "the showcase library has a pack project"); finish(); return; }
                if (auto* menu = NodeRows { window->mainContent(), *model }.showNodeMenu (packNode->value))
                {
                    menu->setHighlighted (juce::String::fromUTF8 ("Export\xE2\x80\xA6"));
                    snap ("export-08-sidebar-export.png");
                    menu->keyPressed (juce::KeyPress (juce::KeyPress::returnKey));
                }
                step = 13;
                return;
            }
            case 13:
            {
                ExportSheet* opened = nullptr;
                for (auto* c : window->mainContent().getChildren()) if (auto* e = dynamic_cast<ExportSheet*> (c); e && e->isVisible()) opened = e;
                if (waiting (opened != nullptr && ! opened->planning() && opened->prepared() != nullptr, 300,
                             "right-click > Export... on a pack project in the sidebar opened an export sheet, planned")) return;
                check (true, "right-click > Export... on a pack project in the sidebar opens the export sheet");
                check (opened->prepared()->sourceNodeId == packNode->value && ! opened->prepared()->packProjectUuid.empty(),
                       "the sheet exports that pack project (and keeps its previews for it)");
                opened->close();
                // A failed export is shown as failed (D-52): the destination folder is removed after planning.
                {
                    goneDestination = out / "removed-destination";
                    fs::create_directories (goneDestination);
                    ex::ExportScope scope;
                    scope.items = { { ex::ItemRef::Kind::sample, amen } };
                    scope.label = "Failing Pack";
                    sheet = window->showExport (scope);
                    sheet->setDestination (goneDestination);
                }
                step = 14;
                return;
            }
            case 14:
            {
                if (waiting (! sheet->planning() && sheet->prepared() != nullptr && sheet->prepared()->canExport(), 300, "the export that will fail was planned")) return;
                std::error_code ec;
                fs::remove_all (goneDestination, ec);            // the self-test's own folder, outside every library
                sheet->pressExport();
                step = 15;
                return;
            }
            case 15:
            {
                if (waiting (sheet->page() == ExportSheet::Page::report, 300, "the failed export reached its report")) return;
                const auto& o = sheet->outcome();
                check (o.has_value() && o->report.state == ex::JobState::failed && ! o->report.destinationError.code.empty(),
                       "an export whose destination is gone is reported as failed, with its reason"
                       + (o ? std::string (": ") + ex::jobStateName (o->report.state) + ", " + o->report.destinationError.code : std::string (": no outcome")));
                check (sheet->reportHeadline().startsWith ("Export ended") && sheet->reportStateWord() == "Failed",
                       "the sheet says so: \"" + sheet->reportHeadline().toStdString() + "\", state \"" + sheet->reportStateWord().toStdString() + "\"");
                check (hashLibraries() == before, "the failed export left every file of the library unchanged (rule 1)");
                check (! fs::exists (goneDestination) && o.has_value() && (o->report.target.empty() || ! fs::exists (o->report.target)), "and no pack was written");
                check (model->database().scalarText ("SELECT state FROM export_jobs ORDER BY id DESC LIMIT 1") == "failed", "the job is recorded as failed in the library");
                snap ("export-09-failed-report.png");
                sheet->close();
                step = 16;
                return;
            }
            case 16:                                             // D-59: a pack that ends with errors, longer than the report's list
            {
                manyFiles = out / "many-files";                  // the self-test's own library: one of its files goes away below
                fs::remove_all (manyFiles);
                fs::create_directories (manyFiles);
                for (int i = 1; i <= manyCount; ++i)
                {
                    const juce::File file (juce::String::fromUTF8 (sv::pathToUtf8 (manyFiles / ("Tone " + std::to_string (100 + i) + ".wav")).c_str()));
                    juce::MemoryOutputStream m;
                    const int frames = 4410;
                    m.write ("RIFF", 4); m.writeInt (36 + frames * 2); m.write ("WAVEfmt ", 8); m.writeInt (16); m.writeShort (1); m.writeShort (1);
                    m.writeInt (44100); m.writeInt (88200); m.writeShort (2); m.writeShort (16); m.write ("data", 4); m.writeInt (frames * 2);
                    for (int k = 0; k < frames; ++k) m.writeShort ((short) std::lround (12000 * std::sin (2 * 3.141592653589793 * (110 + 7 * i) * k / 44100)));
                    file.replaceWithData (m.getData(), m.getDataSize());
                }
                // The same through AppModel::addLibraries: two folders, one inside the other, and a file; then a second
                // drop while the first one's scan runs, which must be scanned too.
                using Outcome = sv::library::FolderOutcome;
                const auto later = out / "later-files";
                fs::remove_all (later);
                fs::create_directories (later);
                fs::create_directories (manyFiles / "Inside");
                fs::copy_file (manyFiles / "Tone 101.wav", later / "Later.wav");
                const auto first = model->addLibraries ({ manyFiles / "Inside", manyFiles, manyFiles / "Tone 101.wav" });
                const bool scanning = model->scanRunning();
                const auto second = model->addLibraries ({ later, manyFiles });
                check (first.size() == 3 && first[0].outcome == Outcome::insideLibrary && first[1].outcome == Outcome::added && first[2].outcome == Outcome::refused
                           && second.size() == 2 && second[0].outcome == Outcome::added && second[1].outcome == Outcome::alreadyThere,
                       "several folders added at once: each has its result, a second drop too (a scan was running: " + std::string (scanning ? "yes" : "no") + ")");
                manyLibrary = first.size() == 3 ? first[1].libraryId : 0;
                laterLibrary = second.empty() ? 0 : second[0].libraryId;
                step = 17;
                return;
            }
            case 17:
            {
                const auto analysed = model->database().scalarInt ("SELECT count(*) FROM sample_files WHERE status = 'analysed' AND library_id IN (" + std::to_string (manyLibrary) + ", " + std::to_string (laterLibrary) + ")");
                if (waiting (analysed == manyCount + 1 && ! model->scanRunning(), 600, "the folders of both drops were scanned")) return;
                check (true, "the folders of both drops were scanned (" + std::to_string (analysed) + " files)");
                ex::ExportScope scope;
                scope.kind = ex::ExportScope::Kind::libraryFolder;
                scope.libraryId = manyLibrary;
                scope.label = "Pack With Errors";
                sheet = window->showExport (scope);
                sheet->setDestination (destination);
                step = 18;
                return;
            }
            case 18:
            {
                if (waiting (! sheet->planning() && sheet->prepared() != nullptr && sheet->prepared()->canExport(), 300, "the pack that will end with errors was planned")) return;
                std::error_code ec;
                fs::remove (manyFiles / ("Tone " + std::to_string (100 + manyCount) + ".wav"), ec);   // the last file of the list
                sheet->pressExport();
                step = 19;
                return;
            }
            case 19:
            {
                if (waiting (sheet->page() == ExportSheet::Page::report, 300, "the export with errors reached its report")) return;
                const auto& o = sheet->outcome();
                check (o && o->report.state == ex::JobState::failed && o->report.count (ex::ItemState::done) == 0 && o->report.count (ex::ItemState::failed) == 1 && ! fs::exists (o->report.target),
                       "a file that is gone when Export is pressed: the export stops, names it and writes no pack (D-63)");
                snap ("export-10-report-with-errors.png");
                const auto& rows = sheet->reportRowsPainted();
                check (rows.size() > 0 && rows[0] == "Tone " + juce::String (100 + manyCount),
                       "the file that failed is the first row of the report's list (first: \"" + (rows.isEmpty() ? std::string ("none") : rows[0].toStdString()) + "\", "
                       + std::to_string (rows.size()) + " rows shown)");
                check (! sheet->readBackWord().contains ("every check passed"), "the report does not say that every check passed: \"" + sheet->readBackWord().toStdString() + "\"");
                sheet->close();
                // Add Library while a scan runs: the new library must be scanned too, without anything else asked.
                const auto third = out / "third-files";
                fs::remove_all (third);
                fs::create_directories (third);
                fs::copy_file (manyFiles / "Tone 102.wav", third / "Third.wav");
                model->rescan (true, manyLibrary, "self-test");
                scanWasRunning = model->scanRunning();
                thirdLibrary = model->addLibrary (third);
                step = 40;
                return;
            }
            case 40:
            {
                const auto got = model->database().scalarInt ("SELECT count(*) FROM sample_files WHERE status = 'analysed' AND library_id = " + std::to_string (thirdLibrary));
                if ((got != 1 || model->scanRunning()) && ++waits < 100) return;
                waits = 0;
                check (scanWasRunning && got == 1, "Add Library while a scan runs: the new library is scanned after it (a scan was running: " + std::string (scanWasRunning ? "yes" : "no") + ", files " + std::to_string (got) + ")");
                // More refusals than the page holds: 30 samples for one cause, 14 for causes of their own.
                auto& db = model->database();
                auto st = db.prepare ("SELECT uuid, lower(hex(audio_hash)), sample_rate, channels, frames FROM sample_files WHERE id = ?1");
                st.bind (1, amen);
                if (! st.step()) { fail ("the break has no row"); return; }
                const auto plain = sv::recipe::makeNeutral ({ st.text (0), sv::contracts::hashText (st.text (1)), st.int64 (2), st.int64 (3), st.int64 (4) });
                ex::ExportScope scope;
                for (int i = 0; i < 44; ++i)
                {
                    auto r = plain;
                    r.pitch.transposeSemitones = i < 30 ? 3 : 12;
                    if (i < 30) r.pitch.mode = sv::recipe::PitchMode::shift;
                    else r.envelope.fadeOut.frames = plain.source.frames - i * 600;   // longer than the sound an octave up; each its own length
                    if (auto v = sv::editor::RecipeStore (db).create (amen, "Refused " + std::to_string (100 + i), r)) scope.items.push_back ({ ex::ItemRef::Kind::virtualSample, v->id });
                }
                scope.label = "Refused Pack";
                sheet = window->showExport (scope);
                sheet->setDestination (destination);
                step = 41;
                return;
            }
            case 41:
            {
                if (waiting (! sheet->planning() && sheet->prepared() != nullptr, 300, "the pack of refused samples was planned")) return;
                sheet->showPage (ExportSheet::Page::refusals);
                snap ("export-11-refusals.png");
                const auto n = sheet->prepared()->blockers.size();
                check (n == 44, "44 samples that cannot be rendered are refused, each by name (" + std::to_string (n) + ")");
                check (sheet->refusalsAccountedFor() == n, "the page accounts for every one of them (" + std::to_string (sheet->refusalsAccountedFor()) + " of " + std::to_string (n) + ")");
                check (sheet->refusedFilesShown() == n, "and its summary counts them: refused by these checks " + std::to_string (sheet->refusedFilesShown()));
                sheet->close();
                ex::ExportScope scope;
                auto st = model->database().prepare ("SELECT id FROM sample_files WHERE library_id = ?1 AND status = 'analysed' ORDER BY rel_path");
                st.bind (1, manyLibrary);
                while (st.step()) scope.items.push_back ({ ex::ItemRef::Kind::sample, st.int64 (0) });
                scope.label = "Pack With Many Errors";
                sheet = window->showExport (scope);
                sheet->setDestination (destination);
                step = 42;
                return;
            }
            case 42:
            {
                if (waiting (! sheet->planning() && sheet->prepared() != nullptr && sheet->prepared()->canExport(), 300, "the pack that will end with many errors was planned")) return;
                std::error_code ec;
                for (int i = 1; i <= 30; ++i) fs::remove (manyFiles / ("Tone " + std::to_string (100 + i) + ".wav"), ec);
                sheet->pressExport();
                step = 43;
                return;
            }
            case 43:
            {
                if (waiting (sheet->page() == ExportSheet::Page::report, 300, "the export with many errors reached its report")) return;
                const auto& o = sheet->outcome();
                check (o && o->report.state == ex::JobState::failed && o->report.count (ex::ItemState::failed) == 30 && ! fs::exists (o->report.target), "30 files that are gone are each reported, and no pack is written (D-63)");
                snap ("export-12-report-with-many-errors.png");
                const auto& rows = sheet->reportRowsPainted();
                const auto last = rows.isEmpty() ? juce::String() : rows[rows.size() - 1];
                check (last.startsWith ("and ") && last.endsWith (" more files not written") && last.substring (4).getIntValue() + rows.size() - 1 == 30,
                       "the list names " + std::to_string (rows.size() - 1) + " of them and its last line gives the rest: \"" + last.toStdString() + "\"");
                sheet->close();
                window->mainContent().selectTab (2);
                step = 12;
                return;
            }
            case 12:
            {
                PackBuilderPanel* panel = nullptr;
                for (auto* c : window->mainContent().getChildren()) if (auto* p = dynamic_cast<PackBuilderPanel*> (c)) panel = p;
                check (panel != nullptr && panel->isVisible(), "the Pack builder tab shows the export panel (no placeholder message)");
                snap ("export-07-pack-builder-tab.png");
                window->mainContent().selectTab (0);
                finish();
                return;
            }
            default: return;
        }
    }

    std::function<void (int)> done;
    fs::path out, destination, amenFile;
    std::unique_ptr<AppModel> model;
    std::unique_ptr<Settings> settings;
    std::unique_ptr<MainWindow> window;
    std::vector<fs::path> roots;
    std::map<std::string, std::string> before;
    std::int64_t amen = 0, virtualId = 0;
    ExportSheet* sheet = nullptr;
    KitBuilderSheet* kit = nullptr;
    std::optional<sv::exp::NodeId> packNode;
    fs::path goneDestination, manyFiles;
    std::int64_t manyLibrary = 0, laterLibrary = 0, thirdLibrary = 0;
    bool scanWasRunning = false;
    static constexpr int manyCount = 40;
    int step = 0, waits = 0, checks = 0, failures = 0;
};

// ---- D-57: selection, opening the editor, making groups, the pack builder ---------------------------------------
/** The owner's reports SV-BETA-022, 014, 001 and 011 on the real main window, driven with the mouse and key events a person
    makes. The library is the one given (a showcase copy); its organisation is emptied first, as a library that has never
    had a group (the owner's) is.
    SonicVault --selection-selftest OUTDIR --db FILE --peaks FILE */
class SelectionSelfTest final : private juce::Timer
{
public:
    SelectionSelfTest (const juce::StringArray& args, std::function<void (int)> finishWith) : done (std::move (finishWith))
    {
        out = fs::absolute (sv::utf8ToPath (argValue (args, "--selection-selftest").toStdString()));
        fs::create_directories (out);
        AppModel::Options o;
        o.database = argValue (args, "--db").toStdString();
        o.peaks = argValue (args, "--peaks").toStdString();
        o.audio = false;
        o.simulatedAudio = true;
        o.watchFolders = false;
        o.autoUpdate = false;
        model = std::make_unique<AppModel> (o);
        model->setOrganisationSidebar (true);
        settings = std::make_unique<Settings> (out / "settings.xml");
        for (const auto& l : model->libraries()) roots.push_back (l.root);
        before = hashLibraries();
        auto& org = model->organisation();
        if (auto top = org.children (std::nullopt)) for (auto n : *top) (void) org.remove (n);
        model->rebuildTree();
        measureBatch = args.contains ("--measure-batch");
        // The lists are clicked while an editor is open, as it was then: the editor in a window of its own (the choice "Separate
        // window"); every assertion is as before D-61. The editor inside the main window has a test of its own (--save-add-selftest).
        settings->setEditorInWindow (true);
        window = std::make_unique<MainWindow> ("SONIC-VAULT", *model, *settings);
        startTimer (100);
    }
    ~SelectionSelfTest() override { stopTimer(); window.reset(); settings.reset(); model.reset(); }

private:
    std::map<std::string, std::string> hashLibraries()
    {
        std::map<std::string, std::string> h;
        for (const auto& root : roots)
        {
            std::error_code ec;
            for (auto it = fs::recursive_directory_iterator (root, ec); ! ec && it != fs::recursive_directory_iterator(); it.increment (ec))
            {
                if (! it->is_regular_file()) continue;
                std::ifstream f (it->path(), std::ios::binary);
                h[sv::pathToUtf8 (it->path())] = sv::sha256Hex (std::string ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>()));
            }
        }
        return h;
    }
    void check (bool ok, const std::string& what)
    {
        std::fprintf (stdout, "%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
        std::fflush (stdout);
        ++checks;
        if (! ok) ++failures;
    }
    /** After a key that plays: true once the engine started something since `startedBefore` (or after 10 s without), one tick
        later, so that the block that started it is complete and names it. */
    bool keyStarted()
    {
        if (startSeen) { startSeen = false; return true; }
        if (model->clipsStarted() == startedBefore && ++waits < 100) return false;
        waits = 0;
        startSeen = true;
        return false;
    }
    /** "1 sound, NAME": how many the engine started since `startedBefore`, and which was the last. */
    std::string whatStarted()
    {
        const auto n = model->clipsStarted() - startedBefore;
        return n == 0 ? std::string ("nothing") : std::to_string (n) + (n == 1 ? " sound, " : " sounds, the last ") + nameOf (model->playingClipId());
    }
    void snap (const std::string& name)
    {
        auto& c = window->mainContent();
        const auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
        juce::File file (juce::String ((out / name).string()));
        file.deleteFile();
        juce::FileOutputStream f (file);
        std::fprintf (stdout, "%s %s\n", f.openedOk() && juce::PNGImageFormat().writeImageToStream (img, f) ? "rendered" : "COULD NOT RENDER", name.c_str());
    }
    /** A mouse event at the middle of row `i` of the browser (or at `at`). */
    juce::MouseEvent mouse (juce::Component& c, juce::Point<float> at, juce::ModifierKeys mods, int clicks = 1, std::optional<juce::Point<float>> down = {})
    {
        const auto now = juce::Time::getCurrentTime();
        return { juce::Desktop::getInstance().getMainMouseSource(), at, mods, juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation,
                 juce::MouseInputSource::defaultRotation, juce::MouseInputSource::defaultTiltX, juce::MouseInputSource::defaultTiltY, &c, &c, now, down.value_or (at), now, clicks, down.has_value() };
    }
    static juce::ModifierKeys left (int extra = 0) { return { juce::ModifierKeys::leftButtonModifier | extra }; }
    Browser& browser() { return window->mainContent().browser(); }
    juce::Point<float> rowPoint (int i) { return browser().boundsOfRow (i).getCentre(); }
    /** A click as the window delivers it: press, release and, for the second of a double-click, the double-click. */
    void click (int row, int extra = 0, int clicks = 1)
    {
        juce::Component& b = browser();
        const auto at = rowPoint (row);
        for (int n = 1; n <= clicks; ++n)
        {
            b.mouseDown (mouse (b, at, left (extra), n));
            if (n == 2) b.mouseDoubleClick (mouse (b, at, left (extra), n));
            b.mouseUp (mouse (b, at, left (extra), n));
        }
    }
    int rowOf (std::int64_t id)
    {
        for (int i = 0; i < (int) model->resultCount(); ++i) if (const auto* r = model->row (i); r && r->id == id) return i;
        return -1;
    }
    std::string nameOf (std::int64_t id) { return model->database().scalarText ("SELECT filename FROM sample_files WHERE id = " + std::to_string (id)); }

    static constexpr int cmd = juce::ModifierKeys::commandModifier, shift = juce::ModifierKeys::shiftModifier;
    std::set<std::int64_t> chosenIds() { const auto v = model->selectedSampleIds(); return { v.begin(), v.end() }; }
    std::string names (const std::vector<std::int64_t>& ids) { std::string t; for (auto id : ids) t += (t.empty() ? "" : ", ") + nameOf (id); return t; }
    /** Every sample's rating, category and tags as stored: what an edit changed, and what it did not. */
    std::map<std::int64_t, std::string> metadata()
    {
        std::map<std::int64_t, std::string> m;
        auto st = model->database().prepare ("SELECT s.id, COALESCE(u.rating, 0) || '|' || COALESCE(u.favourite, 0) || '|' || COALESCE((SELECT t.slug FROM sample_labels l JOIN taxonomy t ON t.id = l.taxon_id"
                                             " WHERE l.sample_id = s.id AND l.is_primary = 1 AND l.state = 'active'), '') FROM sample_files s LEFT JOIN sample_user u ON u.sample_id = s.id");
        while (st.step())
        {
            const auto id = st.int64 (0);
            m[id] = st.text (1);
            for (const auto& t : model->tagsOf ({ id })) m[id] += "|" + t;
        }
        return m;
    }
    std::set<std::int64_t> changedSince (const std::map<std::int64_t, std::string>& was)
    {
        std::set<std::int64_t> out;
        for (const auto& [id, text] : metadata()) if (was.at (id) != text) out.insert (id);
        return out;
    }
    /** Chooses `item` (or, when that text is not there, `other`) in the submenu `sub` of a menu, as a click on it does. */
    void chooseInMenu (const juce::PopupMenu& menu, const juce::String& item, const juce::String& sub, const juce::String& other)
    {
        for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
            if (it.getItem().text == sub && it.getItem().subMenu != nullptr)
            {
                std::function<void()> last;
                for (juce::PopupMenu::MenuItemIterator k (*it.getItem().subMenu); k.next();)
                    if (k.getItem().text == other || (! last && k.getItem().text == item)) last = k.getItem().action;
                if (last) last();
                return;
            }
    }
    /** A rating none of the picked samples has, so an edit to it changes each of them. */
    int unusedRating()
    {
        std::set<std::int64_t> used;
        for (auto id : picked) used.insert (model->database().scalarInt ("SELECT COALESCE((SELECT rating FROM sample_user WHERE sample_id = " + std::to_string (id) + "), 0)"));
        for (int k = 5; k >= 1; --k) if (used.count (k) == 0) return k;
        return 0;
    }
    PackBuilderPanel* packPanel()
    {
        for (auto* c : window->mainContent().getChildren()) if (auto* p = dynamic_cast<PackBuilderPanel*> (c)) return p;
        return nullptr;
    }
    void showAll() { model->setSource (Source()); model->setQueryText ({}); browser().updateFromModel(); }

    void timerCallback() override
    {
        auto& main = window->mainContent();
        auto& org = model->organisation();
        switch (step)
        {
            case 40:
            {
                // The first launch: nothing is selected yet, and the first sample is shown (its row outlined). Command-E opens
                // the sample shown, as in the build the owner tested; the Pack builder has nothing of its own accord.
                if (model->countsBusy() && ++waits < 100) return;
                waits = 0;
                shownId = model->selectedId().value_or (0);
                check (model->resultCount() > 0 && model->selection().empty() && shownId == model->row (0)->id && ! window->exportScope (true),
                       "at the first launch nothing is selected, the inspector shows the first sample, and there is no selection to export");
                main.keyPressed (juce::KeyPress ('e', juce::ModifierKeys::commandModifier, 0));
                step = 41;
                return;
            }
            case 41:
                if (window->openEditors().empty() && ++waits < 100) return;
                waits = 0;
                check (window->openEditors().size() == 1 && window->openEditors().back()->sampleId() == shownId && model->selection().empty(),
                       "at the first launch, with nothing selected, Command-E opens the sample shown (" + nameOf (shownId) + ")");
                editorsBefore = (int) window->openEditors().size();
                step = 0;
                return;
            case 0:
            {
                // SV-BETA-011, the owner's case: a sample that is not the first of All Samples is selected, then the Pack
                // builder tab is opened. What it would export is that sample.
                showAll();
                const int last = (int) model->resultCount() - 1;
                if (last < 8) { check (false, "the library has at least 9 samples"); finish(); return; }
                const auto first = model->row (0)->id;
                click (last);
                const auto chosen = model->row (last)->id;
                main.selectTab (2);
                const auto scope = window->exportScope (true);
                const auto shown = scope && scope->items.size() == 1 ? scope->items[0].id : 0;
                check (last > 0 && chosen != first && shown == chosen,
                       "SV-BETA-011: with \"" + nameOf (chosen) + "\" selected, the Pack builder would export \"" + (shown ? nameOf (shown) : std::string ("nothing"))
                       + "\" (the first sample of All Samples is \"" + nameOf (first) + "\")");
                main.selectTab (0);
                check (model->selectedId() == chosen && model->isSelected (model->selectedIndex()), "SV-BETA-011: back in Browse, the same sample is still selected");
                ++step;
                return;
            }
            case 1:
            {
                // SV-BETA-022: the same clicks in every view.
                bool every = true;
                std::string where;
                const auto viewBefore = model->currentView();
                for (int v = 0; v < 5; ++v)
                {
                    model->setView ((View) v);
                    browser().updateFromModel();
                    auto idAt = [&] (int i) { return model->row (i)->id; };
                    using Ids = std::set<std::int64_t>;
                    click (1);
                    bool ok = chosenIds() == Ids { idAt (1) } && model->selectedIndex() == 1;
                    click (3, cmd);
                    ok = ok && chosenIds() == Ids { idAt (1), idAt (3) } && model->selectedIndex() == 3;
                    click (6, shift);                                                        // from the last row clicked without Shift
                    ok = ok && chosenIds() == Ids { idAt (3), idAt (4), idAt (5), idAt (6) };
                    click (2, shift);                                                        // the range again, from the same row
                    ok = ok && chosenIds() == Ids { idAt (2), idAt (3) };
                    click (3, cmd);
                    ok = ok && chosenIds() == Ids { idAt (2) } && model->selectedIndex() == 2;   // the inspector shows a row still chosen
                    click (5, cmd);
                    ok = ok && browser().selectionText() == "2 selected";
                    if (v == 0) snap ("selection-list.png");
                    if (v == 3) snap ("selection-grid.png");
                    click (4);
                    ok = ok && chosenIds() == Ids { idAt (4) } && browser().selectionText().isEmpty();
                    if (! ok) where += " " + std::to_string (v);
                    every = every && ok;
                }
                model->setView (viewBefore);
                browser().updateFromModel();
                check (every, "SV-BETA-022: click selects one, Command-click toggles, Shift-click selects a range, in all five views" + (where.empty() ? std::string() : " [FAILED in view" + where + "]"));
                // Command-A, Escape, Shift-arrow
                const bool all = browser().keyPressed (juce::KeyPress ('a', juce::ModifierKeys::commandModifier, 0))
                                 && (std::int64_t) model->selection().size() == model->resultCount() && browser().selectionText() == juce::String (model->resultCount()) + " selected";
                const bool none = browser().keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)) && model->selection().empty() && model->selectedIndex() == -1 && ! window->exportScope (true);
                click (2);
                browser().keyPressed (juce::KeyPress (juce::KeyPress::downKey, juce::ModifierKeys::shiftModifier, 0));
                const bool arrows = model->selectedIndex() > 2 && chosenIds().count (model->row (2)->id) == 1 && (int) model->selection().size() == model->selectedIndex() - 1;
                check (all && none && arrows, "SV-BETA-022: Command-A selects all " + std::to_string (model->resultCount()) + " results, Escape clears (nothing is left to export), Shift-arrow extends");
                main.sidebarView().grabKeyboardFocus();
                if (main.sidebarView().hasKeyboardFocus (true))
                {
                    const auto was = chosenIds();
                    const bool ignored = ! main.keyPressed (juce::KeyPress ('a', juce::ModifierKeys::commandModifier, 0)) && ! main.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
                    check (ignored && chosenIds() == was, "SV-BETA-022: with the keyboard in the sidebar, Command-A and Escape leave the browser's selection alone");
                }
                if (main.groupsArea())                                       // D-61: and in Groups
                {
                    main.groupsPanel()->grabKeyboardFocus();
                    if (main.groupsPanel()->hasKeyboardFocus (true))
                    {
                        const auto was = chosenIds();
                        const bool ignored = ! main.keyPressed (juce::KeyPress ('a', juce::ModifierKeys::commandModifier, 0)) && ! main.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
                        check (ignored && chosenIds() == was, "SV-BETA-022: with the keyboard in Groups, Command-A and Escape leave the browser's selection alone");
                    }
                }
                // A press on one of several chosen rows: a drag offers them all; a plain click chooses that row alone.
                click (1); click (4, cmd); click (7, cmd);
                const std::vector<std::int64_t> three { model->row (1)->id, model->row (4)->id, model->row (7)->id };
                juce::StringArray expected;
                for (auto id : three) expected.add (juce::String::fromUTF8 (sv::pathToUtf8 (model->samplePath (id).path).c_str()));
                juce::Component& b = browser();
                b.mouseDown (mouse (b, rowPoint (4), left()));
                const bool kept = model->selection().size() == 3 && browser().filesToDrag (4) == expected && browser().filesToDrag (2).size() == 1;
                b.mouseUp (mouse (b, rowPoint (4), left()));
                const bool single = chosenIds() == std::set<std::int64_t> { three[1] };
                check (kept && single, "SV-BETA-022: a drag from a selected row offers the 3 selected files, from any other row that row's file; a click without a drag selects that row alone");
                ++step;
                return;
            }
            case 2:
            {
                // Selection by identity: three samples, then the list changes under them.
                click (2); click (5, cmd); click (8, cmd);
                picked = { model->row (2)->id, model->row (5)->id, model->row (8)->id };
                others.clear();
                for (int i : { 10, 9, 7, 6 }) if (i < (int) model->resultCount()) others.push_back (model->row (i)->id);
                const auto stem = nameOf (picked[1]).substr (0, nameOf (picked[1]).find ('.'));
                model->setQueryText (juce::String::fromUTF8 (stem.c_str()));         // a search that lists few of them
                ++step;
                return;
            }
            case 3:
            {
                if (model->countsBusy() && ++waits < 100) return;
                waits = 0;
                std::int64_t listed = 0;
                for (int i = 0; i < (int) model->resultCount(); ++i) if (std::find (picked.begin(), picked.end(), model->row (i)->id) != picked.end()) ++listed;
                const bool same = model->selectedSampleIds() == picked;
                const bool told = model->selectionNotShown() == 3 - listed && listed < 3
                                  && browser().selectionText() == (listed == 0 ? juce::String ("3 selected, not in this list") : "3 selected, " + juce::String (3 - listed) + " not in this list");
                snap ("selection-search.png");
                check (same && told, "SV-BETA-022: a search that lists " + std::to_string (listed) + " of the 3 selected samples keeps all 3 selected and says so: \"" + browser().selectionText().toStdString() + "\"");
                const auto scope = window->exportScope (true);
                check (scope && scope->items.size() == 3, "SV-BETA-022: an export during that search is still of the 3 selected samples");
                // An edit that reaches samples the list hides says how many it changes, and waits for the answer.
                sortedBefore = metadata();
                chooseInMenu (browser().selectionMenu(), "No rating", "Rating", juce::String::repeatedString (juce::String::fromUTF8 ("\xE2\x98\x85"), unusedRating()));
                hiddenListed = listed;
                step = 30;
                return;
            }
            case 30:
            {
                auto* modal = juce::ModalComponentManager::getInstance()->getModalComponent (0);
                if (modal == nullptr && ++waits < 50) return;
                waits = 0;
                const auto warning = browser().hiddenEditWarning (3);
                check (modal != nullptr && changedSince (sortedBefore).empty() && warning.contains ("changes 3 samples") && warning.contains (juce::String (3 - hiddenListed)),
                       "SV-BETA-022: a rating that also reaches samples the search hides asks first: \"" + warning.toStdString() + "\"; nothing is changed yet");
                if (modal != nullptr) modal->exitModalState (1);
                step = 31;
                return;
            }
            case 31:
            {
                if (changedSince (sortedBefore).size() != 3 && ++waits < 50) return;
                waits = 0;
                const auto changed = changedSince (sortedBefore);
                check (changed == std::set<std::int64_t> (picked.begin(), picked.end()), "SV-BETA-022: agreed to, it changes exactly those 3");
                model->undo();
                check (changedSince (sortedBefore).empty() && model->selectedSampleIds() == picked, "SV-BETA-022: Undo takes it back; the 3 are still selected");
                // A search that lists none of the 3: its first result is shown (outlined), not selected.
                shownId = 0;
                for (const auto candidate : others)
                {
                    const auto n = nameOf (candidate);
                    model->setQueryText (juce::String::fromUTF8 (n.substr (0, n.find ('.')).c_str()));
                    bool none = model->resultCount() > 0;
                    for (int i = 0; i < (int) model->resultCount(); ++i) if (model->isSelected (i)) none = false;
                    if (none) { shownId = model->row (0)->id; break; }
                }
                model->stop();
                step = 33;
                return;
            }
            case 33:
            {
                // What the keys do there: they act on the sample the inspector shows, never on a hidden selected one.
                if ((model->countsBusy() || model->playing()) && ++waits < 100) return;
                waits = 0;
                check (shownId != 0 && model->selectedId() == shownId && ! model->isSelected (model->selectedIndex()) && model->selectedSampleIds() == picked
                           && browser().selectionText() == "3 selected, not in this list",
                       "a search that hides all 3 selected samples shows its first result (" + nameOf (shownId) + "), outlined and not selected");
                startedBefore = model->clipsStarted();
                browser().keyPressed (juce::KeyPress (juce::KeyPress::spaceKey));
                step = 34;
                return;
            }
            case 34:
                // Judged by what the engine started, not by playing(): a clip of 0.1 s starts and ends between two ticks.
                if (! keyStarted()) return;
                spaceStarted = whatStarted();
                model->stop();
                step = 35;
                return;
            case 35:
                if (model->playing() && ++waits < 100) return;
                waits = 0;
                startedBefore = model->clipsStarted();
                browser().keyPressed (juce::KeyPress (juce::KeyPress::returnKey));
                step = 36;
                return;
            case 36:
            {
                if (! keyStarted()) return;
                const auto returnStarted = whatStarted(), wanted = "1 sound, " + nameOf (shownId);
                model->stop();
                check (spaceStarted == wanted && returnStarted == wanted, "in that state Space and Return play the sample shown, not a hidden selected one (Space started "
                       + spaceStarted + "; Return started " + returnStarted + ")");
                const auto was = metadata();
                browser().keyPressed (juce::KeyPress (juce::KeyPress::deleteKey));
                main.selectTab (2);
                auto* panel = packPanel();
                std::vector<std::int64_t> listed;
                if (panel != nullptr) for (auto& c : panel->chosen()) listed.push_back (c.ref.id);
                main.selectTab (0);
                check (listed == picked && metadata() == was, "in that state the Pack builder lists the 3 selected samples by name, not the one shown; Delete changes nothing");
                main.keyPressed (juce::KeyPress ('e', juce::ModifierKeys::commandModifier, 0));
                step = 37;
                return;
            }
            case 37:
                if ((int) window->openEditors().size() < editorsBefore + 1 && ++waits < 100) return;
                waits = 0;
                check ((int) window->openEditors().size() == editorsBefore + 1 && window->openEditors().back()->sampleId() == shownId, "in that state Command-E opens the sample shown");
                editorsBefore = (int) window->openEditors().size();
                model->setQueryText ({});
                step = 4;
                return;
            case 32:
            {
                // The tabs: whatever is opened and left again, Browse is as it was: the same source, selection and place.
                if (model->countsBusy() && ++waits < 100) return;
                waits = 0;
                Source s;                                                            // a folder of the library, not All Samples
                for (auto& t : model->tree()) if (t.kind == TreeItem::Kind::library) { s.kind = SourceKind::folder; s.libraryId = t.libraryId; s.label = t.label; }
                model->setSource (s);
                model->setView (View::cards);
                browser().updateFromModel();
                click (1); click (3, cmd);
                browser().setScrollPosition (40.0);
                const auto where = browser().scrollPosition();
                const auto items = model->selection().items();
                std::string wrong;
                for (int tab : { 1, 2, 3 })
                {
                    main.selectTab (tab);
                    if (tab == 3) { click (0); click (1, cmd); }                     // Review has a selection of its own
                    main.selectTab (0);
                    if (! (model->source() == s) || ! (model->selection().items() == items) || std::abs (browser().scrollPosition() - where) > 0.5) wrong += " " + std::to_string (tab);
                }
                main.selectTab (3);
                const bool review = model->source().kind == SourceKind::review;
                main.selectTab (2); main.selectTab (0);                              // out of Review through another tab
                if (! review || ! (model->source() == s) || ! (model->selection().items() == items)) wrong += " 3-2-0";
                check (where > 0 && wrong.empty(), "SV-BETA-011, 022: Collections, Pack builder or Review opened and left again: Browse has the same source, the same 2 selected samples and the same scroll position ("
                       + std::to_string ((int) where) + " px)" + (wrong.empty() ? std::string() : " [FAILED for tab" + wrong + "]"));
                showAll();
                model->setView (View::list);
                browser().updateFromModel();
                step = 7;
                return;
            }
            case 4:
            {
                if (model->countsBusy() && ++waits < 100) return;
                waits = 0;
                check (model->selectedSampleIds() == picked && model->selectedId() == picked.back() && model->selectionNotShown() == 0,
                       "SV-BETA-022: the search cleared, the same 3 are selected and the inspector shows the one clicked last");
                // The list in another order, as after a rename or a scan: every row number now names another sample.
                auto& db = model->database();
                const auto original = metadata();
                const auto rowsBefore = std::vector<int> { rowOf (picked[0]), rowOf (picked[1]), rowOf (picked[2]) };
                db.exec ("UPDATE sample_files SET filename = char(126 - (id % 90)) || filename");
                model->refresh (true);
                juce::ignoreUnused (rowsBefore);
                sortedBefore = original;
                rowsWere = rowsBefore;
                ++step;
                return;
            }
            case 5:
            {
                if (model->countsBusy() && ++waits < 100) return;
                waits = 0;
                const std::vector<int> rowsNow { rowOf (picked[0]), rowOf (picked[1]), rowOf (picked[2]) };
                const bool moved = rowsNow != rowsWere;
                check (moved && model->selectedSampleIds() == picked && model->selectedId() == picked.back(), "SV-BETA-022: the list re-sorted, the selection is the same samples on other rows");
                const bool done1 = model->setRatings (model->selectedSampleIds(), unusedRating());
                const std::set<std::int64_t> want (picked.begin(), picked.end());
                check (done1 && changedSince (sortedBefore) == want, "SV-BETA-022: select, re-sort, rate: exactly the 3 selected samples got the rating (" + names (picked) + "), no other sample changed");
                const auto label = model->undoLabel();
                model->undo();
                const bool back = changedSince (sortedBefore).empty();
                model->redo();
                const bool again = changedSince (sortedBefore) == want;
                model->undo();
                check (back && again && label == "Rating of 3 Samples", "SV-BETA-022: one Undo takes the rating back from all 3 (\"Undo " + label + "\"), Redo gives it again");
                model->database().exec ("UPDATE sample_files SET filename = substr(filename, 2)");
                model->refresh (true);
                ++step;
                return;
            }
            case 6:
            {
                if (model->countsBusy() && ++waits < 100) return;
                waits = 0;
                const std::set<std::int64_t> want (picked.begin(), picked.end());
                std::int64_t taxon = 0;
                for (const auto& t : model->categoryChoices()) if (t.slug.find ("fx") != std::string::npos || taxon == 0) taxon = t.taxonId;
                bool ok = model->addTagTo (model->selectedSampleIds(), "d57 batch") && changedSince (sortedBefore) == want;
                ok = ok && model->tagsOf (picked) == model->tagsOf (picked) && ! model->tagsOf (picked).empty();
                model->undo();
                ok = ok && changedSince (sortedBefore).empty();
                bool cat = model->setPrimaryCategories (model->selectedSampleIds(), taxon);
                for (const auto id : changedSince (sortedBefore)) cat = cat && want.count (id) > 0;
                cat = cat && ! changedSince (sortedBefore).empty();
                model->undo();
                cat = cat && changedSince (sortedBefore).empty();
                bool fav = model->setFavourites (model->selectedSampleIds(), true);
                for (const auto id : changedSince (sortedBefore)) fav = fav && want.count (id) > 0;
                model->undo();
                check (ok && cat && fav && changedSince (sortedBefore).empty(), "SV-BETA-022: a tag, a category and Favourite reach only the 3 selected samples, each one Undo step");
                // the menu of the selection
                std::string items;
                const auto offered = browser().selectionMenu();         // the iterator refers to it
                for (juce::PopupMenu::MenuItemIterator it (offered); it.next();) if (it.getItem().text.isNotEmpty()) items += (items.empty() ? "" : "; ") + it.getItem().text.toStdString();
                check (items.find ("3 selected") != std::string::npos && items.find ("Rating") != std::string::npos && items.find ("Category") != std::string::npos
                           && items.find ("Add to") != std::string::npos && items.find ("Export 3 Samples") != std::string::npos,
                       "SV-BETA-022: a right-click on the selection offers: " + items);
                step = 32;
                return;
            }
            case 7:
            {
                // SV-BETA-001: a library with no groups. The emptied organisation is the owner's state.
                const NodeRows rows { main, *model };
                auto control = [&] { return ! rows.offered().empty(); };
                const bool there = control() && org.children (std::nullopt)->empty();
                snap ("groups-none.png");
                const std::string menu = rows.offered();
                check (there, "SV-BETA-001: the sidebar of a library with no groups has a control that makes one: " + menu);
                using K = sv::virt::NodeKind;
                std::map<K, std::int64_t> made;
                for (auto k : { K::group, K::collection, K::folder, K::songProject, K::packProject }) if (auto id = rows.createAtRoot (k)) made[k] = *id;
                std::string error;
                sv::search::SmartQuery q; q.text = "amen";
                main.browser().grabKeyboardFocus();                                  // ends the name being typed, as a click elsewhere does
                const auto smart = model->createSmartFolder ("Amen", std::nullopt, q, std::nullopt, error);
                const auto inGroup = made.count (K::group) ? model->createNode (made[K::group], K::collection) : std::nullopt;
                check (made.size() == 5 && smart && inGroup && org.children (std::nullopt)->size() == 6 && control(),
                       "SV-BETA-001: a group, a collection, a folder, a song project, a sample pack project and a smart folder made at the top level, and a collection inside the group; the control stays");
                rootCollection = made[K::collection];
                pack = made[K::packProject];
                // Samples dropped from the browser on it, and a slice (a virtual sample) added to it.
                juce::StringArray files;
                for (auto id : picked) files.add (juce::String::fromUTF8 (sv::pathToUtf8 (model->samplePath (id).path).c_str()));
                model->rebuildTree();
                rows.dropFiles (rootCollection, files);
                const auto held = org.items ({ rootCollection });
                bool dropped = held && held->size() == 3;
                if (dropped) for (std::size_t k = 0; k < 3; ++k) dropped = dropped && (*held)[k].ref.id == picked[k];
                auto st = model->database().prepare ("SELECT uuid, lower(hex(audio_hash)), sample_rate, channels, frames FROM sample_files WHERE id = ?1");
                st.bind (1, picked[2]);
                st.step();
                auto recipe = sv::recipe::makeNeutral ({ st.text (0), sv::contracts::hashText (st.text (1)), st.int64 (2), st.int64 (3), st.int64 (4) });
                recipe.region.endFrame = st.int64 (4) / 2;
                st.reset();
                const auto slice = sv::editor::RecipeStore (model->database()).create (picked[2], "Slice 01", recipe);
                const bool sliced = slice && model->organise ("Could not add the slice", [&]() -> sv::Result<void>
                { auto r = org.addItems ({ rootCollection }, { sv::virt::ItemRef { sv::virt::ItemRef::Kind::virtualSample, slice->id } }); if (! r) return r.error(); return {}; });
                check (dropped && sliced && org.items ({ rootCollection })->size() == 4, "SV-BETA-001: 3 samples dropped on the new collection and a slice added to it are in it, in order");
                // Nothing made at the top level stands after a group, where it would look like one of the group's own.
                bool afterGroup = false, clear = true;
                for (const auto id : *org.children (std::nullopt))
                    if (const auto info = org.node (id))
                    {
                        if (info->kind == K::group) afterGroup = true;
                        else if (afterGroup) clear = false;
                    }
                check (clear, "SV-BETA-001: collections, folders and projects made at the top level stand before the groups, not under one");
                snap ("groups-made.png");
                ++step;
                return;
            }
            case 8:
            {
                // In the collection: both orders, removal of the chosen rows only, undo.
                Source s; s.kind = SourceKind::collection; s.nodeId = rootCollection; s.label = "New collection";
                model->setSource (s);
                model->setView (View::list);
                browser().updateFromModel();
                const bool cleared = model->selection().empty() && ! window->exportScope (true);
                check (cleared, "SV-BETA-022: browsing something else clears the selection; the first row is shown but not selected, and Export Selection has nothing");
                click (1); click (3, cmd);                                           // a sample and the slice
                const auto items = model->selection().items();
                model->setManualView (false);
                const bool sorted = model->selection().items() == items;
                const auto scope = window->exportScope (true);
                const bool both = scope && scope->items.size() == 2 && scope->items[0].id == picked[1] && scope->items[1].kind == sv::exp::ItemRef::Kind::virtualSample;
                model->setManualView (true);
                check (sorted && both, "SV-BETA-022: in a collection, Order: Name and back keep the same two rows selected (a sample and a slice), and an export is of those two");
                browser().keyPressed (juce::KeyPress (juce::KeyPress::deleteKey));
                const auto left1 = org.items ({ rootCollection });
                const bool removed = left1 && left1->size() == 2 && (*left1)[0].ref.id == picked[0] && (*left1)[1].ref.id == picked[2] && model->selection().empty();
                browser().keyPressed (juce::KeyPress (juce::KeyPress::deleteKey));   // nothing is chosen now: nothing goes
                const bool safe = org.items ({ rootCollection })->size() == 2;
                model->undo();
                check (removed && safe && org.items ({ rootCollection })->size() == 4, "SV-BETA-022: Delete removes the two selected rows (a second Delete, with nothing selected, removes nothing); one Undo brings both back");
                checkMergeReview();
                showAll();
                ++step;
                return;
            }
            case 9:
            {
                if (model->countsBusy() && ++waits < 100) return;
                waits = 0;
                // Add to a collection from the menu's commands; New Collection.
                click (2); click (5, cmd);
                const auto two = model->selectedSampleIds();
                const auto fresh = newCollectionWith (*model, two);
                const bool holds = fresh && org.items ({ *fresh })->size() == 2;
                const bool added = addSamplesTo (*model, pack, two) && org.items ({ pack })->size() == 2 && addSamplesTo (*model, pack, two) && org.items ({ pack })->size() == 2;
                check (holds && added && model->selectedSampleIds() == two, "SV-BETA-022: the selection added to a new collection and to a pack project (twice: no second copies); it stays selected");
                nodesMade = model->database().scalarInt ("SELECT count(*) FROM collection_nodes");
                // SV-BETA-014: a click selects; it opens nothing.
                click (0);
                viewTried = 0;
                ++step;
                return;
            }
            case 10:
            {
                // A double-click in each of the five views, each time on another sample, then on a slice in a collection.
                if (waits == 0)
                {
                    check (viewTried > 0 || (int) window->openEditors().size() == editorsBefore, "SV-BETA-014: single clicks opened no editor");
                    if (viewTried < 5) { model->setView ((View) viewTried); browser().updateFromModel(); click (viewTried + 1, 0, 2); }
                    else
                    {
                        Source s; s.kind = SourceKind::collection; s.nodeId = rootCollection; s.label = "New collection";
                        model->setSource (s); model->setView (View::list); browser().updateFromModel();
                        click (3, 0, 2);
                    }
                    click (viewTried < 5 ? viewTried + 1 : 3, 0, 2);          // again at once: still one editor for it
                }
                if ((int) window->openEditors().size() < editorsBefore + viewTried + 1 && ++waits < 100) return;
                {
                    const auto editors = window->openEditors();
                    const bool one = (int) editors.size() == editorsBefore + viewTried + 1;
                    const bool right = one && (viewTried < 5 ? editors.back()->sampleId() == model->selectedId() : editors.back()->openedVirtualId() == model->selectedVirtualId());
                    check (right, viewTried < 5 ? "SV-BETA-014: a double-click in view " + std::to_string (viewTried + 1) + " of 5 opens the sample editor on that sample"
                                                : std::string ("SV-BETA-014: a double-click on a slice in a collection opens the editor on the slice"));
                }
                waits = 0;
                if (++viewTried == 6) { showAll(); model->setView (View::list); browser().updateFromModel(); ++step; }
                return;
            }
            case 11:
            {
                if (model->countsBusy() && ++waits < 100) return;
                waits = 0;
                // SV-BETA-011 with several samples: what the panel lists, add, take out, export.
                click (3); click (6, cmd);
                main.selectTab (2);
                auto* panel = packPanel();
                if (panel == nullptr) { check (false, "the Pack builder tab shows its panel"); finish(); return; }
                auto listed = [&] { std::vector<std::int64_t> v; for (auto& c : panel->chosen()) v.push_back (c.ref.id); return v; };
                bool realNames = panel->chosen().size() == 2;
                for (auto& c : panel->chosen()) realNames = realNames && c.name == nameOf (c.ref.id);
                snap ("pack-builder-two.png");
                {
                    // the button itself, pressed and released: the click leaves the tab, which deletes the panel that took it
                    juce::Component& c = *panel;
                    const auto at = panel->chooseInBrowseArea().getCentre();
                    check (! panel->chooseInBrowseArea().isEmpty(), "SV-BETA-011: Add or change in Browse is drawn");
                    c.mouseDown (mouse (c, at, left()));
                    c.mouseUp (mouse (c, at, left()));
                    panel = nullptr;
                    check (packPanel() == nullptr && main.topBar().activeTab == 0, "SV-BETA-011: a click on it goes back to Browse");
                }
                click (8, cmd);                                                     // one more, from Browse
                const auto chosen = model->selectedSampleIds();
                main.selectTab (2);
                panel = packPanel();
                const bool three = listed() == chosen && chosen.size() == 3 && panel->statement (chosen.size(), {}).startsWith ("3 samples will be exported");
                snap ("pack-builder-three.png");
                {
                    // Taller than its place: the wheel reaches the pack projects below (they were cut off).
                    juce::Component& c = *panel;
                    juce::MouseWheelDetails wheel; wheel.deltaX = 0; wheel.deltaY = -10.0f; wheel.isReversed = wheel.isSmooth = wheel.isInertial = false;
                    c.mouseWheelMove (mouse (c, { 60.0f, 20.0f }, {}), wheel);
                    snap ("pack-builder-scrolled.png");
                }
                panel->leaveOut ({ sv::exp::ItemRef::Kind::sample, chosen[0] });
                const bool out1 = listed() == std::vector<std::int64_t> { chosen[1], chosen[2] };
                check (realNames && three && out1, "SV-BETA-011: the Pack builder lists the 2 selected samples by their file names; one added in Browse makes 3; one taken out leaves 2 ("
                       + names (model->selectedSampleIds()) + ")");
                const auto scope = window->exportScope (true);
                exported = model->selectedSampleIds();
                destination = out / "exports";
                fs::remove_all (destination);
                fs::create_directories (destination);
                sheet = window->showExport (*scope);
                sheet->setDestination (destination);
                sheet->packNameField().setText ("Selected Samples", juce::sendNotificationSync);   // D-59: a selection has no name of its own; it is asked for
                ++step;
                return;
            }
            case 12:
                if ((sheet->planning() || sheet->prepared() == nullptr) && ++waits < 300) return;
                waits = 0;
                check (sheet->prepared() != nullptr && sheet->prepared()->canExport(), "SV-BETA-011: the export of the two samples can start");
                sheet->pressExport();
                ++step;
                return;
            case 13:
            {
                if (sheet->page() != ExportSheet::Page::report && ++waits < 300) return;
                waits = 0;
                std::multiset<std::string> wrote, wanted;
                std::error_code ec;
                for (auto it = fs::recursive_directory_iterator (destination, ec); ! ec && it != fs::recursive_directory_iterator(); it.increment (ec))
                    if (it->is_regular_file() && it->path().extension() == ".wav") wrote.insert (hashOf (it->path()));
                for (auto id : exported) wanted.insert (hashOf (model->absolutePath (id)));
                check (wrote == wanted && wrote.size() == 2, "SV-BETA-011: the pack holds exactly the two selected samples, byte for byte (" + std::to_string (wrote.size()) + " audio files written)");
                sheet->close();
                panelCleared();
                finish();
                return;
            }
            default: return;
        }
    }
    static std::string hashOf (const fs::path& p)
    {
        std::ifstream f (p, std::ios::binary);
        return sv::sha256Hex (std::string ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>()));
    }
    /** --measure-batch: how long the message thread takes to select everything and to edit it (figures for the record;
        no pass mark). */
    /** Workstream C: the findings of the review of the merged tree (D-57, 22 December 22:41). */
    void checkMergeReview()
    {
        auto& org = model->organisation();
        auto& db = model->database();
        // 1. "Add to" takes everything selected: 3 original samples and 2 slices, then the 2 slices alone.
        std::vector<sv::virt::ItemRef> refs;
        for (const auto id : picked) refs.push_back ({ sv::virt::ItemRef::Kind::sample, id });
        for (int k = 0; k < 2; ++k)
        {
            auto st = db.prepare ("SELECT uuid, lower(hex(audio_hash)), sample_rate, channels, frames FROM sample_files WHERE id = ?1");
            st.bind (1, picked[(std::size_t) k]);
            st.step();
            auto recipe = sv::recipe::makeNeutral ({ st.text (0), sv::contracts::hashText (st.text (1)), st.int64 (2), st.int64 (3), st.int64 (4) });
            recipe.region.endFrame = st.int64 (4) / (3 + k);
            st.reset();
            if (const auto slice = sv::editor::RecipeStore (db).create (picked[(std::size_t) k], "Mixed " + std::to_string (k), recipe)) refs.push_back ({ sv::virt::ItemRef::Kind::virtualSample, slice->id });
        }
        sv::virt::NewNode n;
        n.kind = sv::virt::NodeKind::collection; n.name = "Mixed"; n.position = model->topLevelPosition();
        std::int64_t mixed = 0;
        model->organise ("Could not make it", [&]() -> sv::Result<void> { auto id = org.create (n); if (! id) return id.error(); mixed = id->value; auto r = org.addItems (*id, refs); if (! r) return r.error(); return {}; });
        Source from; from.kind = SourceKind::collection; from.nodeId = mixed; from.label = "Mixed";
        model->setSource (from);
        browser().updateFromModel();
        auto addToNew = [&]
        {
            const auto last = db.scalarInt ("SELECT max(id) FROM collection_nodes");
            const auto menu = browser().selectionMenu();
            bool enabled = false;
            for (juce::PopupMenu::MenuItemIterator it (menu); it.next();) enabled = enabled || (it.getItem().text == "Add to" && it.getItem().isEnabled);
            if (enabled) chooseInMenu (menu, "New Collection", "Add to", "New Collection");
            const auto made = db.scalarInt ("SELECT max(id) FROM collection_nodes");
            std::vector<sv::virt::ItemRef> held;
            if (made != last) if (const auto items = org.items ({ made })) for (const auto& i : *items) held.push_back (i.ref);
            return held;
        };
        auto same = [] (const std::vector<sv::virt::ItemRef>& a, const std::vector<sv::virt::ItemRef>& b)
        { return a.size() == b.size() && std::equal (a.begin(), a.end(), b.begin(), [] (const auto& x, const auto& y) { return x.kind == y.kind && x.id == y.id; }); };
        model->selectAll();
        const auto all = addToNew();
        check (refs.size() == 5 && same (all, refs), "D-57 review 1: \"Add to\" with 3 originals and 2 slices selected adds all 5, in order (added " + std::to_string (all.size()) + ")");
        click (3); click (4, cmd);
        const auto slices = addToNew();
        check (same (slices, { refs.begin() + 3, refs.end() }), "D-57 review 1: \"Add to\" with only the 2 slices selected adds both (added " + std::to_string (slices.size()) + ")");

        // 3. The menu of a selection reads the tags of all its samples with one query, and offers each tag once.
        model->addTagTo ({ picked[0], picked[1] }, "review one");
        model->addTagTo ({ picked[1], picked[2] }, "Review two");
        model->selectAll();
        std::set<std::string> want;
        for (const auto id : picked) for (const auto& t : sv::library::captureUserField (db, id, "tags").tags) want.insert (t);
        int queries = 0;
        sqlite3_trace_v2 (db.handle(), 1u /* SQLITE_TRACE_STMT */, [] (unsigned, void* count, void*, void* sql) { if (std::string_view (static_cast<const char*> (sql)).find ("sample_tags") != std::string_view::npos) ++*static_cast<int*> (count); return 0; }, &queries);
        const auto menu = browser().selectionMenu();
        sqlite3_trace_v2 (db.handle(), 0u, nullptr, nullptr);
        std::set<std::string> offered;
        for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
            if (it.getItem().text == "Remove Tag" && it.getItem().subMenu != nullptr)
                for (juce::PopupMenu::MenuItemIterator k (*it.getItem().subMenu); k.next();) offered.insert (k.getItem().text.toStdString());
        check (offered == want && want.size() >= 2, "D-57 review 3: Remove Tag offers exactly the tags the selected samples have (" + std::to_string (offered.size()) + ")");
        check (queries == 1, "D-57 review 3: one query for the tags of the whole selection (" + std::to_string (queries) + ")");
        model->undo(); model->undo();

        // 4. A drag leaves out what the library knows to be missing, and virtual samples, and says so.
        const auto status = db.scalarText ("SELECT status FROM sample_files WHERE id = " + std::to_string (picked[1]));
        juce::String none, some;
        db.exec ("UPDATE sample_files SET status = 'missing' WHERE id = " + std::to_string (picked[1]));
        const auto two = browser().filesToDrag (0, &some);
        db.exec ("UPDATE sample_files SET status = '" + status + "' WHERE id = " + std::to_string (picked[1]));
        check (two.size() == 2 && some == "Dragging 2 of 5: 1 is offline or missing; 2 are virtual samples with no file yet (export makes one)",
               "D-57 review 4: a drag of 3 files (one missing) and 2 slices offers 2 files and says why: \"" + some.toStdString() + "\"");
        model->sayInStatusLine (some.toStdString());
        check (model->statusText() == some.toStdString(), "D-57 review 4: the status line shows it");
        click (0);
        check (browser().filesToDrag (0, &none).size() == 1 && none.isEmpty(), "D-57 review 4: when nothing is left out, nothing is said");

        // 5. Accept: the value and the recorded answer are saved together, or neither is.
        Detail::ReviewRow row;
        row.field = "bpm"; row.label = "Suggested"; row.value = "123"; row.method = "review-test/1"; row.number = 123.0; row.suggestion = row.canAccept = true;
        const auto id = picked[0];
        const auto value = [&] { return sv::library::captureUserField (db, id, "bpm"); };
        const auto was = value();
        const auto label = model->undoLabel();
        const auto answers = [&] { return db.scalarInt ("SELECT count(*) FROM label_feedback WHERE old_value = 'review-test/1'"); };
        db.exec ("CREATE TEMP TRIGGER review_refuse BEFORE INSERT ON label_feedback WHEN NEW.subject = 'bpm_suggestion' BEGIN SELECT RAISE (ABORT, 'refused by the test'); END");
        model->acceptReview (id, row);
        const bool nothing = value() == was && answers() == 0 && model->undoLabel() == label && model->statusText().find ("Could not save") != std::string::npos;
        db.exec ("DROP TRIGGER review_refuse");
        check (nothing, "D-57 review 5: when the answer cannot be recorded, Accept changes no value, adds no Undo step and says it could not be saved");
        model->acceptReview (id, row);
        const bool saved = ! (value() == was) && answers() == 1 && model->undoLabel() != label;
        model->undo();
        check (saved && value() == was, "D-57 review 5: Accept saves the value and the answer; one Undo takes the value back");
        db.exec ("DELETE FROM label_feedback WHERE old_value = 'review-test/1'");
        checkDerivedNote();
    }
    /** SV-ENG-010: the list and the inspector show the right note after each step, also when the names are read again between. */
    void checkDerivedNote()
    {
        auto& db = model->database();
        const auto id = model->row (0)->id;
        auto seen = [&]
        {
            sv::library::MetadataFilter again; again.sampleId = id; again.force = true;
            (void) sv::library::updateMetadata (db, again, model->c4IsMiddleC());
            model->refresh (true);
            const auto d = model->detail (id);
            const auto* r = model->row (rowOf (id));
            auto text = [] (std::optional<int> midi, std::optional<int> pc) { return midi ? "midi " + std::to_string (*midi) : pc ? "class " + std::to_string (*pc) : std::string ("none"); };
            const auto mode = d.fieldMode.count ("root_note") ? d.fieldMode.at ("root_note") : sv::library::UserFieldState::Mode::automatic;
            const auto inspector = text (d.row.rootMidi, mode == sv::library::UserFieldState::Mode::automatic ? d.pitchClass : std::nullopt);
            const auto list = r != nullptr ? text (r->rootMidi, r->pitchClassOnly) : std::string ("not listed");
            return inspector == list ? list : "inspector " + inspector + ", list " + list;
        };
        std::vector<std::string> got { seen() };
        const auto automatic = got[0];
        model->setUserNumber (id, "root_note", 41.0); got.push_back (seen());
        model->setUserNumber (id, "root_note", 43.0); got.push_back (seen());
        model->undo(); got.push_back (seen());
        model->undo(); got.push_back (seen());
        model->redo(); got.push_back (seen());
        model->clearField (id, "root_note"); got.push_back (seen());
        model->resetField (id, "root_note"); got.push_back (seen());
        for (int k = 0; k < 3; ++k) model->undo();
        const std::vector<std::string> want { automatic, "midi 41", "midi 43", "midi 41", automatic, "midi 41", "none", automatic };
        std::string all;
        for (const auto& g : got) all += (all.empty() ? "" : "; ") + g;
        check (got == want, "SV-ENG-010: automatic, F1 set, G1, Undo, Undo, Redo, Clear, Reset: list and inspector show " + all);
    }
    void measureMergeReview (const std::vector<std::int64_t>& ids)
    {
        auto timed = [] (const std::function<void()>& f) { const auto t = juce::Time::getMillisecondCounterHiRes(); f(); return juce::Time::getMillisecondCounterHiRes() - t; };
        model->selectAll();
        for (int k = 0; k < 3; ++k)
        {
            juce::StringArray files;
            std::vector<std::string> tags;
            const auto drag = timed ([&] { files = browser().filesToDrag (0); });
            const auto read = timed ([&] { tags = model->tagsOf (ids); });
            const auto menu = timed ([&] { (void) browser().selectionMenu(); });
            std::fprintf (stdout, "measured on %d samples (ms): files for a drag %.1f (%d files); tags of the selection %.1f (%d tags); the whole selection menu %.1f\n",
                          (int) ids.size(), drag, files.size(), read, (int) tags.size(), menu);
        }
        std::vector<std::int64_t> many (100000);
        for (std::size_t k = 0; k < many.size(); ++k) many[k] = (std::int64_t) k + 1;
        const auto start = timed ([&] { model->measureSamples (many); });
        model->cancelScan();
        for (int k = 0; k < 600 && model->scanRunning(); ++k) juce::Thread::sleep (100);
        std::fprintf (stdout, "measured: Analyse Selected Samples started with 100000 ids: %.1f ms on the message thread\n", start);
    }
    void measure()
    {
        showAll();
        auto timed = [] (const std::function<void()>& f) { const auto t = juce::Time::getMillisecondCounterHiRes(); f(); return juce::Time::getMillisecondCounterHiRes() - t; };
        std::int64_t taxon = 0;
        for (const auto& t : model->categoryChoices()) if (t.slug == "bass") taxon = t.taxonId;
        const auto select = timed ([&] { model->selectAll(); });
        const auto ids = model->selectedSampleIds();
        std::fprintf (stdout, "measured on %d samples (ms, message thread, with the window's refresh): select all %.0f\n", (int) ids.size(), select);
        const auto was = metadata();
        auto edit = [&] (const char* what, const std::function<void()>& change)
        {
            const auto done1 = timed (change), undo = timed ([&] { model->undo(); }), redo = timed ([&] { model->redo(); });
            model->undo();
            std::fprintf (stdout, "measured: %s: edit %.0f, undo %.0f, redo %.0f\n", what, done1, undo, redo);
            // A real file's automatic category came from its name, and Undo reads that name again. A synthetic row (svault
            // gen-rows) was given a category without its name being read, so Undo to "automatic" may give it another one.
            std::set<std::int64_t> real, made;
            for (const auto id : changedSince (was)) (model->database().scalarInt ("SELECT l.state = 'online' FROM sample_files s JOIN libraries l ON l.id = s.library_id WHERE s.id = " + std::to_string (id)) != 0 ? real : made).insert (id);
            std::string first;
            const auto now = metadata();
            for (const auto* set : { &real, &made }) if (! set->empty()) first += "; e.g. " + nameOf (*set->begin()) + ": was \"" + was.at (*set->begin()) + "\", is \"" + now.at (*set->begin()) + "\"";
            check (real.empty(), "after " + std::string (what) + " of all " + std::to_string (ids.size()) + " samples, its Undo, Redo and Undo, every real file's rating, favourite, category and tags are as they were ("
                   + std::to_string (real.size()) + " real files differ; " + std::to_string (made.size()) + " synthetic rows differ" + first + ")");
        };
        edit ("rating", [&] { model->setRatings (ids, 3); });
        edit ("tag", [&] { model->addTagTo (ids, "measured"); });
        edit ("category", [&] { model->setPrimaryCategories (ids, taxon); });
        measureMergeReview (ids);
    }
    // ---- SV-ENG-005: a library removed while its samples are in the undo history ------------------------------------
    /** Three small libraries of generated files and a model of their own, under OUTDIR. sample_files.id is reused by SQLite:
        the files added after the last library was removed get the removed files' ids. */
    struct Removal
    {
        fs::path dir;
        std::unique_ptr<AppModel> m;
        std::int64_t first = 0, second = 0, third = 0;
        std::vector<std::int64_t> a, b, c;                 // the samples of each
        Removal (const fs::path& where, const char* name) : dir (where / name)
        {
            std::error_code ec;
            fs::remove_all (dir, ec);
            unsigned seed = 21;
            for (const char* f : { "First", "Second", "Third" }) svault::generateLibrary (dir / f, 3, seed++);
            AppModel::Options o;
            o.database = dir / "data" / "library.sqlite"; o.peaks = dir / "data" / "peaks.sqlite";
            o.audio = false; o.simulatedAudio = true; o.watchFolders = false; o.autoUpdate = false;
            m = std::make_unique<AppModel> (o);
            m->setOrganisationSidebar (true);
            first = add ("First", a);
            second = add ("Second", b);
        }
        std::int64_t add (const char* folder, std::vector<std::int64_t>& ids)
        {
            wait();
            const auto id = m->addLibrary (dir / folder);
            m->rescan (false, 0, "selection self-test");
            wait();
            auto st = m->database().prepare ("SELECT id FROM sample_files WHERE library_id = ?1 ORDER BY id");
            st.bind (1, id);
            while (st.step()) ids.push_back (st.int64 (0));
            return id;
        }
        void addThird() { third = add ("Third", c); }
        void wait()
        {
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            while (m->scanRunning() && juce::Time::getMillisecondCounterHiRes() - t0 < 60000.0) { m->poll(); juce::Thread::sleep (10); }
            m->poll();
        }
        int rating (std::int64_t id) { return (int) m->database().scalarInt ("SELECT COALESCE((SELECT rating FROM sample_user WHERE sample_id = " + std::to_string (id) + "), 0)"); }
    };
    void removedLibraries()
    {
        {
            // A: the removed files' ids are given to other files, which the person has rated.
            Removal r (out, "removed-a");
            for (auto id : r.b) r.m->setRating (id, 5);
            r.m->removeLibrary (r.second);
            r.addThird();
            const bool reused = r.b == r.c && r.b.size() == 3;
            for (auto id : r.c) sv::library::setRating (r.m->database(), id, 2);
            for (int k = 0; k < 3 && r.m->canUndo(); ++k) r.m->undo();
            bool kept = true;
            for (auto id : r.c) kept = kept && r.rating (id) == 2;
            check (r.c.size() == 3 && kept, std::string ("SV-ENG-005 A: Undo of ratings of a removed library's files leaves the files added since as the person rated them")
                   + (reused ? " (they have the removed files' ids)" : " (their ids are new)"));
        }
        {
            // B: nothing added. The older step, of a file still there, can be undone.
            Removal r (out, "removed-b");
            r.m->setRating (r.a[0], 4);
            r.m->setRating (r.b[0], 5);
            r.m->removeLibrary (r.second);
            for (int k = 0; k < 3 && r.m->canUndo(); ++k) r.m->undo();
            check (r.rating (r.a[0]) == 0 && ! r.m->canUndo(), "SV-ENG-005 B: a step about a removed file does not block the one before it");
        }
        {
            // A step of two libraries, an older one, a single edit, and organisation steps in between; then one library goes.
            Removal r (out, "removed-c");
            r.m->setSource (Source());
            r.m->setRating (r.a[1], 3);                                                 // the older step
            (void) r.m->createNode (std::nullopt, sv::virt::NodeKind::collection);
            auto both = r.a; both.insert (both.end(), r.b.begin(), r.b.end());
            r.m->selectAll();
            const bool six = r.m->selection().size() == 6;
            (void) r.m->setRatings (both, 5);
            (void) r.m->createNode (std::nullopt, sv::virt::NodeKind::collection);
            r.m->setNotes (r.b[1], "only in the removed library");
            r.m->removeLibrary (r.second);
            check (six && r.m->selection().size() == 3 && r.m->selectedSampleIds().size() == 3 && r.m->resultCount() == 3,
                   "SV-ENG-005: the removed files leave the selection and the list at once");
            r.addThird();
            for (auto id : r.c) sv::library::setRating (r.m->database(), id, 1);
            auto others = [&] { return r.rating (r.c[0]) == 1 && r.rating (r.c[1]) == 1 && r.rating (r.c[2]) == 1; };
            auto nodes = [&] { return (int) r.m->database().scalarInt ("SELECT count(*) FROM collection_nodes"); };
            r.m->undo();                                                                // the note's step went with its file
            const bool first = nodes() == 1 && r.rating (r.a[0]) == 5;
            r.m->undo();
            const bool second = r.rating (r.a[0]) == 0 && r.rating (r.a[1]) == 3 && r.rating (r.a[2]) == 0 && others();
            const auto said = r.m->statusText();
            // The partly removed step again: Redo and Undo give the same for the files that remain, and say it each time.
            auto kept = [&] { return std::vector<int> { r.rating (r.a[0]), r.rating (r.a[1]), r.rating (r.a[2]) }; };
            r.m->redo();
            const bool again = kept() == std::vector<int> { 5, 5, 5 } && others() && r.m->statusText().find ("Redo left out 3 of 6 samples") != std::string::npos;
            r.m->undo();
            check (again && kept() == std::vector<int> { 0, 3, 0 } && others() && r.m->statusText() == said,
                   "SV-ENG-005: Undo, Redo and Undo of a partly removed step give the same for the files that remain, with the line each time");
            r.m->undo();
            const bool third = nodes() == 0;
            r.m->undo();
            const bool fourth = r.rating (r.a[1]) == 0 && ! r.m->canUndo();
            check (first && second && third && fourth, "SV-ENG-005: Undo takes back every step about files still there, in order, with organisation steps in between");
            check (said.find ("Undo left out 3 of 6 samples") != std::string::npos, "SV-ENG-005: one line says what Undo left out: " + said);
            int redone = 0;
            while (r.m->canRedo() && redone < 9) { r.m->redo(); ++redone; }
            check (redone == 4 && nodes() == 2 && r.rating (r.a[0]) == 5 && r.rating (r.a[1]) == 5 && r.rating (r.a[2]) == 5 && others(),
                   "SV-ENG-005: Redo does the same, and never touches the files added since");
        }
    }
    void panelCleared()
    {
        model->clearSelection();
        auto* panel = packPanel();
        check (panel != nullptr && panel->chosen().empty() && ! window->exportScope (true) && panel->statement (0, {}).startsWith ("Nothing is selected"),
               "SV-BETA-011: with the selection cleared the open Pack builder has nothing to export and says so");
        snap ("pack-builder-none.png");
    }
    void finish()
    {
        stopTimer();
        removedLibraries();
        if (measureBatch) measure();
        // The next launch: the same database opened again makes nothing of its own.
        if (nodesMade > 0)
        {
            const auto was = model->database().scalarText ("SELECT group_concat(uuid || name) FROM (SELECT uuid, name FROM collection_nodes ORDER BY id)");
            AppModel::Options o;
            o.database = model->databaseFile();
            o.peaks = out / "relaunch-peaks.sqlite";
            o.audio = false; o.watchFolders = false; o.autoUpdate = false;
            for (int launch = 0; launch < 2; ++launch) { AppModel again (o); again.setOrganisationSidebar (true); (void) again.tree(); }
            check (model->database().scalarText ("SELECT group_concat(uuid || name) FROM (SELECT uuid, name FROM collection_nodes ORDER BY id)") == was,
                   "SV-BETA-001: opening the library twice more adds, removes and renames no group (" + std::to_string (nodesMade) + " organisation rows)");
        }
        check (hashLibraries() == before && ! before.empty(), "every file of the library is unchanged (" + std::to_string (before.size()) + " files)");
        std::fprintf (stdout, "%d of %d check(s) failed\n", failures, checks);
        const int rc = failures == 0 ? 0 : 1;
        juce::MessageManager::callAsync ([this, rc] { done (rc); });
    }

    std::vector<std::int64_t> picked, exported;
    std::map<std::int64_t, std::string> sortedBefore;
    std::vector<int> rowsWere;
    std::int64_t rootCollection = 0, pack = 0, nodesMade = 0, hiddenListed = 0;
    bool measureBatch = false, startSeen = false;
    std::uint64_t startedBefore = 0;
    std::string spaceStarted;
    std::vector<std::int64_t> others;
    std::int64_t shownId = 0;
    int editorsBefore = 0;
    int viewTried = 0;
    ExportSheet* sheet = nullptr;
    fs::path destination;
    std::function<void (int)> done;
    fs::path out;
    std::unique_ptr<AppModel> model;
    std::unique_ptr<Settings> settings;
    std::unique_ptr<MainWindow> window;
    std::vector<fs::path> roots;
    std::map<std::string, std::string> before;
    int step = 40, waits = 0, checks = 0, failures = 0;   // 40: the first launch, before anything is clicked
};

} // namespace

/** Exit order (macOS CI run 49264623351: "mutex lock failed: Invalid argument" after --editor-selftest): every
    typeface the app made must be released in shutdown(), while JUCE is still up. Registered with atexit
    when the app starts, so it runs after JUCE has shut down and before the statics made earlier (the editor's
    faces) are destroyed. A face still held then would be destroyed with the statics, after JUCE's CoreText
    registry, which macOS turns into an abort; Linux would pass silently, so this check makes it fail on every
    system. */
static void checkNothingOutlivesJuce()
{
    if (const int held = sv::editor::gui::Theme::loadedFonts(); held != 0)
    {
        std::fprintf (stderr, "exit order: %d editor typeface(s) still held after JUCE shut down (release them in shutdown())\n", held);
        std::fflush (stdout);
        std::_Exit (70);
    }
}

class SonicVaultApplication final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return SV_PRODUCT_NAME; }
    const juce::String getApplicationVersion() override { return SV_VERSION; }
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise (const juce::String& commandLine) override
    {
        std::atexit (checkNothingOutlivesJuce);
        auto args = juce::StringArray::fromTokens (commandLine, true);
        for (auto& a : args) a = a.unquoted();
        if (args.contains ("--akai-chain"))      // ADR-0045: Repitch and Classic Akai as this very program renders them; no window, no database
        {
            setApplicationReturnValue (sv::akaichain::run (sv::utf8ToPath (argValue (args, "--akai-chain").toStdString())));
            quit();
            return;
        }
        if (args.contains ("--build-info") || args.contains ("--check-database"))
        {
            setApplicationReturnValue (args.contains ("--build-info") ? printBuildInfo()
                                                                       : checkDatabase (argValue (args, "--check-database").toStdString()));
            quit();
            return;
        }
        Theme::loadDefault();
        lookAndFeel = std::make_unique<ModularLookAndFeel>();
        juce::LookAndFeel::setDefaultLookAndFeel (lookAndFeel.get());
        // The exit rule's guard stops the process in every self-test, measurement and screenshot mode (CI): a model
        // destroyed while a background job still runs fails the run instead of passing by luck.
        for (const auto& a : args)
            if (a.endsWith ("-selftest") && selftest::pretended()) sv::editor::gui::EditorWindowA::displayHeight = [] { return selftest::usableDisplay().getHeight(); };
        for (const auto& a : args)
            if (a.endsWith ("-selftest") || a == "--screenshot" || a == "--measure-interface") AppModel::abortOnTeardownViolation = true;
        // D-61: the window with Groups below the libraries is the app's. Without it only for the pictures of 3e40c8d6.
        MainComponent::startWithGroupsArea = ! args.contains ("--without-groups-area");
        if (args.contains ("--groups-selftest"))   // D-61: the Groups tree
        {
            groupsTest = std::make_unique<GroupsSelfTest> (sv::utf8ToPath (argValue (args, "--groups-selftest").toStdString()), [this] (int rc) { setApplicationReturnValue (rc); quit(); });
            return;
        }
        if (args.contains ("--save-add-selftest"))   // D-61, stream S: the mandatory scenario in the app's own window
        {
            MainComponent::startWithGroupsArea = true;
            saveAddTest = std::make_unique<SaveAndAddSelfTest> (sv::utf8ToPath (argValue (args, "--save-add-selftest").toStdString()),
                [this] (AppModel& on, const juce::File& file)
                {
                    saveAddSettings = std::make_unique<Settings> (sv::utf8ToPath (file.getFullPathName().toStdString()));
                    auto made = std::make_unique<MainWindow> (getApplicationName(), on, *saveAddSettings);
                    auto* mw = made.get();
                    SaveAndAddSelfTest::Window w;
                    w.main = &mw->mainContent();
                    w.editors = [mw] { return mw->openEditors(); };
                    w.showExport = [mw] (sv::exp::ExportScope scope) { return mw->showExport (std::move (scope)); };
                    w.window = std::move (made);
                    return w;
                },
                [this] (int rc) { setApplicationReturnValue (rc); quit(); });
            return;
        }
        if (args.contains ("--editor-entry-selftest"))   // D-62, stream E: what the device gets when the editor opens and while a person edits
        {
            MainComponent::startWithGroupsArea = true;
            editorEntryTest = std::make_unique<EditorEntrySelfTest> (sv::utf8ToPath (argValue (args, "--editor-entry-selftest").toStdString()),
                [this] (AppModel& on, const juce::File& file)
                {
                    saveAddSettings = std::make_unique<Settings> (sv::utf8ToPath (file.getFullPathName().toStdString()));
                    auto made = std::make_unique<MainWindow> (getApplicationName(), on, *saveAddSettings);
                    auto* mw = made.get();
                    SaveAndAddSelfTest::Window w;
                    w.main = &mw->mainContent();
                    w.editors = [mw] { return mw->openEditors(); };
                    w.showExport = [mw] (sv::exp::ExportScope scope) { return mw->showExport (std::move (scope)); };
                    w.window = std::move (made);
                    return w;
                },
                [this] (int rc) { setApplicationReturnValue (rc); quit(); });
            return;
        }
        if (args.contains ("--saved-state-selftest"))   // D-63, stream I: closing and quitting after what was saved was undone
        {
            MainComponent::startWithGroupsArea = true;
            savedStateTest = std::make_unique<SavedStateSelfTest> (sv::utf8ToPath (argValue (args, "--saved-state-selftest").toStdString()),
                [this] (AppModel& on, const juce::File& file)
                {
                    saveAddSettings = std::make_unique<Settings> (sv::utf8ToPath (file.getFullPathName().toStdString()));
                    auto made = std::make_unique<MainWindow> (getApplicationName(), on, *saveAddSettings);
                    auto* mw = made.get();
                    SaveAndAddSelfTest::Window w;
                    w.main = &mw->mainContent();
                    w.editors = [mw] { return mw->openEditors(); };
                    w.openEdited = [mw] (std::int64_t id, std::int64_t virtualId) { mw->openEditedFor (id, virtualId); };
                    w.showExport = [mw] (sv::exp::ExportScope scope) { return mw->showExport (std::move (scope)); };
                    w.window = std::move (made);
                    return w;
                },
                [this] (int rc) { setApplicationReturnValue (rc); quit(); });
            return;
        }
        if (args.contains ("--break-selftest"))   // D-74: the Break view and Break Out, in the app's own window
        {
            MainComponent::startWithGroupsArea = true;
            breakTest = std::make_unique<BreakSelfTest> (sv::utf8ToPath (argValue (args, "--break-selftest").toStdString()),
                [this] (AppModel& on, const juce::File& file)
                {
                    saveAddSettings = std::make_unique<Settings> (sv::utf8ToPath (file.getFullPathName().toStdString()));
                    auto made = std::make_unique<MainWindow> (getApplicationName(), on, *saveAddSettings);
                    auto* mw = made.get();
                    SaveAndAddSelfTest::Window w;
                    w.main = &mw->mainContent();
                    w.editors = [mw] { return mw->openEditors(); };
                    w.window = std::move (made);
                    return w;
                },
                [this] (int rc) { setApplicationReturnValue (rc); quit(); });
            return;
        }
        if (args.contains ("--lists-selftest"))   // D-61: the two sample lists
        {
            listsTest = std::make_unique<ListsSelfTest> (sv::utf8ToPath (argValue (args, "--lists-selftest").toStdString()), argValue (args, "--rows").getIntValue(), [this] (int rc) { setApplicationReturnValue (rc); quit(); });
            return;
        }
        if (args.contains ("--evidence-selftest"))
        {
            selfTest = std::make_unique<EvidenceSelfTest> (args, [this] (int rc) { setApplicationReturnValue (rc); quit(); });
            return;
        }
        if (args.contains ("--interaction-selftest"))
        {
            interactionTest = std::make_unique<InteractionSelfTest> (args, [this] (int rc) { setApplicationReturnValue (rc); quit(); });
            return;
        }
        if (args.contains ("--width-selftest"))   // D-59 section 2: stereo width at the device's two channels
        {
            AppModel::Options o;
            o.database = argValue (args, "--db").toStdString();
            o.peaks = argValue (args, "--peaks").toStdString();
            widthTest = std::make_unique<WidthSelfTest> (o, argValue (args, "--width-selftest").toStdString(), [this] (int rc) { setApplicationReturnValue (rc); quit(); });
            return;
        }
        if (args.contains ("--midi-selftest"))   // SV-BETA-005: MIDI inputs changed while the app runs
        {
            AppModel::Options o;
            o.database = argValue (args, "--db").toStdString();
            o.peaks = argValue (args, "--peaks").toStdString();
            midiTest = std::make_unique<MidiSelfTest> (o, args.contains ("--virtual-port"), [this] (int rc) { setApplicationReturnValue (rc); quit(); });
            return;
        }
        if (args.contains ("--integration-selftest"))   // D-48, integration-work/C
        {
            integrationTest = std::make_unique<IntegrationSelfTest> (args, [this] (int rc) { setApplicationReturnValue (rc); quit(); });
            return;
        }
        if (args.contains ("--similarity-selftest"))   // Stream E (D-51): duplicates and Find Similar Sounds
        {
            auto makeWindow = [this] (AppModel& m, const juce::File& file)
            {
                similaritySettings = std::make_unique<Settings> (fs::path (file.getFullPathName().toStdString()));
                auto w = std::make_unique<MainWindow> ("SONIC-VAULT", m, *similaritySettings);
                auto* p = w.get();
                SimilaritySelfTest::MainWindowAccess a;
                a.review = [p] (std::int64_t sample) { return p->openDuplicateReview (sample); };
                a.reviewWindow = [p] { return p->duplicateReviewWindow(); };
                a.showFromSimilarTab = [p] (std::int64_t sample) { p->mainContent().inspector().similarPanel().onShowInBrowser (sample); };
                a.notices = [p] { return p->takeNotices(); };
                a.editors = [p] { std::vector<std::int64_t> ids; for (auto* e : p->openEditors()) ids.push_back (e->sampleId()); return ids; };
                a.commandE = [p] { p->mainContent().keyPressed (juce::KeyPress ('e', juce::ModifierKeys::commandModifier, 0)); };
                a.doubleClick = [p] { p->mainContent().browser().onOpenVirtual(); };   // what Browser::mouseDoubleClick calls (its own test: SV-BETA-014)
                a.clickTab = [p] (int tab) { auto& top = p->mainContent().topBar(); top.activeTab = tab; top.onTab (tab); };   // as TopBar::mouseUp
                a.selectTab = [p] (int tab) { p->mainContent().selectTab (tab); };
                a.litTab = [p] { return p->mainContent().topBar().shownTab(); };
                a.window = std::move (w);
                return a;
            };
            similarityTest = std::make_unique<SimilaritySelfTest> (args, makeWindow, [this] (int rc) { setApplicationReturnValue (rc); quit(); });
            return;
        }
        if (args.contains ("--export-selftest"))   // D-51, Stream F
        {
            exportTest = std::make_unique<ExportSelfTest> (args, [this] (int rc) { setApplicationReturnValue (rc); quit(); });
            return;
        }
        if (args.contains ("--pack-drop-selftest"))   // D-59, D-61: the pack's name, and folders dropped from Finder
        {
            packDropTest = std::make_unique<PackDropSelfTest> (args, [this] (int rc) { setApplicationReturnValue (rc); quit(); });
            return;
        }
        if (args.contains ("--selection-selftest"))   // D-57 (SV-BETA-022, 014, 001, 011)
        {
            selectionTest = std::make_unique<SelectionSelfTest> (args, [this] (int rc) { setApplicationReturnValue (rc); quit(); });
            return;
        }
        if (args.contains ("--loudness-selftest"))   // D-74
        {
            loudnessTest = std::make_unique<LoudnessSelfTest> (args, [this] (int rc) { setApplicationReturnValue (rc); quit(); });
            return;
        }
        if (args.contains ("--editor-fixes-selftest"))   // D-57, workstream B, alone
        {
            editorFixesTest = std::make_unique<EditorFixesSelfTest> (args, [this] (int rc) { setApplicationReturnValue (rc); quit(); });
            return;
        }
        if (args.contains ("--editor-selftest"))   // E-6
        {
            editorTest = std::make_unique<EditorSelfTest> (args, [this, args] (int rc)
            {
                juce::MessageManager::callAsync ([this, args, rc]   // D-57, workstream B: then the owner's editor defects, on the same database
                {
                    editorTest.reset();
                    editorFixesTest = std::make_unique<EditorFixesSelfTest> (args, [this, rc] (int fixes) { setApplicationReturnValue (rc != 0 ? rc : fixes); quit(); });
                });
            });
            return;
        }
        if (args.contains ("--measure-interface"))   // SV-R26 (Stream A): message-thread time, before and after
        {
            try { measurement = std::make_unique<InterfaceMeasurement> (args, [this] (int rc) { setApplicationReturnValue (rc); quit(); }); }
            catch (const std::exception& e) { std::fprintf (stderr, "measurement failed: %s\n", e.what()); setApplicationReturnValue (1); quit(); }
            return;
        }
        if (args.contains ("--larger-text-preview") && ! args.contains ("--editor-selftest"))   // owner item 43: hidden, preview only
        {
            int rc = 1;
            try { rc = runLargerTextPreview (args); }
            catch (const std::exception& e) { std::fprintf (stderr, "larger-text preview failed: %s\n", e.what()); }
            setApplicationReturnValue (rc);
            quit();
            return;
        }
        if (args.contains ("--screenshot"))
        {
            int rc = 1;
            try { rc = args.contains ("--organisation") ? runOrganisationScreenshots (args) : runScreenshots (args); }
            catch (const std::exception& e) { std::fprintf (stderr, "screenshot failed: %s\n", e.what()); }
            setApplicationReturnValue (rc);
            quit();
            return;
        }
        try
        {
            const fs::path data = sv::platform::appDataFolder();
            fs::create_directories (data);
            sv::log::setFile (data / "sonic-vault.log");
            AppModel::Options o;
            o.database = data / "library.sqlite";
            o.peaks = sv::platform::cacheFolder() / "peaks.sqlite";
            model = std::make_unique<AppModel> (o);
            model->setIconFolder (data / "icons");     // custom icons: Sonic Vault's canonical copies (Stream B)
            settings = std::make_unique<Settings> (data / "settings.xml");
            model->setVolume (settings->volume (model->getVolume()));
            model->setC4IsMiddleC (settings->middleC4 (model->c4IsMiddleC()));
            if (auto* sim = model->similarity())   // Stream 2: the user's saved choice, else the default constant
                sim->setExperimentalNearDuplicates (settings->experimentalNearDuplicates (sv::similarity::service::experimentalNearDuplicatesDefault));
            model->setView ((View) settings->view ((int) model->currentView()));
            model->prefs = settings->browserPrefs();
            model->dcThresholds = settings->dcThresholds();
            Theme::setScrollBars ((Theme::ScrollBars) settings->scrollBars());
            MainComponent::startWithGroupsArea = true;
            window = std::make_unique<MainWindow> (getApplicationName(), *model, *settings);
            if (settings->interfaceScale() != 1.0f) window->applyInterfaceScale (settings->interfaceScale());
        }
        catch (const std::exception& e)
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "SONIC-VAULT could not open its library database",
                                                    databaseOpenError (e.what()),
                                                    "Quit", nullptr, juce::ModalCallbackFunction::create ([] (int) { juce::JUCEApplication::quit(); }));
        }
    }
    void shutdown() override
    {
        selfTest.reset();
        interactionTest.reset();
        midiTest.reset();
        widthTest.reset();
        editorEntryTest.reset();
        savedStateTest.reset();
        breakTest.reset();
        editorTest.reset();
        editorFixesTest.reset();
        listsTest.reset();
        saveAddTest.reset();
        saveAddSettings.reset();
        groupsTest.reset();
        integrationTest.reset();
        similarityTest.reset();
        exportTest.reset();
        selectionTest.reset();
        measurement.reset();
        window.reset();          // saves the window state and preferences into settings
        settings.reset();
        model.reset();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        lookAndFeel.reset();
        Theme::releaseResources();   // drawables and typefaces must not outlive JUCE (static destruction)
        sv::editor::gui::Theme::releaseFonts();   // the sample editor's too (macOS aborted on exit without this)
    }
    void systemRequestedQuit() override
    {
        if (window) window->requestQuit();   // unsaved editor changes are asked about first
        else quit();
    }

private:
    std::unique_ptr<ModularLookAndFeel> lookAndFeel;
    std::unique_ptr<AppModel> model;
    std::unique_ptr<Settings> settings;
    std::unique_ptr<MainWindow> window;
    std::unique_ptr<EvidenceSelfTest> selfTest;
    std::unique_ptr<InteractionSelfTest> interactionTest;
    std::unique_ptr<MidiSelfTest> midiTest;
    std::unique_ptr<WidthSelfTest> widthTest;   // D-59
    std::unique_ptr<EditorEntrySelfTest> editorEntryTest;   // D-62
    std::unique_ptr<SavedStateSelfTest> savedStateTest;   // D-63
    std::unique_ptr<EditorSelfTest> editorTest;
    std::unique_ptr<EditorFixesSelfTest> editorFixesTest;   // D-57
    std::unique_ptr<LoudnessSelfTest> loudnessTest;   // D-74
    std::unique_ptr<ListsSelfTest> listsTest;   // D-61
    std::unique_ptr<Settings> saveAddSettings;   // outlives the test's main window
    std::unique_ptr<SaveAndAddSelfTest> saveAddTest;
    std::unique_ptr<GroupsSelfTest> groupsTest;
    std::unique_ptr<IntegrationSelfTest> integrationTest;
    std::unique_ptr<Settings> similaritySettings;   // outlives the test's main window
    std::unique_ptr<SimilaritySelfTest> similarityTest;
    std::unique_ptr<ExportSelfTest> exportTest;   // D-51, Stream F
    std::unique_ptr<BreakSelfTest> breakTest;         // D-74, stream C
    std::unique_ptr<PackDropSelfTest> packDropTest;   // D-59, stream X
    std::unique_ptr<SelectionSelfTest> selectionTest;   // D-57
    std::unique_ptr<InterfaceMeasurement> measurement;
};

START_JUCE_APPLICATION (SonicVaultApplication)
