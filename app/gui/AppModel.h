#pragma once
// The interface's view of the library: queries, selection, sidebar tree, details, edits, scanning and
// audition. Runs on the message thread; background work happens in sv_library / sv_engine threads.
#include "MidiInputs.h"
#include "Selection.h"
#include "sv/analysis/Features.h"
#include "sv/core/Json.h"
#include "sv/audio_io/Peaks.h"
#include "sv/editor/LoudGuard.h"
#include "sv/engine/Audition.h"
#include "sv/library/AddFolders.h"
#include "sv/library/Changes.h"
#include "sv/library/Edits.h"
#include "sv/library/Library.h"
#include "sv/library/SamplePaths.h"
#include "sv/library/Stages.h"
#include "sv/platform/Platform.h"
#include "sv/search/InterfaceCounts.h"
#include "sv/search/Search.h"
#include "sv/search/SmartQuery.h"
#include "sv/search/SmartEvaluator.h"
#include "sv/similarity_service/LibrarySimilarity.h"
#include "sv/search/TypedQuery.h"
#include "sv/virtual/Destinations.h"
#include "sv/virtual/Organiser.h"
#include "sv/virtual/OrganisationWorker.h"
#include "sv/virtual/UndoSession.h"
#include "sv/virtual/UndoneSlices.h"
#include "sv/recipe/Recipe.h"
#include "sv/waveform/Service.h"
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <set>
#include <algorithm>
#include <array>
#include <unordered_map>
#include <atomic>
#include <filesystem>
#include <functional>
#include <future>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

namespace sv::render { struct SourcePcm; }

namespace sv::db { class Database; }

namespace sv::gui {

enum class View { list, compact, waveforms, grid, cards };

/** Process CPU time (user + system) and peak resident memory, for the evidence report. */
double processCpuSeconds();
double processPeakRssMb();
double percentileOf (std::vector<double> values, double p);

/** One completed (or cancelled) scan, measured by the app for the evidence report. */
struct ScanRecord
{
    bool full = false;
    std::string outcome;                         // completed, cancelled, failed
    std::string reason;                          // why it started (SV-R25)
    std::int64_t discovered = 0, analysed = 0, failed = 0, skipped = 0, missing = 0, bytes = 0;
    std::int64_t failedUnchanged = 0, remeasured = 0, queued = 0, workerLimitReductions = 0;
    /** Wall-clock seconds end to end, and the parts (SV-R27): the metadata pass, walking the
        folders, and the analysis stage (decode, measure, write), each summed over all libraries. */
    double wallSeconds = 0, metadataSeconds = 0, discoverySeconds = 0, analysisSeconds = 0;
    /** Process-wide figures: CPU time of the whole app during the scan (interface and audio
        included), and the app's peak resident memory since it started (not the scan's own). */
    double processCpuSeconds = 0, processPeakRssMb = 0;
    int analysisThreads = 0;
};

/** File-change notifications and what came of them (SV-R25). */
struct WatchStats
{
    std::int64_t notifications = 0, ignored = 0, checks = 0, checksWithoutChange = 0, scansStarted = 0;
    std::string lastCheck;                        // the last check's result, without file names
};

/** Browser display choices (SV-R17). Defaults reproduce the approved design. */
struct BrowserPrefs
{
    bool colType = false, colFormat = false, colRate = false, colLibrary = false, colFolder = false;
    int waveformRowSize = 1;        // 1 standard, 2 tall, 3 extra tall (Waveforms view)
    bool rackWaveform = true;       // large waveform in the module rack: the default (D-25, approved); selectable when modules arrive
    bool anyExtraColumn() const { return colType || colFormat || colRate || colLibrary || colFolder; }
};

/** Library Health window sections (SV-R15). */
enum class HealthSection { overview, analysis, decode, unsupported, missing, offline, discovery, duplicates, quality, performance, count };

/** One row in a Library Health list. Paths are for display and Reveal in Finder only; the export
    leaves them out unless the user asks for them. */
struct HealthEntry
{
    std::int64_t sampleId = 0, libraryId = 0;
    std::string file, folder, library, reason, detail, code, extension;
    std::filesystem::path path;
    bool canRetry = false;
    bool acknowledged = false;          // a quality warning you acknowledged (SV-R29)
};

/** One Library Health section, computed on a worker thread (SV-R26). */
struct HealthResult
{
    HealthSection section {};
    std::array<std::int64_t, (std::size_t) HealthSection::count> counts {};
    bool hasCounts = false;
    std::string summary, error;
    std::vector<HealthEntry> entries;
};

/** One audition, broken into stages (SV-R18). Times in milliseconds; -1 = not applicable. */
struct AuditionRecord
{
    // SV-R38: `location` is the storage kind recorded for the library's volume when the audition was
    // requested (internal | external | network | unknown). Closeout: the report uses the storage of
    // the volume that holds the file itself (library::locateSampleFiles), since a file found through
    // a folder link or Finder alias can be on another drive than its library's folder.
    std::string extension, location;
    std::int64_t sampleId = 0, libraryId = 0, volumeId = 0;
    std::string notPlayed;     // for auditions that never reached an audio block: why (closeout)
    double sourceSeconds = -1;
    bool cacheHit = false, progressive = false, limited = false;
    double selectionMs = -1;   // selection event to audition request
    double queueMs = -1;       // request to the loader starting (waiting behind other work)
    double openMs = -1;        // file open, header parse, decoder initialisation
    double firstChunkMs = -1;  // decoding and converting until playback can start
    double handoffMs = -1;     // loader ready to the play command on the interface thread
    double commandToBlockMs = -1;   // play command to the first audio block containing the sound
    double requestToBlockMs = -1;   // audition request to the first audio block (excludes selection handling)
    double totalMs = -1;            // selection to first audio block: selectionMs + requestToBlockMs (authoritative, SV-R36)
};

/** The in-app search benchmark on the user's own database (Help › Run Performance Check). */
struct PerformanceCheck
{
    bool running = false, done = false;
    std::string error;
    std::int64_t samples = 0;
    int runs = 0;
    double seconds = 0, generationSeconds = 0;
    bool scanWasRunning = false;
    std::vector<search::BenchmarkResult> results;
};

struct TreeItem
{
    enum class Kind { heading, library, folder, collection, smart, all } kind = Kind::heading;
    std::string label, iconKey, nodeKind;
    std::int64_t id = 0, libraryId = 0;
    std::string relPath;
    int depth = 0;
    std::int64_t count = -1;
    std::optional<juce::Colour> colour;
    bool collapsed = false, hasChildren = false, offline = false;
    // Organisation sidebar (Stream B, screen 01): a group inside a group is a row, not a heading; a custom
    // icon is drawn from Sonic Vault's stored canonical PNG (never the person's original file).
    bool subgroup = false;
    std::string customIcon;
};

enum class SourceKind { all, folder, collection, smart, favourites, duplicates, missing, review };
struct Source
{
    SourceKind kind = SourceKind::all;
    std::int64_t libraryId = 0, nodeId = 0;
    std::string relPath, label, smartText;
    bool operator== (const Source&) const = default;
};

struct Evidence { std::string label; double confidence = 0; std::string value; juce::Colour colour; };

struct Detail
{
    search::Row row;
    std::string breadcrumb, absolutePath, formatText;
    std::vector<Evidence> categoryEvidence, tempoEvidence;
    std::string categoryResult, tempoResult, tempoAlternative;
    std::optional<double> categoryConfidence;
    std::optional<std::string> warning;
    std::vector<std::pair<std::string, std::string>> measurements;   // Analysis tab
    std::map<std::string, std::string> attributeSource;              // bpm -> user_override, ...
    std::map<std::string, bool> attributeLocked;
    std::vector<std::string> tags;
    std::string notes;
    std::int64_t primaryTaxon = 0;
    std::string primarySlug;                                         // e.g. drums.kick
    std::string status;                                              // analysed, discovered, corrupt, ...
    std::int64_t durationMs = -1;                                    // -1 = not established
    std::string contentType;                                         // effective: yours, else automatic (SV-R13)
    bool contentTypeUser = false;
    std::string contentTypeReason;
    double contentTypeConfidence = 0;          // 1 when set by you; automatic below 0.55 is shown as uncertain (SV-R33)
    std::optional<int> pitchClass;             // SV-R34: resolved pitch class (shown when no root note is established)
    bool referenceLibrary = false;
    std::vector<std::pair<std::string, std::string>> stages;         // stage label -> state (SV-R22)
    /** Stream D (D-51): the suggestions of the Analysis tab (tempo, key, root note, octave check): never applied. */
    struct SuggestionRow { std::string label, value, meta; bool stale = false; };
    std::vector<SuggestionRow> suggestions;
    /** SV-BETA-008: every piece of evidence for a field, each on its own row, with what you can do about it. Nothing
        here is applied until you accept it; a value you set is never replaced. */
    struct ReviewRow
    {
        std::string field, label, value, meta, method;
        std::optional<double> number;            // root_note: MIDI note number; bpm: BPM
        std::optional<std::string> text;         // key
        bool suggestion = false, canAccept = false, rejected = false;
    };
    std::vector<ReviewRow> rootReview, suggestionReview;             // root note; tempo and key
    /** SV-R24: for category, content_type, root_note, bpm and key: whether the value is automatic,
        yours ("manual") or "none" set by you ("cleared"), and what automation would give. */
    std::map<std::string, library::UserFieldState::Mode> fieldMode;
    std::map<std::string, std::string> automaticText;                // "C3, from the name"; empty = none
    std::map<std::string, std::string> acknowledged;                  // warning -> verdict (SV-R29)
};

class AppModel
{
public:
    struct Options
    {
        std::filesystem::path database, peaks;
        bool audio = true;
        bool watchFolders = true;
        /** Start a scan at once when classifications or measurements are from an older version
            (SV-R22); its metadata pass runs first and shows progress. Off for screenshots and tests. */
        bool autoUpdate = true;
        /** Stress tests (SV-R26): without a sound card, a thread renders the audition engine in
            512-frame blocks at 44.1 kHz in real time, so auditions run as they do with a device. */
        bool simulatedAudio = false;
        /** Tests (width stream, D-59): with simulatedAudio, what the device is given, block by block, on the device's thread. */
        std::function<void (const float* const* channels, int numChannels, int frames)> outputTapForTests;
        double simulatedRate = 44100; int simulatedChannels = 2;      // D-62: a device of another rate, or with one channel
        /** Self-tests (SV-BETA-005): MIDI ports without devices, when `audio` is off. Outlives the model. */
        MidiInputBackend* midiForTests = nullptr;
        /** Owner question D-11, option b: the provisional default (owner package Q72, Music Production Protection;
            Stream A, 15 December 2026), and the one switch that reverses it. On: new and changed files get their
            suggestions (tempo, key, root note, octave check) as part of their scan; the existing library only with
            Library > Measure Suggestions or a full rescan; start-up never measures existing files. Off: option a,
            as built by Stream D (start-up and every scan measure every file whose suggestions are missing or
            outdated). Phase 1's re-measurement after a method change is the same either way. */
        bool suggestionsOnRequest = true;
        /** ADR-0041: whether editors may save recipes of schema 1.1. The switch is recipe::writeSchema11, off. Only a self-test in a build made with
            SV_SCHEMA11_SELFTEST, for a library of its own, sets it (check_schema11_off.cmake). */
        bool schema11 = recipe::writeSchema11;
    };
    explicit AppModel (Options);
    /** Why the start-up update (SV-R22) should scan, or empty when nothing is due: classifications or measurements
        from an older version, and, only when `onRequest` (Options::suggestionsOnRequest) is off, missing or outdated suggestions. */
    static std::string startUpUpdateReason (db::Database& catalogue, bool withPeaks, bool onRequest);
    ~AppModel();

    db::Database& database() { jassert (juce::MessageManager::getInstanceWithoutCreating() == nullptr || juce::MessageManager::existsAndIsCurrentThread()); return *db; }
    const library::Vocabulary& vocabulary() const { return *vocab; }

    // ---- the two lists (D-61, docs/architecture/GROUPS-SAVE-ADD-GUI.md) ---------------------------------------
    // There are two sample lists, each with its own source, search words, rows, current row, selection, view and counts.
    // Everything below about browsing, rows and the selection is about ONE of them:
    //  - inside a ListScope, that list. A component that belongs to one list opens a scope at the start of every entry
    //    point (paint, mouse, keys, drops) and again inside every callback it hands out (menus, dialogs, workers);
    //  - outside any scope, reading and choosing rows is about the ACTIVE list: the one a sample was chosen in last. The
    //    inspector, the rack, the audition bar, the keys and the menu bar need no scope for that reason;
    //  - outside any scope, going somewhere (setSource, returnTo, setQueryText, setSearchMode, showSmartQuery,
    //    selectSample) is about the LIBRARY list: only Groups changes what the Groups list shows, with a scope.
    // One selection at a time: choosing a row in one list clears the other's selection. Going to another folder chooses
    // no row, so it leaves a selection in the other list alone, and that list stays active.
    // onResults, onSelection and the other callbacks always run outside any scope, whichever list changed.
    class ListScope
    {
    public:
        ListScope (AppModel& m, ListId list);
        ~ListScope();
        ListScope (const ListScope&) = delete;
        ListScope& operator= (const ListScope&) = delete;
    private:
        AppModel& model;
        std::optional<ListId> before;
    };
    ListId activeList() const { return active; }
    /** The list calls are about now: the scope's, else the active one. */
    ListId currentList() const { return scoped.value_or (active); }
    /** Whether the Groups list is in use. Closed: it is not kept up to date, it has no selection, and the library list is
        the active one. Open again: it lists its folder as it is then. */
    void setGroupsListOpen (bool open);
    bool groupsListOpen() const { return groupsOpen; }
    /** Self-tests: folders with more rows than this are read on a worker at a refresh; how many such reads were taken in, and
        whether one is running. */
    void setLongFolderForTests (int rows) { longFolder = rows; }
    int longFolderReadsTaken() const { return longFolderReads; }
    int longFolderReadsUnchanged() const { return longFolderSame; }     // of those: nothing was made or drawn again
    /** During onResults and onData of a refresh: nothing of the Groups half has changed yet, and it says so itself when it does. */
    bool groupsHalfFollows() const { return belowFollows; }
    bool longFolderReading() const { return lists[1].manualRowsRunning; }

    // ---- browsing ------------------------------------------------------------------------------
    void setQueryText (const juce::String& text);
    /** Screen 06: the searches of this session, newest first (kept in memory, at most 8). */
    const std::vector<juce::String>& recentSearches() const { return recent; }
    void noteRecentSearch (const juce::String& text);
    juce::String queryText() const { return list().text; }
    const std::vector<search::Chip>& chips() const { return list().typed.chips; }
    // SV-BETA-013 (workstream C): how the search field is read (search::parseTyped), and offline files.
    search::TypedMode searchMode() const { return list().typedOptions.mode; }
    void setSearchMode (search::TypedMode m) { const ListScope here (*this, scoped.value_or (ListId::library)); list().typedOptions.mode = m; list().typedOptions.removed.clear(); runQuery(); }
    /** Removes one automatic filter: its words are searched as plain text until the field is emptied. */
    void removeChip (const std::string& id) { const ListScope here (*this, scoped.value_or (ListId::library)); list().typedOptions.removed.insert (id); runQuery(); }
    bool offlineHidden() const { return list().hideOffline; }
    void setOfflineHidden (bool on) { const ListScope here (*this, scoped.value_or (ListId::library)); list().hideOffline = on; runQuery(); }
    /** What is typed, as it was read (a smart folder's own rules are not in it). */
    const search::ParsedQuery& typedQuery() const { return list().typed; }
    void setSource (const Source& s);
    const Source& source() const { return list().src; }
    /** SV-R43: the search scope, as the scope selector and the browser show it. */
    struct ScopeChoice { std::string label; Source source; bool enabled = true, current = false; };
    /** "All libraries", the library and the folder in context (the selected sidebar entry, else the
        selected sample's), and the current source when it is something else (a collection, Favourites). */
    std::vector<ScopeChoice> scopeChoices();
    std::string scopeLabel() const;
    std::int64_t allSamplesCount();   // indexed files in enabled libraries (the All Samples entry)
    void setView (View v) { list().view = v; notify (onResults); }
    View currentView() const { return list().view; }
    std::int64_t resultCount() const { return list().total; }
    /** Screen 07 (and 01): a collection, or a folder or project without sub-folders, is listed in its saved
        manual order when no search words narrow it. */
    /** What a row of the saved order is (screen 07): a catalogue sample, a virtual sample (Stream C's
        recipe; `links` > 1 = referenced from that many places, D-09), or a reference from a restored backup
        that matched no sample yet (kept, matched when its file returns; `where` = library and folder). The
        last two are not catalogue samples: their row id is negative, and selecting one auditions nothing. */
    struct ManualRow
    {
        using Kind = RowKind;                       // Selection.h
        Kind kind = Kind::original;
        int links = 1;
        std::string where;
    };
    struct ManualOrder
    {
        std::int64_t node = 0;
        bool collection = false;
        std::vector<std::int64_t> itemIds;          // collection_items ids, parallel to the listed rows (0 for pending rows)
        std::vector<ManualRow> rows;                // parallel to the listed rows
        int originals = 0, virtualItems = 0, pendingItems = 0, linkedItems = 0, offlineItems = 0;
        std::vector<std::string> offlineLibraries;
        std::vector<std::string> path;              // the containing nodes, top level first
        std::string name, kindWord;
        std::optional<std::string> description, colour;
        std::optional<virt::IconRef> icon;
    };
    /** The listed row's kind in the saved order or its sorted view (screen 07 deviation 8, Stream B: the sorted
        view lists the same rows), or nothing outside them. */
    const ManualRow* manualRow (int index) const
    {
        const auto& m = list().manual;
        if (! m || index < 0 || index >= (int) m->rows.size()) return nullptr;
        return &m->rows[(std::size_t) index];
    }
    /** Whether the browsed organisation node is a collection (not a folder or project): asked of the Organiser when
        the source is set, so it does not depend on which sidebar rows are visible (screen 07 deviation 4). */
    bool sourceIsCollection() const { return list().srcIsCollection; }
    bool manualOrder() const { return list().manual.has_value() && list().manualView; }
    const std::optional<ManualOrder>& manualInfo() const { return list().manual; }
    /** "Order: Manual" or a sorted view (by name) that leaves the saved order unchanged. */
    void setManualView (bool on) { list().manualView = on; runQuery(); }
    bool manualViewOn() const { return list().manualView; }
    /** What a listed row of a saved order (or its sorted view) is, however the list is made again meanwhile: its row id
        and its kind together (a virtual sample and a reference not found can have the same negative row id). A row
        drag holds these, not row indices (Stream 1, D-53). */
    using RowIdentity = gui::RowIdentity;           // Selection.h
    std::optional<RowIdentity> manualIdentity (int index) const
    {
        const auto& l = list();
        if (! l.manual || index < 0 || index >= (int) l.manualRows.size() || index >= (int) l.manual->rows.size()) return std::nullopt;
        return RowIdentity { l.manualRows[(std::size_t) index].id, l.manual->rows[(std::size_t) index].kind };
    }
    /** The row's index now, or -1 when it is no longer listed. */
    int manualIndexOf (const RowIdentity& row) const
    {
        const auto& l = list();
        if (! l.manual) return -1;
        for (std::size_t i = 0; i < l.manualRows.size() && i < l.manual->rows.size(); ++i)
            if (l.manualRows[i].id == row.id && l.manual->rows[i].kind == row.kind) return (int) i;
        return -1;
    }
    /** Moves the row at `from` to index `to` in the saved order (one undo step). */
    void moveManualItem (int from, int to);
    /** A smart folder matching Any is being evaluated on a worker (SV-R26): the count is not known yet. */
    bool resultsPending() const { return list().smartPending; }
    /** Samples in the Review queue (as the Review list shows them), counted when data changes, on a
        worker (SV-R26): the last count until a new one arrives; -1 before the first. */
    std::int64_t reviewCount() const { return reviewTotal; }
    const search::Row* row (int index);
    // ---- selection (SV-BETA-022, D-57; Selection.h) --------------------------------------------------------
    // Two things, kept apart. The SELECTION is what the person chose: identities, never row numbers, so it stays the same
    // samples when the list is searched, sorted, shown in another view, or made again by a scan or an edit. Every command
    // on "the selection" (batch edits, adding to a collection, export, drag, the pack builder) asks selection(),
    // selectedSampleIds() or selectedVirtualIds(), never a row number. The CURRENT ROW (selectedIndex, selectedId,
    // selectedVirtualId) is the one row the inspector, the module rack and the audition bar show. It is the row chosen
    // last while that is listed; when nothing chosen is listed it is the first result, as in Phase 1, which the person
    // has not chosen: it is drawn with an outline only and no command on the selection touches it.
    // Browsing something else (setSource) clears the selection; a search, a sort, a view or a refresh does not.
    int selectedIndex() const { return list().selected; }
    std::optional<std::int64_t> selectedId();
    /** What the person chose last in the list the information follows: a sample or a folder. The information opens the Folder tab
        for a folder and leaves it for a sample; a row that is current by itself, a refresh or an undo is no choice. */
    struct Choice { std::uint64_t serial = 0; bool folder = false; };
    Choice lastChoice() const { return choice; }
    void folderChosenAgain();                        // the folder that is shown already was clicked
    /** A click or an arrow key: this row alone, current and chosen. `chosen` false: the app goes to the row by itself (Play in order), so the information keeps its tab. */
    void select (int index, bool audition, bool chosen = true);
    /** Command-click: adds the row to the selection or takes it out. Never plays. */
    void toggleSelected (int index);
    /** Shift-click: from the last row clicked without Shift to this one, both included, as they are listed. Never plays. */
    void selectRangeTo (int index);
    /** Command-A: every row of the results, listed on screen or not. */
    void selectAll();
    /** Escape: nothing chosen and no current row. */
    void clearSelection();
    /** Takes rows out of the selection (the pack builder's list). */
    void deselect (const std::vector<RowIdentity>& rows);
    const SelectionSet& selection() const { return list().chosen; }
    /** Goes back to something browsed earlier with what was selected there (the tabs): as setSource, and the selection is
        `kept` instead of nothing. */
    void returnTo (const Source& s, SelectionSet kept);
    /** The identity of a listed row, or nothing outside the results. */
    std::optional<RowIdentity> identityAt (int index);
    /** That row is still in the library, and is the sample it was when it was chosen (SV-ENG-005). */
    bool stillThere (const RowIdentity& r);
    bool isSelected (int index) { const auto r = identityAt (index); return r && list().chosen.contains (*r); }
    /** The chosen catalogue samples that are still in the library, in the order they were chosen (a range in list order). */
    std::vector<std::int64_t> selectedSampleIds();
    /** The chosen virtual samples (virtual_samples.id), in the same order. */
    std::vector<std::int64_t> selectedVirtualIds() const;
    /** How many chosen rows the results do not list (a search hides them): counted with the results, -1 while not known. */
    std::int64_t selectionNotShown() const { return list().chosen.empty() ? 0 : list().notShown; }
    // ---- one edit of several samples: one transaction, one Edit > Undo step. False (with the reason in the status line)
    // when it could not be saved; then no sample was changed. Samples of the ids that no longer exist are left out.
    bool setRatings (const std::vector<std::int64_t>& ids, int stars);
    bool setFavourites (const std::vector<std::int64_t>& ids, bool favourite);
    bool setPrimaryCategories (const std::vector<std::int64_t>& ids, std::int64_t taxonId);
    /** Adds the tag to each, or removes it; each sample's other tags stay. */
    bool addTagTo (const std::vector<std::int64_t>& ids, const std::string& tag);
    bool removeTagFrom (const std::vector<std::int64_t>& ids, const std::string& tag);
    /** Every tag at least one of the samples has, by name. */
    std::vector<std::string> tagsOf (const std::vector<std::int64_t>& ids);
    bool selectBySubstring (const std::string& nameFragment);
    void refresh (bool keepSelection = true);
    std::string resultSummary() const;

    // ---- sidebar ---------------------------------------------------------------------------------
    const std::vector<TreeItem>& tree();
    /** D-61: Groups has its own tree below the Sidebar (GroupsPanel), and collections, smart folders, projects and loose
        folders are in the bar of the Collections tab: tree() then has only All Samples, Recently deleted and Libraries. The one
        switch between the two arrangements; the main window sets it (MainComponent::setGroupsArea). Off: the rows of 3e40c8d6. */
    void setGroupsBelow (bool on) { if (groupsApart != on) { groupsApart = on; treeDirty = nodesDirty = true; } }
    bool groupsBelow() const { return groupsApart; }
    /** The rows of an area (sv/virtual/Destinations.h), closed branches included; made when first asked for after a change. */
    const std::vector<virt::AreaRow>& areaRows (virt::Area area);
    /** Another number whenever tree(), areaRows() or a node's count may have changed. */
    std::uint64_t treeVersion() { (void) tree(); return treeBuilt; }
    /** Goes up only when dividers, folders, collections or their order, names, pictures or open state may have changed: not
        with every count or refresh, as treeVersion does. What draws nodes alone (areaRows) follows this one. */
    std::uint64_t organisationVersion() { if (nodesDirty) { nodesDirty = false; ++nodesRead; } return nodesRead; }
    /** Samples in the node and everything in it, as the worker counted last; -1 when it has not (dividers have none). */
    std::int64_t nodeCount (std::int64_t node) const { const auto c = nodeCounts.nodes.find (node); return c == nodeCounts.nodes.end() ? -1 : c->second; }
    void toggleCollapsed (const TreeItem& item);
    /** The organisation sidebar of the approved screens (D-34, screen 01): on in the application; off for
        the Phase 1 screenshot baselines, which stay as approved until the owner approves new ones. */
    void setOrganisationSidebar (bool on) { organisationUi = on; treeDirty = true; sidebarCountsWanted = true; }
    bool organisationSidebar() const { return organisationUi; }
    /** Where custom icons are stored (<icons>/<sha256>.png, Sonic Vault's canonical re-encodings). */
    void setIconFolder (std::filesystem::path folder) { icons = std::move (folder); treeDirty = nodesDirty = true; }
    const std::filesystem::path& iconFolder() const { return icons; }
    /** The "+" of a group heading: a new node of this kind inside the group, named "New <kind>"; one undo step. */
    std::optional<std::int64_t> createNode (std::optional<std::int64_t> parentGroup, virt::NodeKind kind);   // nothing: the top level (SV-BETA-001)
    /** Where something that is not a group goes when it is made at the top level: before the first group. The rows of a
        top-level group start at the left like the top level's own, so a collection after a group looks as if it were in it. */
    std::optional<std::size_t> topLevelPosition();
    /** Screen 05 (D-38): a new smart folder with these rules, colour and icon (icons row id), one undo step (D-51).
        Returns its id, or nothing with the Organiser's reason in `error`. */
    std::optional<std::int64_t> createSmartFolder (const std::string& name, std::optional<std::int64_t> parent, const search::SmartQuery& q,
                                                   const std::optional<std::string>& colour, std::string& error,
                                                   std::optional<std::int64_t> iconId = std::nullopt);
    /** Screen 05, editing: the rules, name, place, colour and (when `setIcon`) icon that changed, one undo step (D-51). */
    bool updateSmartFolder (std::int64_t id, const std::string& name, std::optional<std::int64_t> parent, const search::SmartQuery& q,
                            const std::optional<std::string>& colour, std::string& error,
                            bool setIcon = false, std::optional<std::int64_t> iconId = std::nullopt);
    /** Runs one organisation change through the undo history (one step), then refreshes the sidebar and
        the browser. A refusal is shown in the status line, prefixed with `what`; returns whether it was done. */
    bool organise (const std::string& what, const std::function<sv::Result<void>()>& change);
    /** The catalogue's sample at this absolute path (a file inside a registered library), if any. Screen 04:
        files dragged from the browser or the Finder onto a folder become references to these samples. */
    std::optional<std::int64_t> sampleIdForPath (const std::filesystem::path& file);
    /** "Open as search" (screen 05): lists what these rules give, without making a smart folder. */
    void showSmartQuery (const search::SmartQuery& q, const std::string& label);
    const std::filesystem::path& databaseFile() const { return opts.database; }
    /** Runs a job on a worker thread with its own read-only connection to the library database, which it
        is given: database() is for the message thread only (it asserts so). The application waits for the
        job on exit, so a long job should stop early (search::QueryInterrupt). */
    void startBackgroundJob (std::function<void (db::Database&)> job);
    /** Screenshots and measurements only: sidebar counts and Any folders are made at once, on the calling thread. */
    void setSynchronousCounts (bool on) { synchronousCounts = on; nodeCountsWanted = true; treeDirty = true; setCountsOnCallingThread (on); }   // and the Review badge's (stream A)
    bool synchronousWork() const { return synchronousCounts; }

    // ---- screen 08 on the organisation worker (SV-R26) -------------------------------------------------
    /** Where the running backup, check or restore is: written by the worker, read by the dialogue's timer.
        stage: -1 none, 0 checking, then RestoreProgress::Stage + 1; done and total count references. */
    struct OrganisationJobProgress { std::atomic<int> stage { -1 }; std::atomic<std::size_t> done { 0 }, total { 0 }; };
    const OrganisationJobProgress& organisationJobProgress() const { return *jobProgress; }
    bool organisationJobRunning() const { return organisationJob; }
    /** SV-R26 (stream A, 14 December 2026): while an organisation job runs on the worker (a backup check,
        restore or backup, or a large undo or redo), the library is not changed from the interface. A
        restore or large step holds the write lock for seconds in one transaction, and an interface write
        would wait for it on the message thread (up to the 5 s busy timeout). So every interface write
        (organisation, metadata, sidebar folds, libraries, Library Health decisions, the editor's Save) is
        refused with this reason meanwhile. Nothing while no job runs. */
    std::optional<std::string> writesBlocked() const;
    /** Reads, checks and matches a backup on the worker (its own read-only connection); `done` runs on
        the message thread, unless the model has gone. */
    void checkBackupLater (std::filesystem::path file, std::function<void (sv::Result<virt::RestorePlan>)> done);
    /** Restores on the worker (its own connection), with progress and cancelOrganisationJob(). On the
        message thread afterwards: the restore's undo step joins Edit > Undo (UndoSession::adoptOrganisationStep),
        the sidebar and browser refresh, then `done` runs. While it runs, organisation edits and undo are
        refused with a message (the worker holds the write lock). */
    void restoreLater (std::shared_ptr<const virt::RestorePlan> plan, virt::RestoreOptions options, std::function<void (sv::Result<virt::RestoreReport>)> done);
    /** Writes a backup on the worker (its own read-only connection); `done` runs on the message thread. */
    void backupLater (std::filesystem::path file, virt::BackupOptions options, std::function<void (sv::Result<void>)> done);
    /** Asks a running check or restore to stop (a restore stops only before its undo step is recorded). */
    void cancelOrganisationJob() { if (worker) worker->cancel(); }
    /** The organisation sidebar's counts (made on a worker; see nodeCounts). -1: not counted yet. */
    struct SidebarCounts
    {
        std::map<std::int64_t, std::int64_t> nodes, libraries, folders;
        std::int64_t all = -1;
    };
    void rebuildTree() { treeDirty = nodesDirty = true; }
    /** SV-R26 (Stream A, 14 December 2026): the Review badge and the sidebar's numbers are counted on a
        worker with its own read-only connection; the interface shows the last counts until new ones
        arrive. One count runs at a time; data that changes meanwhile is counted again when it ends; closing
        stops it. Screenshots and measurements only: counted at once, on the calling thread. */
    void setCountsOnCallingThread (bool on) { countsInline = on; sidebarCountsWanted = reviewCountWanted = true; treeDirty = true; }
    /** For the self-test: counts made on the message thread (only allowed with setCountsOnCallingThread),
        counts that arrived from the worker, and whether one is running or asked for. */
    int countsMadeOnMessageThread() const { return inlineCountRuns; }
    int countsArrivedFromWorker() const { return workerCountRuns; }
    /** SV-R26: result counts (a refresh's count of the browser's results) that arrived from the worker. */
    int resultCountsArrived() const { return resultCountRuns; }
    bool countsBusy() const { return groupsRefreshPosted || lists[1].manualRowsRunning || countsRunning || sidebarCountsWanted || reviewCountWanted || lists[0].resultCountRunning || lists[0].resultCountWanted || lists[1].resultCountRunning || lists[1].resultCountWanted; }
    /** The browser's current query (for the self-test's direct count). */
    const search::Query& currentQuery() const { return list().parsed.query; }

    // ---- details and edits -------------------------------------------------------------------
    Detail detail (std::int64_t id);
    /** SV-R44: the path to open a sample by (through the target of a Finder alias it was found
        through), from the database only (library::SamplePaths). */
    std::filesystem::path absolutePath (std::int64_t id);
    /** SV-R44: where the sample is, whether it can be opened now and why not. Database only. */
    library::SamplePath samplePath (std::int64_t id);
    /** SV-R32, SV-R37: the waveform levels of a row, from memory only; when not there yet, queues
        their generation (off this thread) and returns null. Never reads the disk or decodes, so it
        is safe in paint. Priority: the large display above the browser rows. */
    std::shared_ptr<const waveform::Levels> waveform (const search::Row& row, int priority);
    waveform::Counters waveformCounters() const { return waveforms ? waveforms->counters() : waveform::Counters(); }
    /** Renderings and self-tests: waits until every queued waveform is made (or the timeout). */
    bool waitForWaveforms (int timeoutMs) { return ! waveforms || waveforms->waitIdle (std::chrono::milliseconds (timeoutMs)); }
    std::string waveformFailure (const search::Row& row);
    // ---- the waveform of an edited sample (D-61): of its rendered sound, never of its original ------------------------
    /** From memory only; when it is not there, the render is asked for (waveform::Service: one at a time, below everything heard)
        and `note` says so, or says in plain words why there is none. */
    struct EditedWave { std::shared_ptr<const waveform::Levels> levels; std::string note; };
    EditedWave editedWaveform (const search::Row& row, int priority);
    /** The edited samples whose waveforms are in view in the list in scope, asked for or not; renders for others are dropped.
        Said at every paint, and with nothing when the list goes out of view. */
    void editedInView (const std::vector<std::int64_t>& virtualIds);
    void editedInStrip (std::optional<std::int64_t> virtualId);
    /** The original's file name, for "Edited from ...". */
    std::string editedFrom (std::int64_t virtualId);
    /** A sample editor saved a version, which is no organisation step: the lists read their rows again. */
    void editedSamplesChanged() { afterOrganisationChange(); }
    /** D-63 (stream I): the name typed for a row just made (UndoSession::nameNew). */
    bool nameNewNode (virt::NodeId node, const std::string& name) { return organise ("Could not rename it", [&] { return undoSession->nameNew (node, name); }); }
    std::uint64_t changes() const { return editSerial; }     // D-63 (stream I): goes up with every edit and organisation change, undone and redone ones too
    /** D-63 (stream I): the person removes a library. Editors of its samples with something unsaved ask first; `then (false)`: not now. */
    std::function<void (std::int64_t library, std::function<void (bool)> then)> beforeLibraryGoes;
    void setRating (std::int64_t id, int stars);
    void toggleFavourite (std::int64_t id);
    void setUserNumber (std::int64_t id, const std::string& key, std::optional<double> value);
    void setUserText (std::int64_t id, const std::string& key, std::optional<std::string> value);
    void setPrimaryCategory (std::int64_t id, std::int64_t taxonId);
    void setTags (std::int64_t id, const std::vector<std::string>& tags);
    void setNotes (std::int64_t id, const std::string& notes);
    /** SV-R24: the automatic value again (category, content_type, root_note, bpm, key). */
    void resetField (std::int64_t id, const std::string& field);
    /** SV-R24: "none, set by you" (category, root_note, bpm, key). */
    /** SV-BETA-008: accept makes the row's value yours (one undo step); reject records the answer, changing no value. */
    /** Shown in the status line until the next edit. */
    void sayInStatusLine (std::string text) { editError = std::move (text); notify (onStatus); }
    void acceptReview (std::int64_t id, const Detail::ReviewRow& row);
    void rejectReview (std::int64_t id, const Detail::ReviewRow& row);
    void clearField (std::int64_t id, const std::string& field);
    /** One Edit > Undo for metadata edits (SV-R24, kept for the session) and organisation steps (F-06
        journal), newest first. Only this session's steps: `while (canUndo()) undo();` never reaches
        organisation changes from earlier sessions (design/organisation/proposals/toggle-collapsed.md). */
    bool canUndo() const { return undoSession->canUndo(); }
    bool canRedo() const { return undoSession->canRedo(); }
    std::string undoLabel() const { return undoSession->undoLabel(); }
    std::string redoLabel() const { return undoSession->redoLabel(); }
    void undo();
    void redo();
    /** Organisation steps from earlier sessions (journal), offered separately (Edit menu, GUI work). */
    bool canUndoEarlier() const { return undoSession->canUndoEarlier(); }
    std::string undoEarlierLabel() const { return undoSession->undoEarlierLabel(); }
    void undoEarlier();
    /** SV-ENG-047: slices that Undo took back and that only Redo brings back; empty when there are none or it cannot be read. */
    std::vector<virt::UndoneSlices> undoneSlices();
    /** All of them (Quit), or those of one edited sample (closing its editor). Nothing on success, else why nothing was changed. */
    std::optional<std::string> restoreUndoneSlices (std::optional<std::int64_t> onlyFor = std::nullopt);
    /** The organisation model (Stream B): every organisation change, collapse included, goes through it. */
    virt::Organiser& organisation() { return *organiser; }
    /** SV-R29: acknowledge (or withdraw) a quality warning for files; measurements are kept. */
    void acknowledgeWarnings (const std::vector<std::int64_t>& ids, const std::string& warning, const std::string& verdict);
    void removeAcknowledgements (const std::vector<std::int64_t>& ids, const std::string& warning);
    std::vector<library::Term> categoryChoices() const;

    // ---- libraries and scanning --------------------------------------------------------------
    BrowserPrefs prefs;
    std::int64_t addLibrary (const std::filesystem::path& folder, const std::string& purpose = "samples");
    /** D-59: several folders at once (library::addFolders): one result per folder, in order, and one scan for all that
        were added, after the scan that runs now, if one does (addLibrary too). */
    std::vector<library::FolderResult> addLibraries (const std::vector<std::filesystem::path>& folders, const std::string& purpose = "samples");
    /** Starts a scan unless one is running. `reason` is recorded with the scan (SV-R25). */
    void rescan (bool full, std::int64_t libraryId = 0, const std::string& reason = "requested");
    /** D-11 (Library > Measure Suggestions): a scan of every library whose suggestion pass measures every file whose
        suggestions are missing or outdated. Nothing when a scan runs (the menu item is then unavailable). */
    void measureSuggestions();
    /** Analyse Selected Samples (D-57 section 5): the same measurement for these samples only, on the scanner's workers.
        Suggestions are stored as evidence; no value changes. Refused, with the reason, while a scan runs. */
    void measureSamples (const std::vector<std::int64_t>& ids);
    /** The measurement running now or just ended, of either command (MeasurePanel shows it). */
    struct Measuring
    {
        bool running = false, cancelling = false, waiting = false;       // waiting: the scan before it (new files) still runs
        std::int64_t done = 0, total = 0;
        std::uint64_t serial = 0;                                        // another run, another number; 0 = none yet
        std::string summary;                                             // when it has ended
        std::vector<std::string> skipped;                                // "name: reason"
    };
    Measuring measuring() const;
    /** Whether suggestions wait for Measure Suggestions (Options::suggestionsOnRequest). */
    bool suggestionsOnRequest() const { return opts.suggestionsOnRequest; }
    bool schema11() const { return opts.schema11; }
    /** Files whose suggestions are missing or outdated, in enabled libraries (for the menu and the self-test). */
    std::int64_t unmeasuredSuggestionCount();
    // ---- library management (SV-R19); none of these touches audio files -------------------------
    void renameLibrary (std::int64_t id, const std::string& name);
    void setLibraryEnabled (std::int64_t id, bool enabled);
    void setLibraryPurpose (std::int64_t id, const std::string& purpose);
    library::LibraryImpact libraryImpact (std::int64_t id);
    void removeLibrary (std::int64_t id);
    library::RelocationCheck relocateLibrary (std::int64_t id, const std::filesystem::path& root, bool apply);
    void rescanLibrary (std::int64_t id, bool full);
    void cancelScan();
    std::optional<library::LibraryRow> libraryInfo (std::int64_t id);
    /** The libraries as the interface shows them, without touching the disk (SV-R26, Stream A, 14 December
        2026): `online` is the last disk check's, made on a worker (checkLibrariesLater) at each sidebar
        rebuild; before the first, the recorded state. A sleeping or slow drive never holds up the interface. */
    std::vector<library::LibraryRow> libraries() const;
    /** For the self-test: disk checks of the libraries' roots that arrived from the worker, whether one is
        running or asked for, and how long the last one took there. */
    int libraryChecksArrived() const { return libraryCheckRuns; }
    bool libraryCheckBusy() const { return libraryCheckRunning || libraryCheckWanted; }
    double lastLibraryCheckMs() const { return libraryCheckMs; }
    /** Marks files for analysis again and starts an incremental scan (Health window "Retry"). */
    void retryAnalysis (const std::vector<std::int64_t>& sampleIds);
    /** Every file that could not be decoded or was not analysed is tried again (SV-R14). Returns how many. */
    std::int64_t retryAllFailed();
    /** -1 when no scan runs, 0 when all libraries are being scanned, else the library being scanned. */
    std::int64_t scanningLibrary() const { return scanRunning() ? scanLibraryId : -1; }
    /** Per-stage states of one file, and counts over the library (SV-R16, SV-R22). */
    std::vector<library::StageStatus> stageStatuses (std::int64_t sampleId);
    std::vector<library::StageCounts> stageCounts();
    void setUserContentType (std::int64_t sampleId, std::optional<std::string> type);
    void pauseAnalysis (bool pause);
    bool analysisPaused() const { return paused; }
    bool scanRunning() const { return scanner && scanner->running(); }
    std::string statusText() const;
    std::string healthText();
    /** DC offset levels (round 4, Q2): provisional thresholds, set in Preferences. */
    analysis::DcThresholds dcThresholds;
    // ---- Library Health window (SV-R15) --------------------------------------------------------
    static const char* healthSectionName (HealthSection s);
    /** Entries per section (-1 where a section is not a list). */
    std::array<std::int64_t, (std::size_t) HealthSection::count> healthCounts();
    /** Up to `limit` entries whose file, folder, library, reason or detail contains `filter`. */
    std::vector<HealthEntry> healthEntries (HealthSection s, const std::string& filter, std::size_t limit = 5000);
    /** What the section means, its counts by reason, and what to do about it. No file names. */
    std::string healthSummary (HealthSection s);
    /** Markdown for Export. Counts and reasons only, unless `includeNames` (library-relative paths). */
    std::string healthExport (bool includeNames);
    /** The same queries on a worker thread with its own connection; `done` runs on the message
        thread (SV-R26: the window never queries on the message thread). */
    /** ackFilter (quality section, SV-R29): 0 warnings not acknowledged, 1 acknowledged, 2 all. */
    void healthAsync (HealthSection s, const std::string& filter, std::size_t limit, bool withCounts, std::function<void (HealthResult)> done, int ackFilter = 0);
    void healthExportAsync (bool includeNames, std::function<void (std::string text, std::string error)> done);
    std::string healthPerformanceText();
    void poll();     // ~30 Hz from the UI timer
    /** Measurements for the Phase 1 exit criteria (also written to the log). */
    std::string measurementsText() const;
    /** For the reports (D-62): the output device, its channels and rate, and what played last. Names no file. */
    std::string soundText() const;
    /** How many channels the sound output uses: 0 when none is open. One gets (L + R) / 2 (ADR-0039). */
    int outputChannels() const;
    /** Tests: the simulated device goes on with another number of channels, as a real one may while a sound plays. */
    void setSimulatedChannelsForTests (int n) { simulatedChannels = n; }

    // ---- evidence (Help menu) -----------------------------------------------------------------
    /** Runs the search benchmark on a separate read-only connection; `done` is called on the message thread. */
    void startPerformanceCheck (std::function<void()> done);
    /** The Phase 1 exit benchmark: generates 100,000 synthetic rows in a temporary database in the
        cache folder, runs the same search benchmark (50 runs per query), then deletes the database.
        The user's library is not touched. */
    void startSyntheticBenchmark (std::function<void()> done);
    const PerformanceCheck& performanceCheck() const { return perf; }
    const PerformanceCheck& syntheticBenchmark() const { return synth; }
    bool benchmarkRunning() const { return perf.running || synth.running; }
    const std::vector<ScanRecord>& scanRecords() const { return scans; }
    const WatchStats& watchStats() const { return watch; }
    /** The evidence report (Markdown and JSON). It contains counts and timings only: no file names,
        folder names or paths. */
    std::string evidenceMarkdown (const json::Value* precomputedLibrary = nullptr);
    std::string evidenceJson (const json::Value* precomputedLibrary = nullptr);
    /** The report with its library counts queried on a worker thread (SV-R26); `done` runs on the
        message thread. */
    void reportAsync (std::function<void (std::string markdown, std::string json, std::string error)> done);
    /** Where the report may be written: the Desktop, unless that is inside a registered library
        (sources are read-only), in which case the app data folder. */
    std::filesystem::path evidenceFolder();

    // ---- audition ------------------------------------------------------------------------------
    void auditionSelected();
    void togglePlay();
    void stop();
    /** D-62 (SV-BETA-002): the sounds of the lists, of Play in order, of the Similar tab and of the duplicate review end: what sounds, and what
        is still being loaded or rendered. The sample editor calls it when a person comes to it; an editor's own sound goes on. */
    void stopBrowserSound();
    /** An editor opens, or an open one is asked for (lead, D-62): every sound ends, also another editor's, its keys, and one it is still rendering. */
    void stopEverySound() { ++soundStops; stopBrowserSound(); engine.allNotesOff(); stop(); }
    std::uint64_t everySoundStops() const { return soundStops; }
    /** How often that has happened (Play in order ends with it). */
    std::uint64_t browserStops() const { return browserSerial; }
    /** While an editor covers the lists, the strip below it plays that editor's sound, not the original that is chosen behind it (Main.cpp).
        toggle: Play, or Stop when something sounds; else Stop. False: no editor there. */
    std::function<bool (bool toggle)> editorTransport;
    /** The strip's Stop. */
    void stopPressed() { if (! editorTransport || ! editorTransport (false)) stop(); }
    /** What was given to the engine last, in words, for the health report. */
    const std::string& playedLast() const { return lastPlayed; }
    void setLoop (bool l) { loop = l; engine.setLoop (l); notify (onTransport); }
    bool looping() const { return loop; }
    void setVolume (float v) { volume = v; engine.setVolume (v); }
    float getVolume() const { return volume; }
    bool playing() const { return engine.isPlaying(); }
    /** The sample editor (E-6): clips it makes on a worker (the processed render, or the original as
        decoded) play on the same real-time engine, which only reads them (rule 3). */
    double auditionDeviceRate() const { return engine.deviceRate(); }
    /** E-6 (the sample editor's decoding and audition renders): runs `job` on a worker thread, as the
        other background jobs; the app waits for it on exit, so a job should stop early when asked.
        What it posts back to the message thread checks aliveFlag() before using the model. */
    void startWorker (std::function<void()> job, bool urgent = false)      // urgent: something to be heard or edited; the waveforms of edited samples wait for it
    {
        if (urgent)
        {
            struct Held
            {
                std::shared_ptr<std::atomic<int>> n;
                explicit Held (std::shared_ptr<std::atomic<int>> c) : n (std::move (c)) { ++*n; }
                ~Held() { --*n; }
            };
            job = [held = std::make_shared<Held> (urgentJobs), run = std::move (job)]() mutable { run(); run = nullptr; held.reset(); };
        }
        // jobs that have ended are dropped first (a virtual sample's audition starts one per render)
        background.erase (std::remove_if (background.begin(), background.end(), [] (const std::future<void>& f)
                          { return f.valid() && f.wait_for (std::chrono::seconds (0)) == std::future_status::ready; }), background.end());
        background.push_back (std::async (std::launch::async, std::move (job)));
    }
    void startUrgent (std::function<void()> job) { startWorker (std::move (job), true); }
    std::shared_ptr<const std::atomic<bool>> aliveFlag() const { return alive; }
    bool canAudition() const { return audioAvailable(); }
    // D-74 (Review 13, ruling 7): the engine gets a sound at four places only, here and in playBrowserClip, and each needs a LoudGuard::Pass: the question before a very
    // loud sound cannot be passed by. A source check looks for a fifth place (tests/streams/editor/tools/check_sound_doors.cmake).
    void playEditorClip (const editor::LoudGuard::Pass& pass, bool loopIt, std::int64_t startFrame = 0, const char* what = "an export preview")   // startFrame: Stream F hook (D-51), the previews' A/B switch
    {
        if (! audioAvailable()) return;
        dropPendingBrowserSounds();                              // one that is still being loaded must not replace it
        browserSounds = false;
        lastPlayed = what;
        engine.play (pass.clip(), loopIt, startFrame);
        notify (onTransport);
    }
    /** ADR-0038, ADR-0042: another render of what plays takes over at its place, which the audio thread finds itself (AuditionEngine::exchangeAtPlace).
        `another`: not the same sound with another level or colour, but another pitch, crop or side: as playEditorClip, it wins over a browser sound still loading. */
    void exchangeEditorClip (const editor::LoudGuard::Pass& pass, bool loopIt, engine::AuditionEngine::Place place, engine::AuditionEngine::Curve curve, bool another, const char* what)
    {
        if (! audioAvailable()) return;
        if (another) { dropPendingBrowserSounds(); browserSounds = false; }
        lastPlayed = what;
        engine.exchangeAtPlace (pass.clip(), loopIt, place, curve);
        notify (onTransport);
    }
    /** P-11 (GUI-DEVIATIONS K-1, K-2): the editor's keyboard plays on the engine's note voices, beside the
        single sound above (which these never stop or replace): `key` is the caller's (one voice per key),
        `gain` linear (AuditionEngine::velocityGain). False when there is no output or the clip is refused. */
    bool playEditorNote (int key, const editor::LoudGuard::Pass& pass, float gain, bool loopIt, const char* what)
    {
        dropPendingBrowserSounds();
        lastPlayed = what;
        return audioAvailable() && engine.noteOn (key, pass.clip(), gain, loopIt);
    }
    /** What left the app since it started or the last Clear (the Output line). */
    engine::OutputReport outputReport() const { return engine.outputReport(); }
    void clearOutputReport() { engine.clearOutputReport(); }
    /** How many sounds of the lists were given to the engine (Play in order: whether the one asked about was started). */
    std::uint64_t listSoundsGiven() const { return listSounds; }
    /** A float file chosen in a list is being measured before it may be heard: the status says so, and Stop, Space or another choice takes it back. */
    bool measuringSound() const { return measuringPeak; }
    /** A sound played from the lists, an original or an edited one, that is very loud waits here; the main window asks (onLoudInList), and answers with the gate's playAnyway() or cancel(). */
    editor::SoundGate& listGate() { return listsGate; }
    std::function<void (const std::string& name, const engine::ClipLevel&)> onLoudInList;
    std::function<void()> onLoudInListWithdrawn;
    void releaseEditorNote (int key) { engine.noteOff (key); }

    // ---- virtual samples in a folder's or collection's saved order (doc 10; integration-work/A-virtual) ----
    /** The virtual sample of the selected row when it is a virtual item of a saved order (screen 07). */
    std::optional<std::int64_t> selectedVirtualId();
    /** The original a virtual sample is made from (its source), or nothing when it does not exist. */
    std::optional<std::int64_t> virtualSampleSource (std::int64_t virtualId);
    /** Adds virtual samples to a folder or collection as one organisation step (Edit > Undo); ones already
        there are skipped. False, with the reason in the status, when refused. The editor's tile drop uses it. */
    bool addVirtualSamples (std::int64_t node, const std::vector<std::int64_t>& virtualIds);
    /** Audition renders of virtual samples, kept in memory within virtualRenderBudget bytes and keyed by
        the C4 render key (the recipe's source PCM hash, recipe, default settings, renderer version) and the
        device rate. Not C6: the render store is Stream F's sv_export, which the app does not link. */
    static constexpr std::size_t virtualRenderBudget = 256u << 20;
    std::size_t virtualRendersKept() const { return virtualRenders.size(); }
    int virtualRendersMade() const { return virtualRenderCount; }
    /** Why the virtual sample chosen last did not play (refused before rendering, or the render failed);
        cleared by the next selection. Shown in the status. */
    const std::string& auditionProblem() const { return playProblem; }
    /** The engine's single sound: the clip id playing (a virtual sample's is minus its id), for tests. */
    std::int64_t playingClipId() const { return engine.playingSampleId(); }
    /** How many clips the engine has started, for tests: a short one can start and end between two looks at playing();
        playingClipId() then still names the last one started. */
    std::uint64_t clipsStarted() const { return engine.clipsStarted(); }
    /** The engine's note voices sounding (fades included), whether `key` is held there, and its gain. */
    int editorNotesSounding() const { return engine.notesSounding(); }
    bool editorNoteSounding (int key) const { return engine.noteSounding (key); }
    float editorNoteGain (int key) const { return engine.noteGain (key); }
    double positionSeconds() const;
    double lengthSeconds() const;
    juce::AudioDeviceManager* audioDevices() { return devices.get(); }
    double cpuPercent() const;

    // ---- similarity (Stream E, D-51: the inspector's Similar tab) -------------------------------------------
    /** Duplicates and Find Similar Sounds (sv_similarity_service). It indexes on its own thread (paused while a
        scan runs or analysis is paused); its queries are made with a worker's connection (startBackgroundJob),
        never on the message thread. */
    similarity::service::LibrarySimilarity* similarity() { return similar.get(); }
    /** The "experimental suggestions" switch (near duplicates, repitched copies, other notes), set by the user in the Similar tab (saved on exit). */
    void chooseExperimentalNearDuplicates (bool on) { if (similar) { similar->setExperimentalNearDuplicates (on); nearDuplicatesChosen = true; } }
    bool experimentalNearDuplicatesChosen() const { return nearDuplicatesChosen; }
    /** SV-BETA-010: your note about which file of a duplicate group to keep (nothing: taken back). No file changes. Returns why not saved. */
    std::optional<std::string> chooseDuplicateToKeep (similarity::Classification kind, const std::string& groupKey, std::optional<std::int64_t> sampleId);
    /** SV-ENG-004: where a sample can be shown with no search words: All Samples, or its own library when All Samples
        leaves it out (tracks, mixes, reference music). Or, with no place, why not, in words that are true for this file.
        Changes nothing: not what is browsed, and not the person's "Hide files that are offline". */
    struct BrowsePlace { std::optional<Source> source; std::string title, problem; };
    BrowsePlace placeToShow (std::int64_t id);
    /** SV-BETA-010: selects a catalogue sample by its id where the current results list it. Never plays. */
    bool selectSample (std::int64_t id);
    /** Your decision about a near-duplicate pair (nothing: withdraw your active one), written through the
        interface's connection as other edits are; refused while an organisation job holds the library.
        Returns why it was not saved, or nothing. */
    std::optional<std::string> recordPairDecision (std::int64_t sampleId, std::int64_t otherId,
                                                   std::optional<similarity::PairDecision> decision, std::optional<double> shownScore);
    /** Plays another catalogue sample (a match in the Similar tab) on the audition engine without selecting it. */
    void auditionSample (std::int64_t id);

    // ---- MIDI activity (display only in the main window; the sample editor's keys play from it, P-11)
    /** SV-BETA-005: the MIDI input in use now (the one played last, else switched on last), "+N" with others open. */
    juce::String midiDeviceName() const;
    /** SV-BETA-005: the open inputs changed, or another one is being played: the displays follow. */
    void midiChanged();
    MidiInputs* midiPorts() { return midi; }
    MidiNoteState& midiNotes() { return notes; }
    std::array<float, 8> midiActivity() const;
    bool noteHeld (int note) const { return notes.velocity (note) > 0; }
    /** The velocity of a held MIDI note (1..127), 0 when it is not held: the sample editor's keyboard (P-11). */
    int noteVelocity (int note) const { return notes.velocity (note); }

    // ---- preferences -------------------------------------------------------------------------
    bool c4IsMiddleC() const { return middleC4; }
    void setC4IsMiddleC (bool b) { middleC4 = b; notify (onData); }

    std::function<void()> onResults, onSelection, onData, onStatus, onTransport;
    /** A library was removed: windows that list samples of their own read them again (SV-ENG-005). */
    std::function<void()> onSamplesRemoved;
    std::function<void()> onWaveforms;   // new waveform levels are ready: repaint (no re-query)

private:
    /** Everything about one list (D-61). list() is the one calls are about now. */
    struct ListState
    {
        juce::String text;                         // the search field (the library list's; the Groups list has none)
        search::ParsedQuery parsed;
        search::ParsedQuery typed;                 // SV-BETA-013: the search field alone
        search::TypedOptions typedOptions;
        bool hideOffline = false;
        Source src;
        bool srcIsCollection = false;
        View view = View::grid;
        std::int64_t total = 0;
        std::map<int, std::vector<search::Row>> pages;
        int selected = -1;                         // the current row (see "selection" above)
        SelectionSet chosen;
        std::int64_t notShown = 0;                 // selectionNotShown
        std::optional<ManualOrder> manual;
        std::vector<search::Row> manualRows;
        bool manualView = true;
        std::vector<RowIdentity> lastManualRows;   // the saved order as last listed, and its node: what is gone from it since
        std::int64_t lastManualNode = 0;
        /** "Open as search": rules shown as a source without a smart folder (Source::nodeId 0). */
        std::optional<search::SmartQuery> transientSmart;
        /** A smart folder that matches Any (D-38): its rows, in order, paged from memory. They are evaluated on a
            worker (search::SmartEvaluator, SV-R26); until they arrive the browser says that it is counting. */
        std::optional<search::CompiledSmartQuery> smartAny;
        search::SmartQuery smartAnyQuery;
        std::vector<search::Row> smartRows;
        bool smartPending = false;
        std::unique_ptr<search::SmartEvaluator> smartEvaluator;
        std::optional<std::int64_t> smartAnyKeep;
        bool smartAnyDirty = false;                // the data changed while an evaluation ran: evaluate again when it ends
        /** SV-R26: see startResultCount. */
        bool resultCountWanted = false, resultCountRunning = false, resultKeepSelection = false;
        bool manualRowsWanted = false, manualRowsRunning = false;     // readManualRowsLater
        std::uint64_t manualVersion = 0;                              // organisationVersion when the manual rows were made
        int lastPage = 0;                          // the page a row was asked from last: what is on screen
        std::uint64_t queryGeneration = 0, selectionSerial = 0;
    };
    std::array<ListState, 2> lists;
    ListId active = ListId::library;
    std::optional<ListId> scoped;                    // ListScope
    bool groupsOpen = false;
    ListState& list() { return lists[(std::size_t) currentList()]; }
    const ListState& list() const { return lists[(std::size_t) currentList()]; }
    ListId otherList() const { return currentList() == ListId::library ? ListId::groups : ListId::library; }
    Choice choice;
    void sampleChosen (const RowIdentity& r) { if (r.kind != RowKind::pending) choice = { choice.serial + 1, false }; }
    void chooseHere();                               // a row is chosen in this list: the other's selection goes
    void selectionShown();                           // onSelection, when the inspector follows this list
    void forEachList (const std::function<void()>& f);   // in the scope of each list in use, the library's first
    void refreshList (bool keepSelection);
    void listSourceAgain();
    void notify (const std::function<void()>& f);    // outside any scope: a listener asks for its own list
    void runQuery();
    void loadPage (int page);
    void startWatching();
    std::map<std::int64_t, bool> libraryOnline;     // SV-R26: the last disk check (libraries())
    bool libraryCheckWanted = true, libraryCheckRunning = false;
    int libraryCheckRuns = 0;
    double libraryCheckMs = 0;
    void checkLibrariesLater();

    Options opts;
    std::int64_t scanLibraryId = 0;
    std::string pendingScanReason;    // something asked for a scan while one ran: start it when that ends
    void scanAdded (const std::string& reason);   // D-59: scans what was added, now or after the scan that runs
    std::string scanReason;           // why the running (or last) scan started
    bool scanRecorded = true;         // the last scan's record has been taken (SV-R25)
    bool scanActivityHeld = false;   // macOS user-initiated activity during a scan (no App Nap)
    double lastCheckpointMs = 0;      // last background WAL checkpoint (SV-R26)
    std::string editError;            // last failed edit, shown in the status line until the next edit
    // virtual samples in a saved order (integration-work/A-virtual): audition renders, most recently used first
    void auditionVirtual (std::int64_t virtualId);
    /** A virtual sample as the renderer needs it, from the database only; `problem`: why it cannot be heard or drawn, in plain words. */
    struct EditedSound
    {
        std::int64_t recipeId = 0, sourceId = 0;
        std::string name, sourceName, problem, renderKey;      // renderKey: the C4 key's digest
        bool sourceAway = false;                               // the problem is the source's, not the edit's
        bool notMade = false, sourceThere = false;             // this version cannot make the edit; the catalogue has its original at hand
        std::shared_ptr<const sv::recipe::Recipe> edit;
        std::filesystem::path file;
    };
    EditedSound editedSound (std::int64_t virtualId);
    std::unordered_map<std::int64_t, EditedSound> editedSounds;             // by virtual sample, of the version it was read with; cleared with waveformPaths
    const EditedSound& knownEditedSound (std::int64_t virtualId);
    std::array<std::vector<std::int64_t>, 3> editedWanted;                  // in view: the two lists and the strip
    void dropUnseenRenders();
    std::shared_ptr<std::atomic<int>> urgentJobs = std::make_shared<std::atomic<int>> (0);
    struct RenderSource;                                                     // the source decoded last, for the waveforms' renders
    std::shared_ptr<RenderSource> renderSource;
    void forgetPaths() { waveformPaths.clear(); editedSounds.clear(); }
    void keepVirtualRender (const std::string& key, engine::ClipPtr clip);
    struct VirtualRender { std::string key; engine::ClipPtr clip; std::size_t bytes = 0; };
    std::list<VirtualRender> virtualRenders;
    std::size_t virtualRenderBytes = 0;
    int virtualRenderCount = 0;
    std::shared_ptr<std::atomic<int>> virtualAuditionGeneration = std::make_shared<std::atomic<int>> (0);
    struct VirtualSource { std::int64_t sampleId = 0; std::string audioHash; std::shared_ptr<const render::SourcePcm> pcm; };
    VirtualSource lastVirtualSource;  // the source decoded last (the slices of one break share it), when small
    static constexpr std::size_t virtualSourceBudget = 64u << 20;
    std::string playProblem, playPending;
    // D-62: whose sound the engine was given last, and the lists' requests up to now
    bool offerListSound (const std::string& name, engine::ClipPtr clip, const char* what);      // asks first when it is very loud. True: it was started
    std::uint64_t newListRequest();                                          // the newest choice wins: what was asked for before never starts
    void showMeasuring (std::uint64_t asked, const std::string& name);
    void measuringDone();
    bool measuringPeak = false;
    void playBrowserClip (const editor::LoudGuard::Pass& pass, const char* what);
    void dropPendingBrowserSounds();
    std::uint64_t browserSerial = 0, browserRequests = 0, soundStops = 0;
    bool browserSounds = false;
    std::string lastPlayed = "nothing yet";
    std::thread simulatedOutput;      // Options::simulatedAudio
    std::atomic<bool> simulatedRunning { false };
    std::atomic<int> simulatedChannels { 2 };
    bool audioAvailable() const { return devices != nullptr || simulatedRunning.load(); }
    std::string lastStatusText;
    std::int64_t reviewTotal = -1;
    double lastReviewCount = 0;
    void updateReviewCount();
    /** SV-R26: the last counts the worker made (the sidebar shows these; see setCountsOnCallingThread). */
    search::InterfaceCounts shownCounts;
    bool sidebarCountsWanted = true, reviewCountWanted = true, countsRunning = false, countsInline = false;
    int inlineCountRuns = 0, workerCountRuns = 0;
    /** SV-R26: a refresh's result count and the selected sample's new place, made on the worker
        (startResultCount). A new search or source (runQuery) counts at once and drops a running one. */
    int resultCountRuns = 0;
    void startResultCount();
    /** `hidden`: how many chosen rows these results do not list, or -1 when not counted. */
    void applyResultCount (std::int64_t count, std::optional<std::int64_t> selectedAt, bool selectionUnchanged, std::int64_t hidden);
    void startCounts (bool inSidebarRebuild = false);
    void applyCounts (search::InterfaceCounts c);
    std::unique_ptr<db::Database> db, peaksDb;
    std::unique_ptr<library::Vocabulary> vocab;
    std::unique_ptr<search::Engine> engineSearch;
    std::vector<juce::String> recent;
    bool measureCancelled = false;
    Measuring lastMeasured;
    bool scanMeasures = false;                 // the scan was started by Measure Suggestions or Analyse Selected
    std::uint64_t measureSerial = 0;
    /** After a new search, sort or source: the current row is the one chosen last when the new results list it, else the
        first. In memory where the rows are; on the worker (startResultCount) for a catalogue search (SV-R26). */
    void placeCurrentRow();
    int indexOfRow (const RowIdentity& r);     // -1 when the results do not list it
    /** What startResultCount needs of the selection, copied for the worker. */
    struct Wanted { std::optional<std::int64_t> primary, current; std::vector<std::int64_t> chosenIds; std::int64_t others = 0; };
    Wanted wantedRows (bool keepCurrent);
    struct Found { std::optional<std::int64_t> at; std::int64_t hidden = -1; };
    static Found findRows (search::Engine& engine, const search::Query& q, const Wanted& w, const std::function<bool()>& stop);
    std::vector<TreeItem> treeItems;
    bool treeDirty = true;
    bool nodesDirty = true;                          // organisationVersion
    std::uint64_t nodesRead = 0;
    bool groupsRefreshPosted = false, belowFollows = false;
    bool groupsApart = false;                        // setGroupsBelow
    std::uint64_t treeBuilt = 0;                     // treeVersion
    struct AreaRows { std::uint64_t built = 0; std::vector<virt::AreaRow> rows; };
    std::map<virt::Area, AreaRows> areasRead;        // areaRows
    bool organisationUi = true;
    /** `read`: the catalogue rows, when a worker has read them; else they are read here. */
    bool manualRowsAsRead (const std::vector<search::Row>& read, const std::vector<virt::ItemInfo>& items);
    bool buildManualOrder (std::vector<search::Row>* read = nullptr);
    static search::Query manualQuery (std::int64_t node);
    void readManualRowsLater();
    bool rereadManualRows (const std::vector<std::int64_t>& edited, bool labelsChanged);
    std::uint64_t editSerial = 0;                    // goes up with every edit and organisation change: rows read before it are old
    std::optional<std::pair<int, std::vector<search::Row>>> pageInView;   // only while a result count is taken in
    int longFolder = 300, longFolderReads = 0, longFolderSame = 0;
    /** A listed row of a saved order or its sorted view: its id and kind together (a virtual sample and a reference
        not found can have the same negative row id). Used to keep the selection on the same row when the list is
        made again (an edit, an undo, a move, a rename that moves it in the sorted view). */
    struct ManualKey { std::int64_t id = 0; ManualRow::Kind kind = ManualRow::Kind::original; int index = -1; };
    std::optional<ManualKey> selectedManualKey() const;
    void reselectManual (const std::optional<ManualKey>& key);
    std::unique_ptr<virt::OrganisationWorker> worker;            // screen 08: backup, check and restore
    std::shared_ptr<OrganisationJobProgress> jobProgress = std::make_shared<OrganisationJobProgress>();
    bool organisationJob = false;
    std::string organisationJobText;           // the status line while a large undo or redo runs on the worker
    virt::OrganisationWorker& organisationWorker();
    /** SV-R26: an organisation step whose stored change is larger than this is undone and redone on the
        worker. From the benchmark of 2 December (stream doc): undoing a 23.3 MB step took 3,737 ms, about
        6 MB/s, so 256 KiB is about 40 ms, within the interface's 83 ms long-interval criterion. */
    static constexpr std::int64_t largeStepBytes = 256 * 1024;
    bool largeStep (std::int64_t journalId);
    void applyLargeStepLater (std::int64_t journalId, bool redo);
    bool refuseWhileOrganisationJob (const std::string& what);
    void evaluateSmartAny (std::optional<std::int64_t> keepSelected, bool restart);
    /** The organisation sidebar's counts: every organisation node (items with everything inside; smart
        folders by their rules, All or Any), All Samples, each library and each library folder (the
        Phase 1 queries, unchanged). Made on a worker with its own connection (SV-R26, Stream A's review):
        the sidebar shows the last counts until new ones arrive. One job at a time; changes meanwhile ask
        for one more. The Phase 1 sidebar (organisation interface off) still counts as before. */
    SidebarCounts nodeCounts;
    bool nodeCountsWanted = true, nodeCountsRunning = false, synchronousCounts = false;
    void clearSmartCounts() { nodeCountsWanted = true; }
    void countNodesLater();
    bool librariesHeadingCollapsed = false;
    std::filesystem::path icons;
    void buildOrganisationTree();
    std::unique_ptr<waveform::Service> waveforms;
    std::shared_ptr<std::atomic<bool>> waveformRepaintPending = std::make_shared<std::atomic<bool>> (false);
    std::map<std::int64_t, std::filesystem::path> waveformPaths;   // sample id -> path, for requests (cleared with results)

    std::unique_ptr<library::Scanner> scanner;
    std::unique_ptr<similarity::service::LibrarySimilarity> similar;   // Stream E (D-51)
    bool nearDuplicatesChosen = false;
    bool paused = false, middleC4 = false;
    std::int64_t lastAnalysedSeen = 0;
    double lastRefresh = 0;
    std::unique_ptr<platform::FileWatcher> watcher;
    std::atomic<bool> filesChanged { false };
    // SV-R25: notifications that could matter (filtered on the watcher's thread), checked against
    // the catalogue on a worker thread before any scan starts.
    std::mutex watchMutex;
    std::vector<platform::FileEvent> watchEvents;
    std::atomic<std::int64_t> watchNotifications { 0 }, watchIgnored { 0 };
    std::future<library::ChangeSummary> changeCheck;
    // SV-R44: when the mounted volumes change (a drive connected, ejected or remounted), the volume
    // states and every recorded alias and link target are refreshed on a worker, then the results.
    struct VolumeCheck { std::string signature; int changes = 0; std::string error; };
    std::future<VolumeCheck> volumeCheck;
    std::string mountSignature;
    double lastVolumeCheckMs = -1.0e9;
    void handleVolumeChanges (double nowMs);
    // Review 02 (SV-R44): alias targets moved or renamed while their drive stays mounted change no
    // volume, so the aliases are also looked for again when the app comes to the front, when the
    // waveform service newly finds a file not available, and when a file found through an alias fails
    // to load (that file is checked on a worker and its audition tried once more).
    bool wasInFront = true, linkCheckWanted = false;
    std::int64_t waveformNotAvailableSeen = 0;
    std::int64_t revalidatedAuditionId = 0;          // the sample whose failed load was checked once
    void revalidateAfterFailedLoad (std::int64_t sampleId);
    WatchStats watch;
    double lastAutoScanMs = 0, workerReducedAtMs = 0;
    void handleFileChanges (double nowMs);

    engine::AuditionEngine engine;
    editor::SoundGate listsGate;
    std::uint64_t listSounds = 0;
    engine::ClipLoader loader;
    bool loop = false;
    float volume = 1.0f;
    std::unique_ptr<juce::AudioDeviceManager> devices;
    std::unique_ptr<juce::AudioIODeviceCallback> callback;
    MidiNoteState notes;                              // written by the MIDI threads (atomics only)
    std::unique_ptr<MidiInputBackend> midiBackend;    // SV-BETA-005: on `devices`; destroyed before both
    std::unique_ptr<MidiInputs> midiForTests;
    MidiInputs* midi = nullptr;
    juce::String midiShown;
    // Exit-criteria instrumentation: message-thread intervals are kept by StallMonitor (SV-R26);
    // selection-to-play latency here.
    std::vector<double> auditionLatencyMs;
    double auditionRequestedAt = 0;
    // Selection to the first rendered audio block (steady_clock ns), and query latencies.
    std::int64_t auditionRequestedNanos = 0;
    std::uint64_t clipsStartedSeen = 0;
    // SV-R36: auditionFirstBlockMs is the authoritative "selection to first audio block" (selection
    // event, or the request when there was none, to the audio thread starting the sound);
    // auditionRequestToBlockMs is the same events from the audition request.
    std::vector<double> auditionFirstBlockMs, auditionRequestToBlockMs, queryMsIdle, queryMsDuringScan;
    std::vector<ScanRecord> scans;
    std::vector<AuditionRecord> auditions;
    std::optional<AuditionRecord> pendingAudition;
    // Closeout (SV-R38 evidence): auditions requested that never reached an audio block, with the
    // reason, so a report shows every request; when this session began (the report's measurements
    // cover this session only); and each auditioned file's own storage, found off the interface
    // thread when a report is made.
    std::vector<AuditionRecord> auditionsNotPlayed;
    std::string sessionStartedAt;
    std::map<std::int64_t, library::SampleFileLocation> auditionFiles;
    bool auditionFilesChecked = false;
    void completeAuditionIfStarted();
    void auditionNotPlayed (const std::string& why);
    std::vector<std::int64_t> auditionedSampleIds() const;
    std::int64_t selectionStartNs = 0, playCommandNs = 0;
    double scanStartCpu = 0;
    bool scanFull = false;
    bool scanAllSuggestions = true;   // D-11: the running scan's suggestion pass covers every outdated file (else new or changed only)
    void rescanWithScope (bool full, std::int64_t libraryId, const std::string& reason, bool allSuggestions);
    /** library::stageStatuses, except that suggestion stages a newOrChanged scan will not measure are not shown as queued. */
    std::vector<library::StageStatus> stagesOf (std::int64_t id);
    PerformanceCheck perf, synth;
    std::thread perfThread;
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
    std::vector<std::future<void>> background;      // worker jobs (Library Health, report); waited for on exit
    /** One step: one sample, or every sample of a batch edit (D-57). */
    struct UndoEntry
    {
        struct Part { std::int64_t sampleId = 0; std::string uuid; library::UserFieldState before, after; };   // the uuid says which sample it was (SV-ENG-005)
        std::vector<Part> parts;
        std::string label;
    };
    bool recordBatch (const std::vector<std::int64_t>& ids, const std::string& field, const std::string& label, const std::function<void (std::int64_t)>& change);
    std::vector<UndoEntry> undoStack, redoStack;
    /** Phase 1's metadata undo and redo, now called through undoSession; false when nothing was applied. */
    virt::UndoSession::StepResult metadataUndo() { return restoreStep (false); }
    virt::UndoSession::StepResult metadataRedo() { return restoreStep (true); }
    /** Writes the newest step's values back (Undo: before, Redo: after) for the samples that are still the ones it changed;
        a removed sample is left out and said so, and a step with none left is dropped. */
    virt::UndoSession::StepResult restoreStep (bool redo);
    /** Takes the steps whose samples are all gone out of both histories, wherever they are. */
    void dropDeadSteps();
    std::string sampleUuid (std::int64_t id);
    void nameRows (std::vector<RowIdentity>& rows);        // writes each row's uuid into it
    void afterOrganisationChange();
    std::unique_ptr<virt::VirtualSampleCopier> virtualCopier;   // Stream B (D-09, D-51): before organiser, which uses it
    std::unique_ptr<virt::Organiser> organiser;          // after db: destroyed before it
    std::unique_ptr<virt::UndoSession> undoSession;
    /** Captures `field`, applies `change`, and records the edit for undo when it changed anything. */
    void recordEdit (std::int64_t id, const std::string& field, const std::string& label, const std::function<void()>& change);
    void afterEdit (const std::vector<std::int64_t>& edited, bool labelsChanged);
    void recordFinishedScan();

    /** Exit rule (lead, 14 December 2026): ~AppModel waits for every background job (`background`, the change
        and volume checks, the performance check) before it tears anything down. */
    void waitForBackgroundJobs();
    int backgroundJobsRunning() const;
    void teardownViolation (const char* where, int jobs) const;
public:
    /** The exit rule's guard (Stream A, 22 December 2026). The destructor waits for every background job before any
        member is stopped or destroyed; worker callbacks that capture `this` rely on it. If a job is still running after
        those waits, or when the members are destroyed, that is logged always and, with this set, the process stops with a
        message. Set by the self-tests and screenshot modes (CI on three systems), so a destructor put in another order
        fails there. tests/unit/test_layout.cpp checks the order in the source as well. */
    static inline std::atomic<bool> abortOnTeardownViolation { false };
private:
    /** Declared last, so destroyed first among the members: logs (and asserts in debug builds) if any background
        job is still running when the members start to go. */
    struct TeardownCheck { const AppModel& model; ~TeardownCheck(); };
    TeardownCheck teardownCheck { *this };
};

} // namespace sv::gui
