#include "AppModel.h"
#include "Organisation.h"      // Stream B: recentlyDeletedRowId
#include "MacSystem.h"
#include "MidiInputsJuce.h"
#include "PitchWarning.h"
#include "StallMonitor.h"
#include "Theme.h"
#include "sv/similarity_service/DuplicateReview.h"
#include "sv/analysis/Features.h"
#include "sv/audio_io/PcmReader.h"
#include "sv/contracts/Render.h"
#include "sv/db/Database.h"
#include "sv/editor/NotPlayed.h"
#include "sv/editor/EditorDocument.h"
#include "sv/editor/RecipeStore.h"
#include "sv/render/Render.h"
#include "sv/render/Renderer.h"
#include "sv/library/NameParser.h"
#include "sv/library/ml_Suggestions.h"
#include "sv/search/SmartQuery.h"
#include "sv/virtual/RecipeStoreAdapters.h"
#include "sv/virtual/SortedView.h"
#include "sv/core/Json.h"
#include "sv/core/Log.h"
#include "sv/core/Util.h"
#include <unordered_map>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <set>
#include <sstream>
#include <unordered_set>

namespace sv::gui {
namespace fs = std::filesystem;

namespace {
constexpr int pageSize = 200;

std::string fmt1 (double v, int decimals = 1)
{
    std::ostringstream o;
    o.setf (std::ios::fixed);
    o.precision (decimals);
    o << v;
    return o.str();
}

/** SV-R30: what is missing and why, keeping apart automatic single-sound pitch detection (Phase 1),
    automatic musical key detection (Phase 4) and values you supplied, which are never reported as
    missing. A field you cleared ("none, set by you") is not reported either. */
std::optional<std::string> pitchWarning (db::Database& db, const Detail& d, std::int64_t id, const std::string& why, bool music)
{
    using M = library::UserFieldState::Mode;
    const auto rootMode = library::captureUserField (db, id, "root_note").mode, keyMode = library::captureUserField (db, id, "key").mode;
    gui::PitchFacts f;
    f.music = music;
    f.hasRoot = d.row.rootMidi.has_value();
    f.rootCleared = rootMode == M::cleared;
    f.hasKey = d.row.key.has_value();
    f.keyCleared = keyMode == M::cleared;
    f.keyManual = keyMode == M::manual;
    f.key = d.row.key.value_or ("");
    f.why = why;
    return gui::pitchWarningText (f);
}

class EngineCallback final : public juce::AudioIODeviceCallback
{
public:
    explicit EngineCallback (engine::AuditionEngine& e) : engine (e) {}
    void audioDeviceIOCallbackWithContext (const float* const*, int, float* const* out, int numOut, int numFrames,
                                           const juce::AudioIODeviceCallbackContext&) override
    {
        if (numOut <= 0) return;
        engine.process (out, std::min (numOut, 2), numFrames);
        for (int c = 2; c < numOut; ++c) juce::FloatVectorOperations::clear (out[c], numFrames);
    }
    void audioDeviceAboutToStart (juce::AudioIODevice* d) override { engine.prepare (d->getCurrentSampleRate(), d->getCurrentBufferSizeSamples()); }
    void audioDeviceStopped() override {}
private:
    engine::AuditionEngine& engine;
};

} // namespace

AppModel::AppModel (Options o) : opts (std::move (o))
{
    sessionStartedAt = nowIso();
    db = db::openLibraryDatabase (opts.database);
    // SV-R26: a commit on this (the interface's) connection must not run a WAL checkpoint, which
    // copies pages into the database file and can take tens of milliseconds. Scanner connections
    // checkpoint as usual, and an idle app checkpoints on a worker (poll).
    db->exec ("PRAGMA wal_autocheckpoint = 0");
    // SV-R26 (round 6): interface writes get the lock ahead of background transactions.
    db->setInteractive();
    // Stream B: organisation changes (collapse first) go through the Organiser and the F-06 journal;
    // Edit > Undo takes the newest step of either kind, metadata edits included.
    organiser = std::make_unique<virt::Organiser> (*db);
    // Stream B (D-09, D-51): copies of virtual samples are independent, made by Stream C's recipe store.
    virtualCopier = std::make_unique<virt::RecipeStoreCopier>();
    organiser->setVirtualSampleCopier (virtualCopier.get());
    {
        virt::UndoSession::OtherStack metadata;
        metadata.canUndo = [this] { return ! undoStack.empty(); };
        metadata.canRedo = [this] { return ! redoStack.empty(); };
        metadata.undo = [this] { return metadataUndo(); };
        metadata.redo = [this] { return metadataRedo(); };
        metadata.undoLabel = [this] { return undoStack.empty() ? std::string() : undoStack.back().label; };
        metadata.redoLabel = [this] { return redoStack.empty() ? std::string() : redoStack.back().label; };
        metadata.clearRedo = [this] { redoStack.clear(); };
        undoSession = std::make_unique<virt::UndoSession> (*organiser, std::move (metadata));
    }
    // SV-R25 (round 6): scans left running by the previous session were interrupted.
    if (const int n = library::markInterruptedScans (*db); n > 0)
        log::info (std::to_string (n) + " scan(s) from the previous session were interrupted and are recorded as such");
    peaksDb = library::openPeaksDatabase (opts.peaks);
    {
        // SV-R32: waveform levels are made on demand and cached beside the peaks file (a rebuildable
        // cache; deleting it costs only regeneration).
        waveform::Options wo;
        wo.diskCache = (opts.peaks.empty() ? platform::cacheFolder() : opts.peaks.parent_path()) / "waveforms.sqlite";
        wo.interfaceThread = std::this_thread::get_id();
        wo.holdRenders = [urgent = urgentJobs] { return urgent->load() > 0; };
        const auto pending = waveformRepaintPending;
        const auto flag = alive;
        waveforms = std::make_unique<waveform::Service> (wo, [this, pending, flag] (const std::string&)
        {
            // Coalesced: one repaint for however many levels became ready meanwhile.
            if (pending->exchange (true)) return;
            juce::MessageManager::callAsync ([this, pending, flag]
            {
                pending->store (false);
                if (flag->load() && onWaveforms) onWaveforms();
            });
        });
    }
    {
        // Stream E (D-51): duplicates and Find Similar Sounds, indexed on the service's own thread; its cache
        // (fingerprints and verified pairs, rebuildable) beside the peaks file.
        similarity::service::Options so;
        so.database = opts.database;
        so.cache = (opts.peaks.empty() ? platform::cacheFolder() : opts.peaks.parent_path()) / "similarity-cache.sqlite";
        similar = std::make_unique<similarity::service::LibrarySimilarity> (so);
        if (opts.autoUpdate) similar->requestUpdate();
    }
    vocab = std::make_unique<library::Vocabulary> (library::Vocabulary::load (*db));
    engineSearch = std::make_unique<search::Engine> (*db, *vocab);
    library::refreshVolumeStates (*db);
    for (auto& l : lists) l.parsed = search::parseQueryText (*vocab, "");
    lists[(std::size_t) ListId::groups].src.kind = SourceKind::collection;      // no folder chosen: it lists nothing
    runQuery();
    // SV-R26: the Review badge and the sidebar's numbers are counted on a worker, started by the first
    // sidebar rebuild or refresh (reviewCountWanted and sidebarCountsWanted start true).

    if (opts.audio)
    {
        devices = std::make_unique<juce::AudioDeviceManager>();
        devices->initialiseWithDefaultDevices (0, 2);
        callback = std::make_unique<EngineCallback> (engine);
        devices->addAudioCallback (callback.get());
        // SV-BETA-005: one owner of the MIDI inputs, the device manager the Preferences list edits, so a tick there, an
        // unplugged keyboard and a new one take effect at once.
        auto juceMidi = std::make_unique<JuceMidiInputs> (*devices, notes, [this] { midiChanged(); });
        midi = &juceMidi->inputs();
        midiBackend = std::move (juceMidi);
        midiChanged();
    }
    else if (opts.simulatedAudio)
    {
        engine.prepare (opts.simulatedRate, 512);
        simulatedChannels = opts.simulatedChannels;
        simulatedRunning = true;
        simulatedOutput = std::thread ([this]
        {
            std::vector<float> l (512), r (512);
            float* outs[2] { l.data(), r.data() };
            auto next = std::chrono::steady_clock::now();
            while (simulatedRunning)
            {
                const int channels = simulatedChannels;
                engine.process (outs, channels, 512);
                if (opts.outputTapForTests) opts.outputTapForTests (outs, channels, 512);
                next += std::chrono::microseconds ((int) (512e6 / opts.simulatedRate));
                std::this_thread::sleep_until (next);
            }
        });
    }
    if (! opts.audio && opts.midiForTests != nullptr)
    {
        midiForTests = std::make_unique<MidiInputs> (*opts.midiForTests, notes);
        midi = midiForTests.get();
        midi->openAll();
        midiChanged();
    }
    if (opts.watchFolders) startWatching();
    // SV-R22: classifications or measurements from an older version are redone at once. The scan's
    // metadata pass (names, folders, content types; no decoding) runs first, with progress in the
    // status area; files waiting for re-measurement are shown as queued, not as current.
    if (opts.autoUpdate)
        if (const auto why = startUpUpdateReason (*db, ! opts.peaks.empty(), opts.suggestionsOnRequest); ! why.empty())
            rescan (false, 0, why);   // D-11 option b: with suggestionsOnRequest, its suggestion pass covers new and changed files only
}

std::string AppModel::startUpUpdateReason (db::Database& catalogue, bool withPeaks, bool onRequest)
{
    const auto metadata = library::outdatedMetadataCount (catalogue);
    const auto measurements = library::outdatedMeasurementCount (catalogue, withPeaks);
    // Stream D (D-51): suggestions missing or from an older method. D-11 option b (suggestionsOnRequest): not a
    // reason to scan at start-up; the existing library is measured when the person asks.
    const auto suggestions = onRequest ? 0 : library::outdatedSuggestionCount (catalogue);
    if (metadata == 0 && measurements == 0 && suggestions == 0) return {};
    return "start-up update: " + std::to_string (metadata) + " files with outdated classification, " + std::to_string (measurements)
           + " with outdated measurements" + (suggestions > 0 ? ", " + std::to_string (suggestions) + " with outdated suggestions" : std::string());
}

AppModel::~AppModel()
{
    alive->store (false);
    // Exit rule (lead, 14 December 2026): every background job is waited for here, before anything is torn
    // down, so no job can reach a destroyed member. Jobs that check `alive` stop at their next check (the
    // interface counts between queries, the performance checks between runs); Library Health and the report
    // finish their one pass. The scan is asked to stop first, so it does not hold up a job that writes.
    // TeardownCheck verifies it again when the members are destroyed.
    if (scanner) scanner->cancel();
    for (auto& l : lists) l.smartEvaluator.reset();   // stream B's Any evaluations: interrupted and waited for (its destructor)
    worker.reset();           // stream B's organisation worker (screen 08, large undo): asked to stop, waited for
    waitForBackgroundJobs();
    if (const int n = backgroundJobsRunning(); n > 0) teardownViolation ("after the destructor's waits", n);
    similar.reset();     // Stream E: stops its indexing thread (after the jobs that query it)
    waveforms.reset();   // stops its workers before anything they could call back into goes
    if (scanner) { scanner->cancel(); scanner->wait(); }
    if (scanActivityHeld) { endUserInitiatedActivity(); scanActivityHeld = false; }
    watcher.reset();
    midi = nullptr;
    midiBackend.reset();   // SV-BETA-005: no MIDI message reaches the model after this
    if (devices && callback) devices->removeAudioCallback (callback.get());
    simulatedRunning = false;
    if (simulatedOutput.joinable()) simulatedOutput.join();
}

void AppModel::startWatching()
{
    std::vector<fs::path> roots;
    for (auto& l : libraries()) if (l.online) roots.push_back (l.root);   // SV-R26: the last check, no disk here
    if (roots.empty()) { watcher.reset(); return; }
    // SV-R25: only notifications a scan could act on are kept (hidden files, files the scanner never
    // reads and attribute-only changes are counted and dropped here, on the watcher's thread).
    watcher = platform::FileWatcher::create (roots, [this, roots] (const std::vector<platform::FileEvent>& events)
    {
        std::vector<platform::FileEvent> keep;
        for (const auto& e : events)
            if (library::classifyEvent (roots, e) != library::EventRelevance::ignored) keep.push_back (e);
        watchNotifications += (std::int64_t) events.size();
        watchIgnored += (std::int64_t) (events.size() - keep.size());
        if (keep.empty()) return;
        {
            std::lock_guard<std::mutex> l (watchMutex);
            if (watchEvents.size() < 20000) watchEvents.insert (watchEvents.end(), keep.begin(), keep.end());
            else watchEvents.push_back ({ {}, platform::FileEvent::rescanRequired });    // too many: rescan rather than drop them
        }
        filesChanged = true;
    }, 2.0);
}

// ---- browsing -------------------------------------------------------------------------------------
void AppModel::setQueryText (const juce::String& t)
{
    const ListScope here (*this, scoped.value_or (ListId::library));
    list().text = t;
    if (list().text.trim().isEmpty()) list().typedOptions.removed.clear();      // SV-BETA-013: a new search starts with every filter
    runQuery();
}

void AppModel::noteRecentSearch (const juce::String& t)
{
    const auto clean = t.trim();
    if (clean.isEmpty()) return;
    recent.erase (std::remove (recent.begin(), recent.end(), clean), recent.end());
    recent.insert (recent.begin(), clean);
    if (recent.size() > 8) recent.resize (8);
}

void AppModel::setSource (const Source& s)
{
    const ListScope here (*this, scoped.value_or (ListId::library));
    // Going somewhere chooses no sample: a selection in the other list stays, and with it the list that is active.
    if (lists[(std::size_t) otherList()].chosen.empty()) active = currentList();
    if (active == currentList()) choice = { choice.serial + 1, true };
    if (! (list().src == s)) { list().chosen.clear(); ++list().selectionSerial; }   // something else is browsed: the selection was of what was there
    list().src = s;
    list().srcIsCollection = false;
    if (list().src.kind == SourceKind::collection && organiser)
        if (auto info = organiser->node (virt::NodeId { list().src.nodeId })) list().srcIsCollection = info->kind == virt::NodeKind::collection;
    runQuery();
}

std::optional<AppModel::ManualKey> AppModel::selectedManualKey() const
{
    if (! list().manual || list().selected < 0 || list().selected >= (int) list().manualRows.size() || list().selected >= (int) list().manual->rows.size()) return std::nullopt;
    return ManualKey { list().manualRows[(std::size_t) list().selected].id, list().manual->rows[(std::size_t) list().selected].kind, list().selected };
}

void AppModel::reselectManual (const std::optional<ManualKey>& key)
{
    if (! key || ! list().manual) return;
    for (std::size_t i = 0; i < list().manualRows.size() && i < list().manual->rows.size(); ++i)
        if (list().manualRows[i].id == key->id && list().manual->rows[i].kind == key->kind) { list().selected = (int) i; return; }
    // The row is gone (removed, or its step undone): the row now at its place, or the last one.
    list().selected = list().manualRows.empty() ? -1 : std::min (key->index, (int) list().manualRows.size() - 1);
}

void AppModel::runQuery()
{
    StallScope stallScope ("search");
    ++list().queryGeneration;              // SV-R26: a result count still running is for the old query
    list().resultCountWanted = false;      // this source and search are counted here, at once (SV-R21)
    list().smartAny.reset();
    list().smartRows.clear();
    list().smartPending = false;
    list().manual.reset();
    list().manualRows.clear();
    if (list().smartEvaluator) list().smartEvaluator->cancel();
    // SV-BETA-013: names typed in full are never hidden by the filters the text makes.
    list().typed = search::parseTyped (*vocab, list().text.toStdString(), list().typedOptions);
    list().typed.query = engineSearch->withExactNames (std::move (list().typed.query));
    list().parsed = list().typed;
    auto& q = list().parsed.query;
    switch (list().src.kind)
    {
        case SourceKind::folder:     q.libraryId = list().src.libraryId; q.folderRelPath = list().src.relPath; break;
        case SourceKind::collection:
            q.collectionNodeId = list().src.nodeId;
            if (organisationUi && list().text.trim().isEmpty() && buildManualOrder())
            {
                list().pages.clear();
                list().total = (std::int64_t) list().manualRows.size();
                placeCurrentRow();
                notify (onResults);
                selectionShown();
                return;
            }
            if (currentList() == ListId::groups || list().src.nodeId <= 0)
            {
                list().pages.clear();            // no folder chosen yet, a divider (it holds no samples), or a folder that is gone
                list().total = 0;
                list().selected = -1;
                notify (onResults);
                selectionShown();
                return;
            }
            break;
        case SourceKind::smart:
        {
            // Stream B (D-38): a smart folder lists exactly what its stored rules give, All or Any, as its
            // sidebar count does; words typed in the search field narrow it. Without a stored definition
            // (a Phase 1 smart folder made from words only) the words are the rules, as before.
            std::optional<search::SmartQuery> stored;
            if (list().src.nodeId > 0)
            {
                if (auto sq = organiser->smartQuery (virt::NodeId { list().src.nodeId })) stored = *sq;
            }
            else stored = list().transientSmart;
            if (! stored)
            {
                q = search::parseQueryText (*vocab, list().src.smartText).query;
                if (! list().text.trim().isEmpty()) q.also = { list().typed.query };
                break;
            }
            auto sq = *stored;
            auto compiled = search::compile (sq, *db, *vocab);
            if (! compiled.ok())
            {
                // Never wider than the rules: a rule that cannot be applied here lists nothing, with the reason.
                editError = "The smart folder \u201c" + list().src.label + "\u201d cannot be shown: " + compiled.problems.front();
                log::error (editError);
                list().pages.clear();
                list().total = 0;
                list().selected = -1;
                notify (onStatus);
                notify (onResults);
                selectionShown();
                return;
            }
            // What is typed narrows the folder's results; it is not added to the folder's rules.
            if (! list().text.trim().isEmpty()) compiled.query.also = { list().typed.query };
            compiled.query.hideOffline = list().hideOffline;
            q = compiled.query;
            if (compiled.match == search::SmartQuery::Match::any && ! compiled.anyOf.empty())
            {
                // Any: the union of one search per rule, listed in the scope's order (search::resultRows).
                // Evaluated on a worker (SV-R26: on a large scope it reads every row); the browser shows
                // "Counting…" until the rows arrive.
                list().smartAny = std::move (compiled);
                list().smartAnyQuery = sq;
                list().pages.clear();
                list().total = 0;
                list().selected = -1;
                evaluateSmartAny (std::nullopt, true);
                notify (onResults);
                selectionShown();
                return;
            }
            break;
        }
        case SourceKind::favourites: q.favouritesOnly = true; break;
        case SourceKind::duplicates: q.duplicatesOnly = true; break;
        case SourceKind::missing:    q.statuses = { "missing" }; break;
        case SourceKind::review:     q.needsReview = true; break;
        case SourceKind::all: break;
    }
    q.hideOffline = list().hideOffline;
    q.limit = pageSize;
    list().pages.clear();
    // Timed as in the benchmark: count, then the first page (which the browser would load next anyway).
    const auto t0 = std::chrono::steady_clock::now();
    list().total = engineSearch->count (q);
    q.expectedMatches = list().total;
    if (list().total > 0) loadPage (0);
    const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
    auto& sink = scanner && scanner->running() ? queryMsDuringScan : queryMsIdle;
    if (sink.size() < 100000) sink.push_back (ms);
    placeCurrentRow();
    notify (onResults);
    selectionShown();
}

void AppModel::loadPage (int page)
{
    if (list().manual)
    {
        const auto from = std::min (list().manualRows.size(), (std::size_t) page * (std::size_t) pageSize);
        const auto to = std::min (list().manualRows.size(), from + (std::size_t) pageSize);
        list().pages[page] = std::vector<search::Row> (list().manualRows.begin() + (std::ptrdiff_t) from, list().manualRows.begin() + (std::ptrdiff_t) to);
        return;
    }
    if (list().smartAny)
    {
        const auto from = std::min (list().smartRows.size(), (std::size_t) page * (std::size_t) pageSize);
        const auto to = std::min (list().smartRows.size(), from + (std::size_t) pageSize);
        list().pages[page] = std::vector<search::Row> (list().smartRows.begin() + (std::ptrdiff_t) from, list().smartRows.begin() + (std::ptrdiff_t) to);
        return;
    }
    auto q = list().parsed.query;
    q.offset = page * pageSize;
    q.limit = pageSize;
    list().pages[page] = engineSearch->run (q);
    if (list().pages.size() > 50) list().pages.erase (list().pages.begin());
}

const search::Row* AppModel::row (int index)
{
    if (index < 0 || index >= list().total) return nullptr;
    const int page = index / pageSize;
    if (! list().pages.count (page)) loadPage (page);
    list().lastPage = page;
    const auto& p = list().pages[page];
    const auto i = (std::size_t) (index % pageSize);
    return i < p.size() ? &p[i] : nullptr;
}

std::optional<std::int64_t> AppModel::selectedId()
{
    // Stream B (screen 07): virtual samples and pending references in a saved order are listed with
    // negative ids; they are not catalogue samples (the inspector and audition have nothing to show).
    if (auto* r = row (list().selected); r && r->id > 0) return r->id;
    return std::nullopt;
}

static std::int64_t steadyNs() { return (std::int64_t) std::chrono::duration_cast<std::chrono::nanoseconds> (std::chrono::steady_clock::now().time_since_epoch()).count(); }

void AppModel::select (int index, bool audition, bool chosen)
{
    StallScope stallScope ("select sample");
    if (audition) selectionStartNs = steadyNs();
    if (list().total == 0) return;
    chooseHere();
    list().selected = juce::jlimit (0, (int) list().total - 1, index);
    if (const auto r = identityAt (list().selected))
    {
        std::vector<RowIdentity> one { *r };
        nameRows (one);
        if (chosen) sampleChosen (one.front());
        list().chosen.setOnly (one.front());
        list().notShown = 0;
    }
    ++list().selectionSerial;              // SV-R26: a result count started before this does not move the selection
    if (! playProblem.empty() || ! playPending.empty())
    {
        playProblem.clear();        // a virtual sample's refusal or render is about the row chosen before
        if (measuringPeak) dropPendingBrowserSounds();
        playPending.clear();
        virtualAuditionGeneration->fetch_add (1);
        notify (onStatus);
    }
    notify (onSelection);
    if (audition) auditionSelected();
    // Prefetch neighbours so arrow-key browsing starts immediately.
    if (audioAvailable())
        for (int n : { list().selected + 1, list().selected - 1 })
            if (auto* r = row (n))
                if (r->id > 0 && r->linkAvailable && ! loader.cached (r->id, engine.deviceRate()))
                    loader.prefetch (r->id, absolutePath (r->id), engine.deviceRate());
}

std::optional<AppModel::RowIdentity> AppModel::identityAt (int index)
{
    if (list().manual) return manualIdentity (index);
    if (const auto* r = row (index)) return RowIdentity { r->id, RowKind::original };
    return std::nullopt;
}

// ---- the two lists (D-61) --------------------------------------------------------------------------------
AppModel::ListScope::ListScope (AppModel& m, ListId list) : model (m), before (m.scoped)
{
    jassert (juce::MessageManager::getInstanceWithoutCreating() == nullptr || juce::MessageManager::existsAndIsCurrentThread());
    m.scoped = list;
}
AppModel::ListScope::~ListScope() { model.scoped = before; }

void AppModel::notify (const std::function<void()>& f)
{
    if (! f) return;
    struct Outside { std::optional<ListId>& s; std::optional<ListId> was; ~Outside() { s = was; } } outside { scoped, scoped };
    scoped.reset();
    f();
}

void AppModel::chooseHere()
{
    const auto here = currentList();
    if (here == active) return;
    auto& other = lists[(std::size_t) active];
    other.chosen.clear();                       // one selection at a time
    other.notShown = 0;
    ++other.selectionSerial;
    active = here;
}

void AppModel::folderChosenAgain()
{
    if (currentList() != active) return;             // the information is about a sample chosen in the other list
    choice = { choice.serial + 1, true };
    notify (onSelection);
}

void AppModel::selectionShown() { if (currentList() == active) notify (onSelection); }

void AppModel::forEachList (const std::function<void()>& f)
{
    { const ListScope here (*this, ListId::library); f(); }
    if (groupsOpen) { const ListScope here (*this, ListId::groups); f(); }
}

void AppModel::setGroupsListOpen (bool open)
{
    if (open == groupsOpen) return;
    groupsOpen = open;
    const ListScope here (*this, ListId::groups);
    if (open) { runQuery(); return; }           // as it is now: a closed list was not kept up to date
    ++list().queryGeneration;                   // what is still on its way for it is not wanted
    list().resultCountWanted = false;
    if (list().smartEvaluator) list().smartEvaluator->cancel();
    list().smartPending = list().smartAnyDirty = false;
    list().chosen.clear();                      // no command may reach a selection nobody sees
    list().notShown = 0;
    ++list().selectionSerial;
    if (active == ListId::groups) { active = ListId::library; notify (onSelection); }
    notify (onResults);
}

// ---- which sample a row is (SV-ENG-005) ----------------------------------------------------------------
std::string AppModel::sampleUuid (std::int64_t id)
{
    auto st = db->prepare ("SELECT uuid FROM sample_files WHERE id = ?1");
    st.bind (1, id);
    return st.step() ? st.text (0) : std::string();
}

void AppModel::nameRows (std::vector<RowIdentity>& rows)
{
    auto samples = db->prepare ("SELECT uuid FROM sample_files WHERE id = ?1");
    auto virtuals = db->prepare ("SELECT uuid FROM virtual_samples WHERE id = ?1");
    for (auto& r : rows)
    {
        if (r.kind == RowKind::pending) continue;
        auto& st = r.kind == RowKind::original ? samples : virtuals;
        st.reset();
        st.bind (1, r.kind == RowKind::original ? r.id : -r.id);
        if (st.step()) r.uuid = st.text (0);
    }
}

bool AppModel::stillThere (const RowIdentity& r)
{
    if (r.kind == RowKind::pending) return true;                 // not a sample; the saved order's list says when it is gone
    std::vector<RowIdentity> now { { r.id, r.kind } };
    nameRows (now);
    return ! now.front().uuid.empty() && now.front() == r;
}

int AppModel::indexOfRow (const RowIdentity& r)
{
    if (list().manual) return manualIndexOf (r);
    if (r.kind != RowKind::original) return -1;
    if (list().smartAny)
    {
        for (std::size_t i = 0; i < list().smartRows.size(); ++i) if (list().smartRows[i].id == r.id) return (int) i;
        return -1;
    }
    for (const auto& [page, rows] : list().pages)                       // the rows on screen, without a query
        for (std::size_t i = 0; i < rows.size(); ++i) if (rows[i].id == r.id) return page * pageSize + (int) i;
    const auto at = engineSearch->indexOf (list().parsed.query, r.id);
    return at ? (int) *at : -1;
}

void AppModel::returnTo (const Source& s, SelectionSet kept)
{
    const ListScope here (*this, scoped.value_or (ListId::library));
    // A tab can come back to a library removed meanwhile, or to samples of it (SV-ENG-005).
    const bool gone = s.libraryId != 0 && ! db->prepare ("SELECT 1 FROM libraries WHERE id = ?1").bind (1, s.libraryId).step();
    setSource (gone ? Source() : Source (s));
    if (lists[(std::size_t) otherList()].chosen.empty()) list().chosen = std::move (kept);   // one selection at a time: the one the person sees now
    list().chosen.forget ([this] (const RowIdentity& r) { return stillThere (r); });
    ++list().selectionSerial;
    placeCurrentRow();
    notify (onResults);
    selectionShown();
}

void AppModel::toggleSelected (int index)
{
    StallScope stallScope ("select sample");
    auto r = identityAt (index);
    if (! r) return;
    std::vector<RowIdentity> one { *r };
    nameRows (one);
    r = one.front();
    chooseHere();
    ++list().selectionSerial;
    if (list().chosen.toggle (*r)) { list().selected = index; sampleChosen (*r); }
    else
    {
        // The inspector shows a row that is still chosen, when one is listed.
        list().selected = index;
        if (const auto& p = list().chosen.primary()) if (const int at = indexOfRow (*p); at >= 0) list().selected = at;
        if (list().chosen.empty()) list().notShown = 0;
    }
    notify (onSelection);
}

void AppModel::selectRangeTo (int index)
{
    StallScope stallScope ("select range");
    const auto r = identityAt (index);
    if (! r) return;
    const int from = list().chosen.anchor() ? indexOfRow (*list().chosen.anchor()) : -1;
    if (from < 0) { select (index, false); return; }             // nothing to start from, or the search hides it
    const int lo = std::min (from, index), hi = std::max (from, index);
    std::vector<RowIdentity> rows;
    rows.reserve ((std::size_t) (hi - lo + 1));
    if (list().manual || list().smartAny || hi - lo < 2000)
        for (int i = lo; i <= hi; ++i) { if (const auto x = identityAt (i)) rows.push_back (*x); }   // the rows as listed
    else
    {
        const auto ids = search::allResultIds (*engineSearch, list().parsed.query);
        for (int i = lo; i <= hi && i < (int) ids.size(); ++i) rows.push_back ({ ids[(std::size_t) i], RowKind::original });
    }
    nameRows (rows);
    chooseHere();
    ++list().selectionSerial;
    sampleChosen (*r);
    list().chosen.setRange (std::move (rows), *r);
    list().selected = index;
    list().notShown = 0;
    notify (onSelection);
}

void AppModel::selectAll()
{
    StallScope stallScope ("select all");
    std::vector<RowIdentity> rows;
    if (list().manual) for (int i = 0; i < (int) list().manualRows.size(); ++i) { if (const auto x = manualIdentity (i)) rows.push_back (*x); }
    else if (list().smartAny) for (const auto& x : list().smartRows) rows.push_back ({ x.id, RowKind::original });
    else for (const auto id : search::allResultIds (*engineSearch, list().parsed.query)) rows.push_back ({ id, RowKind::original });
    if (rows.empty()) return;
    nameRows (rows);
    chooseHere();
    ++list().selectionSerial;
    const auto shown = identityAt (list().selected);
    if (list().chosen.empty()) sampleChosen (rows.front());
    list().chosen.setAll (std::move (rows));
    list().notShown = 0;
    if (! shown) list().selected = 0;                                   // the inspector stays on the row it showed
    notify (onSelection);
}

void AppModel::clearSelection()
{
    chooseHere();
    ++list().selectionSerial;
    list().chosen.clear();
    list().notShown = 0;
    list().selected = -1;
    notify (onSelection);
}

void AppModel::deselect (const std::vector<RowIdentity>& rows)
{
    ++list().selectionSerial;
    list().chosen.remove (rows);
    list().notShown = list().chosen.empty() ? 0 : -1;
    if (const auto& p = list().chosen.primary()) if (const int at = indexOfRow (*p); at >= 0) list().selected = at;
    if (! list().chosen.empty() && ! list().manual && ! list().smartAny) { list().resultCountWanted = true; startResultCount(); }   // counts the hidden ones again
    else if (! list().chosen.empty()) placeCurrentRow();
    notify (onSelection);
}

std::vector<std::int64_t> AppModel::selectedSampleIds()
{
    std::vector<std::int64_t> out;
    auto st = db->prepare ("SELECT uuid FROM sample_files WHERE id = ?1 AND status <> 'trashed'");
    for (const auto& r : list().chosen.items())
    {
        if (r.kind != RowKind::original) continue;
        st.reset();
        st.bind (1, r.id);
        if (st.step() && (r.uuid.empty() || st.text (0) == r.uuid)) out.push_back (r.id);
    }
    return out;
}

std::vector<std::int64_t> AppModel::selectedVirtualIds() const
{
    std::vector<std::int64_t> out;
    for (const auto& r : list().chosen.items()) if (r.kind == RowKind::virtualSample) out.push_back (-r.id);
    return out;
}

void AppModel::placeCurrentRow()
{
    list().selected = list().total > 0 ? 0 : -1;
    list().notShown = 0;
    if (list().chosen.empty()) return;
    if (list().manual || list().smartAny)
    {
        if (const int at = indexOfRow (*list().chosen.primary()); at >= 0) list().selected = at;
        std::unordered_set<std::int64_t> ids;
        if (list().smartAny) for (const auto& r : list().smartRows) ids.insert (r.id);
        for (const auto& r : list().chosen.items())
            if (list().manual ? manualIndexOf (r) < 0 : r.kind != RowKind::original || ids.count (r.id) == 0) ++list().notShown;
        return;
    }
    // A catalogue search: at once when the row is on the first page; otherwise where it is, and how many chosen rows the
    // results do not list, are found on the worker (SV-R26).
    if (list().chosen.primary()->kind == RowKind::original)
        if (const auto first = list().pages.find (0); first != list().pages.end())
            for (std::size_t i = 0; i < first->second.size(); ++i) if (first->second[i].id == list().chosen.primary()->id) list().selected = (int) i;
    list().notShown = -1;
    list().resultCountWanted = list().resultKeepSelection = true;
    startResultCount();
}

AppModel::Wanted AppModel::wantedRows (bool keepCurrent)
{
    Wanted w;
    if (keepCurrent) w.current = selectedId();
    if (list().chosen.empty()) return w;
    if (keepCurrent && list().chosen.primary()->kind == RowKind::original) w.primary = list().chosen.primary()->id;
    for (const auto& r : list().chosen.items()) if (r.kind == RowKind::original) w.chosenIds.push_back (r.id); else ++w.others;
    return w;
}

AppModel::Found AppModel::findRows (search::Engine& engine, const search::Query& q, const Wanted& w, const std::function<bool()>& stop)
{
    Found f;
    if (w.primary) f.at = engine.indexOf (q, *w.primary);
    const bool primaryListed = f.at.has_value();
    if (! f.at && w.current && w.current != w.primary && ! stop()) f.at = engine.indexOf (q, *w.current);
    if (w.chosenIds.empty() || stop()) { f.hidden = w.others; return f; }
    if (w.chosenIds.size() == 1 && w.primary == w.chosenIds.front()) { f.hidden = w.others + (primaryListed ? 0 : 1); return f; }
    std::unordered_set<std::int64_t> missing (w.chosenIds.begin(), w.chosenIds.end());
    for (const auto id : search::allResultIds (engine, q)) missing.erase (id);
    f.hidden = w.others + (std::int64_t) missing.size();
    return f;
}

bool AppModel::selectBySubstring (const std::string& fragment)
{
    for (int i = 0; i < (int) std::min<std::int64_t> (list().total, 2000); ++i)
        if (auto* r = row (i); r && r->filename.find (fragment) != std::string::npos) { select (i, false); return true; }
    return false;
}

void AppModel::refresh (bool keepSelection)
{
    StallScope stallScope ("refresh results");
    treeDirty = true;
    sidebarCountsWanted = true;      // SV-R26: the sidebar's numbers again, on the worker (startCounts)
    clearSmartCounts();
    // The Groups list one message later (once for several refreshes): a scan refreshes every 1.5 s, and two long lists made
    // again in one go would hold the interface for both.
    { const ListScope here (*this, ListId::library); refreshList (keepSelection); }
    if (groupsOpen)
    {
        if (synchronousCounts) { const ListScope here (*this, ListId::groups); refreshList (keepSelection); }
        else if (! std::exchange (groupsRefreshPosted, true))
            juce::MessageManager::callAsync ([this, flag = alive]
            {
                if (! flag->load()) return;
                groupsRefreshPosted = false;
                if (! groupsOpen) return;
                StallScope scope ("refresh the Groups list");
                const ListScope here (*this, ListId::groups);
                refreshList (true);
                if (list().manualRowsRunning) return;   // the rows as they are stay on screen until the new ones are read
                startResultCount();
                notify (onResults);            // as refresh(): the chosen row stays, so the information is not made again for this
            });
    }
    // While a scan adds files, the Review badge is recounted at most every 10 s; at once otherwise.
    const double nowS = StallMonitor::nowMs() / 1000.0;
    if (! scanRunning() || nowS - lastReviewCount > 10.0) { reviewCountWanted = true; lastReviewCount = nowS; }
    forEachList ([this] { startResultCount(); });
    startCounts();
    // The Groups half is not drawn for this: its list follows with the message above, its tree when the counts come or, after an
    // organisation change, now. Drawing all of the window at once and then the lower list again held it for over 50 ms.
    belowFollows = groupsOpen && groupsRefreshPosted && ! nodesDirty;
    notify (onResults);
    notify (onData);
    belowFollows = false;
}

void AppModel::refreshList (bool keepSelection)
{
    if (list().manual)
    {
        if (currentList() == ListId::groups && (int) list().manualRows.size() > longFolder && ! synchronousCounts) { readManualRowsLater(); return; }
        const auto key = selectedManualKey();
        list().pages.clear();
        if (! buildManualOrder()) { runQuery(); return; }   // the node no longer lists its own items (gone, or it has sub-folders now)
        list().total = (std::int64_t) list().manualRows.size();
        if (keepSelection) reselectManual (key);
        if (list().selected >= list().total) list().selected = (int) list().total - 1;
    }
    else if (list().smartAny)
    {
        const auto id = selectedId();
        list().pages.clear();
        evaluateSmartAny (keepSelection ? id : std::nullopt, false);    // the current rows stay listed until the new ones arrive
        if (list().selected >= list().total) list().selected = (int) list().total - 1;
    }
    else
    {
        // SV-R26 (Stream A, 14 December 2026): the result count, and where the selected sample now is, are made
        // on the worker (startResultCount); the browser keeps its rows and count until they arrive. On the
        // message thread they took 75-83 ms over 214,388 rows, at every refresh (every 1.5 s during a scan).
        list().resultCountWanted = true;
        list().resultKeepSelection = list().resultKeepSelection || keepSelection;
    }
}

void AppModel::updateReviewCount()
{
    // SV-R28: the badge counts exactly what the Review list shows (music is not reviewed for
    // instrument categories), and it is counted when the data changes, not on every status tick.
    // SV-R26 (Stream A, 14 December 2026): on the worker (startCounts); over 214,388 rows it took
    // 184-250 ms on the message thread, on every refresh.
    reviewCountWanted = true;
    startCounts();
}

// SV-R26 (Stream A, 14 December 2026): the counts the interface shows (search::countForInterface: the
// Review badge, All Samples, each collection and smart folder, each library and folder) are made on a
// worker with its own read-only connection, as Stream B's organisation sidebar counts are. One count runs
// at a time. Data that changes while it runs (every 1.5 s during a scan, an edit) does not restart it: one
// more count follows when it ends, so the worker never falls behind a scan and the numbers shown are at
// most one count old. Closing the model stops it between queries; the application waits for it on exit.
void AppModel::startCounts (bool inSidebarRebuild)
{
    // Integration: the application's sidebar is stream B's organisation sidebar, which makes its own numbers
    // on its own worker (countNodesLater); the Phase 1 sidebar's are counted only while it is shown.
    if (organisationUi) sidebarCountsWanted = false;
    if (! sidebarCountsWanted && ! reviewCountWanted) return;
    if (countsInline)
    {
        // Screenshots and measurements: at once, on the calling thread (the numbers must be in the image),
        // where Phase 1 made them: the Review count in the refresh, the sidebar's in its rebuild (the
        // "before" of --measure-interface).
        if (reviewCountWanted)
        {
            StallScope scope ("count review queue");
            reviewCountWanted = false;
            ++inlineCountRuns;
            applyCounts (search::countForInterface (*db, false, true));
        }
        if (sidebarCountsWanted && inSidebarRebuild)
        {
            StallScope scope ("count sidebar");
            sidebarCountsWanted = false;
            ++inlineCountRuns;
            shownCounts = search::countForInterface (*db, true, false);   // inside tree(), which draws them
        }
        return;
    }
    if (countsRunning) return;                 // counted again when the running count ends
    const bool sidebar = sidebarCountsWanted, review = reviewCountWanted;
    sidebarCountsWanted = reviewCountWanted = false;
    countsRunning = true;
    const auto flag = alive;
    background.push_back (std::async (std::launch::async, [this, flag, sidebar, review, file = opts.database]
    {
        search::InterfaceCounts counts;
        bool ok = true;
        try
        {
            auto conn = db::Database::open (file, db::Database::Mode::readOnly);
            counts = search::countForInterface (*conn, sidebar, review, [flag] { return ! flag->load(); });
        }
        catch (const std::exception& e)
        {
            ok = false;
            if (flag->load()) log::warning (std::string ("interface counts failed: ") + e.what());
        }
        // Only the message thread touches the model; a closed model drops the counts.
        juce::MessageManager::callAsync ([this, flag, ok, counts = std::move (counts)]() mutable
        {
            if (! flag->load()) return;
            StallScope scope ("interface counts arrived");
            countsRunning = false;
            if (ok) { ++workerCountRuns; applyCounts (std::move (counts)); }
            startCounts();                     // the data changed meanwhile: count once more
        });
    }));
}

void AppModel::waitForBackgroundJobs()
{
    for (auto& f : background)
        if (f.valid()) f.wait();
    if (changeCheck.valid()) changeCheck.wait();
    if (volumeCheck.valid()) volumeCheck.wait();
    if (perfThread.joinable()) perfThread.join();
}

int AppModel::backgroundJobsRunning() const
{
    auto running = [] (const auto& f) { return f.valid() && f.wait_for (std::chrono::seconds (0)) != std::future_status::ready; };
    int n = 0;
    for (const auto& f : background)
        if (running (f)) ++n;
    if (running (changeCheck)) ++n;
    if (running (volumeCheck)) ++n;
    if (perfThread.joinable()) ++n;
    if (worker && worker->running()) ++n;
    return n;
}

AppModel::TeardownCheck::~TeardownCheck()
{
    // The last member, so the first destroyed: no other member has gone yet.
    if (const int n = model.backgroundJobsRunning(); n > 0) model.teardownViolation ("while the interface model's members are destroyed", n);
}

void AppModel::teardownViolation (const char* where, int jobs) const
{
    const std::string what = "exit: " + std::to_string (jobs) + " background job(s) still running " + where + " (AppModel's exit rule)";
    log::error (what);
    std::fprintf (stderr, "%s\n", what.c_str());
    if (abortOnTeardownViolation.load()) { std::fflush (stderr); std::abort(); }
    jassertfalse;
}

// SV-R26 (Stream A, 14 December 2026): a refresh's count of the browser's results, and the selected sample's
// new place in them (one indexOf query), on a worker with its own read-only connection, as the interface
// counts are. One at a time; a refresh meanwhile asks for one more. A new search or source (runQuery) makes
// its own count at once and drops this one (queryGeneration). If the user moved the selection meanwhile,
// only the count is taken: the rows and the selection stay as the user sees them until the next refresh.
void AppModel::startResultCount()
{
    if (! list().resultCountWanted) return;
    if (countsInline)
    {
        // Screenshots and measurements: at once, on the calling thread, as Phase 1 did in refresh.
        StallScope scope ("count results");
        list().resultCountWanted = false;
        ++inlineCountRuns;
        const auto wanted = wantedRows (list().resultKeepSelection);
        list().resultKeepSelection = false;
        const auto n = engineSearch->count (list().parsed.query);
        auto q = list().parsed.query;
        q.expectedMatches = n;
        const auto found = findRows (*engineSearch, q, wanted, [] { return false; });
        applyResultCount (n, found.at, true, found.hidden);
        return;
    }
    if (list().resultCountRunning) return;            // counted again when the running count ends
    auto wanted = wantedRows (list().resultKeepSelection);
    list().resultCountWanted = list().resultKeepSelection = false;
    list().resultCountRunning = true;
    const auto flag = alive;
    const auto which = currentList();          // the result goes to the list it was made for, whichever is active then
    background.push_back (std::async (std::launch::async, [this, flag, which, page = list().lastPage, wanted = std::move (wanted), query = list().parsed.query, generation = list().queryGeneration,
                                                           serial = list().selectionSerial, edits = editSerial, file = opts.database]() mutable
    {
        std::int64_t n = -1;
        Found found;
        std::vector<search::Row> inView;                  // the rows on screen: read here, so that painting them asks no database
        bool ok = true;
        try
        {
            auto conn = db::Database::open (file, db::Database::Mode::readOnly);
            const auto vocabulary = library::Vocabulary::load (*conn);
            search::Engine engine (*conn, vocabulary);
            n = engine.count (query);
            query.expectedMatches = n;
            if (flag->load()) found = findRows (engine, query, wanted, [flag] { return ! flag->load(); });
            if (flag->load() && n > 0) { auto q = query; q.offset = page * pageSize; q.limit = pageSize; inView = engine.run (q); }
        }
        catch (const std::exception& e)
        {
            ok = false;
            if (flag->load()) log::warning (std::string ("result count failed: ") + e.what());
        }
        juce::MessageManager::callAsync ([this, flag, which, ok, n, found, generation, serial, page, edits, inView = std::move (inView)]() mutable
        {
            if (! flag->load()) return;
            const ListScope here (*this, which);
            StallScope scope ("result count arrived");
            list().resultCountRunning = false;
            if (ok && generation == list().queryGeneration)
            {
                ++resultCountRuns;
                const bool unchanged = serial == list().selectionSerial;
                if (unchanged && edits == editSerial && ! inView.empty()) pageInView = std::pair { page, std::move (inView) };
                applyResultCount (n, found.at, unchanged, found.hidden);
                pageInView.reset();
            }
            startResultCount();                // a refresh came meanwhile: count once more
        });
    }));
}

void AppModel::applyResultCount (std::int64_t count, std::optional<std::int64_t> selectedAt, bool selectionUnchanged, std::int64_t hidden)
{
    const auto shownBefore = list().chosen.empty() ? std::optional<RowIdentity>() : identityAt (list().selected);
    list().total = count;
    list().parsed.query.expectedMatches = count;
    if (selectionUnchanged)
    {
        list().pages.clear();                         // the rows as they are now
        if (pageInView) list().pages[pageInView->first] = std::move (pageInView->second);
        if (selectedAt) list().selected = (int) *selectedAt;
        list().notShown = list().chosen.empty() ? 0 : hidden;
    }
    else if (! list().chosen.empty() && list().notShown < 0) list().resultCountWanted = list().resultKeepSelection = true;   // the selection changed meanwhile: count again
    if (list().selected >= list().total) list().selected = (int) list().total - 1;
    notify (onResults);
    if (! list().chosen.empty() && identityAt (list().selected) != shownBefore) selectionShown();   // a search listed the chosen row further down
}

void AppModel::applyCounts (search::InterfaceCounts c)
{
    if (c.reviewCounted) reviewTotal = c.review;
    if (c.sidebarCounted)
    {
        shownCounts = std::move (c);           // (its review part is not used: reviewTotal is the badge's)
        treeDirty = true;                      // drawn again with the new numbers (no new count is asked for)
    }
    notify (onData);                           // the sidebar, and the Review badge at the next status update
}

std::string AppModel::resultSummary() const
{
    std::vector<std::string> online, offline;
    for (auto& l : libraries()) (l.online ? online : offline).push_back (l.name);
    std::string s;
    auto join = [] (const std::vector<std::string>& v)
    {
        std::string r;
        for (std::size_t i = 0; i < v.size(); ++i) r += (i == 0 ? "" : i + 1 == v.size() ? " and " : ", ") + v[i];
        return r;
    };
    // SV-R43: the scope is named first, then where the results come from.
    if (! online.empty()) s = "in all libraries: " + join (online);
    if (! offline.empty()) s += std::string (s.empty() ? "in all libraries " : " ") + "(" + join (offline) + " offline)";
    return s;
}

// ---- search scope (SV-R43) ---------------------------------------------------------------------------
std::int64_t AppModel::allSamplesCount()
{
    // SV-R26: the worker's last count once there is one (the scope menu's "(N files)"); counted here only before.
    if (organisationUi && nodeCounts.all >= 0) return nodeCounts.all;   // stream B's sidebar counts, same query
    if (shownCounts.sidebarCounted) return shownCounts.all;
    return db->scalarInt ("SELECT count(*) FROM sample_files s JOIN libraries l ON l.id = s.library_id WHERE l.enabled = 1 AND s.status <> 'trashed'");
}

std::string AppModel::scopeLabel() const
{
    switch (list().src.kind)
    {
        case SourceKind::all:        return "All libraries";
        case SourceKind::folder:     return list().src.relPath.empty() ? "Library: " + list().src.label : "Folder: " + list().src.label;
        case SourceKind::collection: return "Collection: " + list().src.label;
        case SourceKind::smart:      return "Smart folder: " + list().src.label;
        default:                     return list().src.label.empty() ? std::string ("This view") : list().src.label;
    }
}

std::vector<AppModel::ScopeChoice> AppModel::scopeChoices()
{
    std::vector<ScopeChoice> out;
    ScopeChoice all; all.label = "All libraries"; all.current = list().src.kind == SourceKind::all;
    out.push_back (all);
    // The library and folder in context: the sidebar's, else the selected sample's.
    std::int64_t libId = 0;
    std::string folderRel;
    if (list().src.kind == SourceKind::folder) { libId = list().src.libraryId; folderRel = list().src.relPath; }
    else if (auto* r = row (list().selected)) { libId = r->libraryId; folderRel = r->folder; }
    std::string libName;
    if (libId != 0) { auto st = db->prepare ("SELECT name FROM libraries WHERE id = ?1"); st.bind (1, libId); if (st.step()) libName = st.text (0); }
    ScopeChoice lib;
    lib.enabled = ! libName.empty();
    lib.label = lib.enabled ? "This library: " + libName : std::string ("This library (select a library or a sample first)");
    lib.source.kind = SourceKind::folder; lib.source.libraryId = libId; lib.source.label = libName;
    lib.current = list().src.kind == SourceKind::folder && list().src.relPath.empty();
    out.push_back (lib);
    ScopeChoice folder;
    folder.enabled = ! libName.empty() && ! folderRel.empty();
    const std::string leaf = folderRel.substr (folderRel.rfind ('/') == std::string::npos ? 0 : folderRel.rfind ('/') + 1);
    folder.label = folder.enabled ? "This folder: " + leaf : std::string ("This folder (select a folder or a sample in one first)");
    folder.source.kind = SourceKind::folder; folder.source.libraryId = libId; folder.source.relPath = folderRel; folder.source.label = leaf;
    folder.current = list().src.kind == SourceKind::folder && ! list().src.relPath.empty();
    out.push_back (folder);
    if (list().src.kind != SourceKind::all && list().src.kind != SourceKind::folder)
    {
        ScopeChoice other; other.label = scopeLabel(); other.source = list().src; other.current = true;
        out.push_back (other);
    }
    return out;
}

// ---- sidebar ----------------------------------------------------------------------------------------
const std::vector<TreeItem>& AppModel::tree()
{
    StallScope stallScope ("rebuild sidebar");
    if (! treeDirty) return treeItems;
    if (countsInline) startCounts (true);      // screenshots and measurements only (see startCounts)
    treeDirty = false;
    treeItems.clear();
    ++treeBuilt;
    if (organisationUi) { buildOrganisationTree(); startCounts(); return treeItems; }   // startCounts: the Review badge
    const auto& th = theme();
    {
        // SV-R43: a permanent entry for searching every library at once, above everything else.
        TreeItem all;
        all.kind = TreeItem::Kind::all; all.label = "All Samples"; all.iconKey = "ui.libraries"; all.count = shownCounts.all;
        treeItems.push_back (all);
    }
    // SV-R26: the numbers are the worker's last counts (startCounts); -1 shows none until they arrive.
    const bool counted = shownCounts.sidebarCounted;
    auto countIn = [] (const std::map<std::int64_t, std::int64_t>& m, std::int64_t key, std::int64_t absent)
    {
        const auto it = m.find (key);
        return it == m.end() ? absent : it->second;
    };

    // Collection groups and their nodes (groups render as headings, like "My projects").
    struct Node { std::int64_t id; std::optional<std::int64_t> parent; std::string kind, name; std::optional<std::string> colour, icon; bool collapsed; };
    std::vector<Node> nodes;
    {
        auto st = db->prepare ("SELECT n.id, n.parent_id, n.kind, n.name, n.colour, i.builtin_key, n.collapsed FROM collection_nodes n "
                               "LEFT JOIN icons i ON i.id = n.icon_id WHERE n.trashed_at IS NULL ORDER BY n.sort_key, n.id");
        while (st.step()) nodes.push_back ({ st.int64 (0), st.optInt (1), st.text (2), st.text (3), st.optText (4), st.optText (5), st.int32 (6) == 1 });
    }
    std::function<void (std::optional<std::int64_t>, int)> addChildren = [&] (std::optional<std::int64_t> parent, int depth)
    {
        for (auto& n : nodes)
        {
            if (n.parent != parent) continue;
            TreeItem t;
            t.label = n.name; t.id = n.id; t.depth = depth; t.nodeKind = n.kind; t.collapsed = n.collapsed;
            t.kind = n.kind == "group" ? TreeItem::Kind::heading : n.kind == "smart_folder" ? TreeItem::Kind::smart : TreeItem::Kind::collection;
            if (n.colour) t.colour = juce::Colour::fromString ("ff" + n.colour->substr (1));
            if (n.icon) t.iconKey = *n.icon;
            t.hasChildren = std::any_of (nodes.begin(), nodes.end(), [&] (const Node& c) { return c.parent == n.id; });
            if (t.kind == TreeItem::Kind::collection) { const auto c = countIn (shownCounts.collections, n.id, 0); if (c > 0) t.count = c; }
            if (t.kind == TreeItem::Kind::smart)
            {
                auto sq = db->prepare ("SELECT query_json FROM saved_queries WHERE node_id = ?1");
                sq.bind (1, n.id);
                if (sq.step())
                    if (auto j = json::parse (sq.text (0)))
                    {
                        t.relPath = (*j)["text"].asString();
                        t.count = countIn (shownCounts.smartFolders, n.id, -1);
                    }
            }
            treeItems.push_back (t);
            if (! n.collapsed) addChildren (n.id, n.kind == "group" ? depth : depth + 1);
        }
    };
    addChildren (std::nullopt, 0);

    // Physical libraries and their folders.
    TreeItem heading; heading.kind = TreeItem::Kind::heading; heading.label = "Libraries"; heading.id = -1;
    treeItems.push_back (heading);
    libraryCheckWanted = true;                 // SV-R26: the roots checked on disk again, on the worker
    checkLibrariesLater();
    for (auto& l : libraries())
    {
        TreeItem li;
        li.kind = TreeItem::Kind::library; li.label = l.name + (l.enabled ? "" : " (disabled)"); li.libraryId = l.id; li.id = l.id; li.offline = ! l.online || ! l.enabled;
        li.colour = l.colour ? juce::Colour::fromString ("ff" + l.colour->substr (1)) : th.colour (C::sky);
        li.count = counted ? countIn (shownCounts.libraries, l.id, -1) : -1;   // -1: added since the last count
        auto rootCollapsed = db->prepare ("SELECT collapsed FROM folders WHERE library_id = ?1 AND rel_path = ''");
        rootCollapsed.bind (1, l.id);
        li.collapsed = rootCollapsed.step() ? rootCollapsed.int32 (0) == 1 : false;
        li.hasChildren = true;
        treeItems.push_back (li);
        if (li.collapsed) continue;
        // Folders, depth-first, skipping descendants of collapsed folders; counts include subfolders.
        auto st = db->prepare ("SELECT f.id, f.rel_path, f.name, f.depth, f.collapsed, f.colour, 0,"
                               " EXISTS (SELECT 1 FROM folders c WHERE c.parent_id = f.id)"
                               " FROM folders f WHERE f.library_id = ?1 AND f.rel_path <> '' ORDER BY f.rel_path COLLATE NOCASE");
        st.bind (1, l.id);
        std::string collapsedPrefix;
        while (st.step())
        {
            const std::string rel = st.text (1);
            if (! collapsedPrefix.empty() && startsWith (rel, collapsedPrefix)) continue;
            collapsedPrefix.clear();
            TreeItem f;
            f.kind = TreeItem::Kind::folder; f.id = st.int64 (0); f.libraryId = l.id; f.relPath = rel; f.label = st.text (2);
            f.depth = st.int32 (3); f.collapsed = st.int32 (4) == 1; f.count = counted ? countIn (shownCounts.folders, f.id, -1) : -1; f.hasChildren = st.int32 (7) == 1;
            if (! st.isNull (5)) f.colour = juce::Colour::fromString ("ff" + st.text (5).substr (1));
            treeItems.push_back (f);
            if (f.collapsed && f.hasChildren) collapsedPrefix = rel + "/";
        }
    }
    startCounts();                             // SV-R26: new numbers when the data changed
    return treeItems;
}

void AppModel::toggleCollapsed (const TreeItem& item)
{
    if (organisationUi && item.kind == TreeItem::Kind::heading && item.id == -1)
    {
        // The Libraries heading folds the physical libraries away (interface state, not stored).
        librariesHeadingCollapsed = ! librariesHeadingCollapsed;
        treeDirty = true;
        notify (onData);
        return;
    }
    if (refuseWhileOrganisationJob ("Could not change the sidebar")) return;   // SV-R26 (writesBlocked)
    // One writer for collapsed state (Stream B): the Organiser, recorded in the undo history.
    using Target = virt::Organiser::CollapseTarget;
    Target target;
    if (item.kind == TreeItem::Kind::folder) target = { Target::Kind::folder, item.id };
    else if (item.kind == TreeItem::Kind::library) target = { Target::Kind::library, item.libraryId };
    else if (item.id > 0) target = { Target::Kind::node, item.id };
    else return;
    auto r = undoSession->organisation ([&]
    {
        auto t = organiser->toggleCollapsed (target);
        return t ? sv::Result<void>() : sv::Result<void> (t.error());
    });
    // A library not scanned yet has no root folder row: nothing to collapse, as in Phase 1.
    if (! r && r.error().code != virt::errc::notFound)
    {
        editError = "Could not change the sidebar: " + r.error().message;
        log::error (editError);
        notify (onStatus);
    }
    // SV-R26 (Stream A): the Phase 1 sidebar does not count a folded library's folders; expanded, it does.
    if (item.kind == TreeItem::Kind::library) sidebarCountsWanted = true;
    treeDirty = nodesDirty = true;
    notify (onData);
}

const std::vector<virt::AreaRow>& AppModel::areaRows (virt::Area area)
{
    const auto version = organisationVersion();      // not every count and refresh: 5,000 rows take 18 ms to read
    auto& a = areasRead[area];
    if (a.built == version) return a.rows;
    StallScope scope ("read the Groups tree");
    a.built = version;
    auto r = virt::areaTree (*organiser, area);
    if (r) a.rows = std::move (*r);
    else { a.rows.clear(); log::error ("the organisation could not be read: " + r.error().message); }
    return a.rows;
}

// ---- organisation sidebar (Stream B, D-34 screen 01) --------------------------------------------------
// The tree of the approved screens: top-level groups are headings; a group inside a group is a row; every
// node row has a disclosure slot, its icon (built-in, or the stored canonical PNG of a custom icon) in its
// colour, and the number of samples it holds with everything inside it. Smart folders count with their
// stored rules (SmartQuery, All or Any, D-38). The physical libraries follow under a Libraries heading.
void AppModel::buildOrganisationTree()
{
    const auto& th = theme();
    {
        TreeItem all;
        all.kind = TreeItem::Kind::all; all.label = "All Samples"; all.iconKey = "ui.libraries";
        all.count = -1;                       // from the worker, with the other counts (set below)
        treeItems.push_back (all);
    }
    struct Node { std::int64_t id; std::optional<std::int64_t> parent; std::string kind, name; std::optional<std::string> colour, icon, iconSha; bool collapsed; };
    std::vector<Node> nodes;
    if (! groupsApart)
    {
        auto st = db->prepare ("SELECT n.id, n.parent_id, n.kind, n.name, n.colour, i.builtin_key, i.sha256, n.collapsed FROM collection_nodes n "
                               "LEFT JOIN icons i ON i.id = n.icon_id WHERE n.trashed_at IS NULL ORDER BY n.sort_key, n.id");
        while (st.step()) nodes.push_back ({ st.int64 (0), st.optInt (1), st.text (2), st.text (3), st.optText (4), st.optText (5), st.optText (6), st.int32 (7) == 1 });
    }
    // Counts come from the worker (countNodesLater); until the first arrive, rows show none.
    if (nodeCountsWanted) countNodesLater();
    treeItems.front().count = nodeCounts.all;
    auto countOf = [&] (std::int64_t id) { auto c = nodeCounts.nodes.find (id); return c == nodeCounts.nodes.end() ? std::int64_t (-1) : c->second; };
    // What each node holds, in order: looked up, not searched for (at 5,000 nodes the search took 29 ms a time, D-59).
    std::map<std::optional<std::int64_t>, std::vector<const Node*>> inside;
    for (const auto& n : nodes) inside[n.parent].push_back (&n);
    std::function<void (std::optional<std::int64_t>, int)> addChildren = [&] (std::optional<std::int64_t> parent, int depth)
    {
        const auto here = inside.find (parent);
        if (here == inside.end()) return;
        for (const auto* node : here->second)
        {
            const auto& n = *node;
            TreeItem t;
            t.label = n.name; t.id = n.id; t.depth = depth; t.nodeKind = n.kind; t.collapsed = n.collapsed;
            t.hasChildren = inside.find (n.id) != inside.end();
            if (n.colour) t.colour = juce::Colour::fromString ("ff" + n.colour->substr (1));
            if (n.icon) t.iconKey = *n.icon;
            if (n.iconSha && ! icons.empty()) t.customIcon = (icons / (*n.iconSha + ".png")).string();
            int childDepth = depth + 1;
            if (n.kind == "group")
            {
                t.kind = TreeItem::Kind::heading;
                t.subgroup = parent.has_value();
                if (! t.subgroup) childDepth = depth;          // a top-level group is a heading: its rows start at the left
            }
            else if (n.kind == "smart_folder")
            {
                t.kind = TreeItem::Kind::smart;
                if (t.iconKey.empty() && t.customIcon.empty()) t.iconKey = "ui.smart";   // as drawn: the filter icon
                auto sq = db->prepare ("SELECT query_json FROM saved_queries WHERE node_id = ?1");
                sq.bind (1, n.id);
                if (sq.step())
                    if (const auto parsed = search::parseSmartQuery (sq.text (0)); parsed.query) t.relPath = parsed.query->text;
                t.count = countOf (n.id);
            }
            else
            {
                t.kind = TreeItem::Kind::collection;
                t.count = countOf (n.id);
            }
            treeItems.push_back (t);
            if (! n.collapsed) addChildren (n.id, childDepth);
        }
    };
    addChildren (std::nullopt, 0);

    // Stream B (D-51; doc 10 §2): "Recently deleted" while it holds virtual samples; it opens their list.
    if (const auto deleted = db->scalarInt ("SELECT count(*) FROM virtual_samples WHERE trashed_at IS NOT NULL"); deleted > 0)
    {
        TreeItem rd;
        rd.kind = TreeItem::Kind::collection;
        rd.id = recentlyDeletedRowId;
        rd.label = "Recently deleted";
        rd.iconKey = "ui.restore";
        rd.count = deleted;
        treeItems.push_back (rd);
    }

    // SV-BETA-001 (D-57): a library that has never had a group had nowhere to make one (the "+" is on a group's heading).
    // This row is always there, after whatever the organisation holds. It makes nothing by itself: nothing is added to
    // the library, at any launch, until the person chooses it. With Groups apart, its "+" and the Collections tab's do this.
    if (! groupsApart)
    {
        TreeItem add;
        add.kind = TreeItem::Kind::collection;
        add.id = newRootRowId;
        add.label = "New group or collection\xE2\x80\xA6";
        add.iconKey = "ui.plus";
        add.count = -1;
        treeItems.push_back (add);
    }
    TreeItem heading; heading.kind = TreeItem::Kind::heading; heading.label = "Libraries"; heading.id = -1;
    heading.collapsed = librariesHeadingCollapsed;
    if (! groupsApart) treeItems.push_back (heading);          // with Groups apart it is the Sidebar's own heading, and always open
    libraryCheckWanted = true;                 // SV-R26 (stream A): the roots checked on disk again, on the worker
    checkLibrariesLater();
    if (librariesHeadingCollapsed && ! groupsApart) return;
    for (auto& l : libraries())
    {
        TreeItem li;
        li.kind = TreeItem::Kind::library; li.label = l.name + (l.enabled ? "" : " (disabled)"); li.libraryId = l.id; li.id = l.id; li.offline = ! l.online || ! l.enabled;
        li.colour = l.colour ? juce::Colour::fromString ("ff" + l.colour->substr (1)) : th.colour (C::sky);
        li.iconKey = "ui.libraries";
        if (nodeCounts.all >= 0) { auto c = nodeCounts.libraries.find (l.id); li.count = c == nodeCounts.libraries.end() ? 0 : c->second; }
        auto rootCollapsed = db->prepare ("SELECT collapsed FROM folders WHERE library_id = ?1 AND rel_path = ''");
        rootCollapsed.bind (1, l.id);
        li.collapsed = rootCollapsed.step() ? rootCollapsed.int32 (0) == 1 : false;
        li.hasChildren = true;
        treeItems.push_back (li);
        if (li.collapsed) continue;
        // The folder rows; their counts (everything inside) come from the worker with the others.
        auto st = db->prepare ("SELECT f.id, f.rel_path, f.name, f.depth, f.collapsed, f.colour, 0,"
                               " EXISTS (SELECT 1 FROM folders c WHERE c.parent_id = f.id)"
                               " FROM folders f WHERE f.library_id = ?1 AND f.rel_path <> '' ORDER BY f.rel_path COLLATE NOCASE");
        st.bind (1, l.id);
        std::string collapsedPrefix;
        while (st.step())
        {
            const std::string rel = st.text (1);
            if (! collapsedPrefix.empty() && startsWith (rel, collapsedPrefix)) continue;
            collapsedPrefix.clear();
            TreeItem f;
            f.kind = TreeItem::Kind::folder; f.id = st.int64 (0); f.libraryId = l.id; f.relPath = rel; f.label = st.text (2);
            f.depth = st.int32 (3); f.collapsed = st.int32 (4) == 1; f.hasChildren = st.int32 (7) == 1;
            if (auto c = nodeCounts.folders.find (f.id); c != nodeCounts.folders.end()) f.count = c->second;
            f.iconKey = "ui.folder";
            if (! st.isNull (5)) f.colour = juce::Colour::fromString ("ff" + st.text (5).substr (1));
            treeItems.push_back (f);
            if (f.collapsed && f.hasChildren) collapsedPrefix = rel + "/";
        }
    }
}

std::optional<std::size_t> AppModel::topLevelPosition()
{
    const auto top = organiser->children (std::nullopt);
    if (! top) return std::nullopt;
    for (std::size_t i = 0; i < top->size(); ++i)
        if (const auto info = organiser->node ((*top)[i]); info && info->kind == virt::NodeKind::group) return i;
    return std::nullopt;
}

std::optional<std::int64_t> AppModel::createNode (std::optional<std::int64_t> parentGroup, virt::NodeKind kind)
{
    if (refuseWhileOrganisationJob ("Could not create it")) return std::nullopt;   // SV-R26 (writesBlocked)
    virt::NewNode n;
    n.kind = kind;
    if (parentGroup) n.parent = virt::NodeId { *parentGroup };
    else if (kind != virt::NodeKind::group) n.position = topLevelPosition();
    n.name = kind == virt::NodeKind::collection ? "New collection" : kind == virt::NodeKind::songProject ? "New song project"
           : kind == virt::NodeKind::packProject ? "New sample pack project" : kind == virt::NodeKind::group ? "New group" : "New folder";
    auto r = undoSession->organisation ([&]
    {
        auto created = organiser->create (n);
        if (created) n.parent = *created;            // remember the new id
        return created ? sv::Result<void>() : sv::Result<void> (created.error());
    });
    treeDirty = nodesDirty = true;
    notify (onData);
    if (! r) return std::nullopt;
    return n.parent->value;
}

std::optional<std::int64_t> AppModel::createSmartFolder (const std::string& name, std::optional<std::int64_t> parent, const search::SmartQuery& q,
                                                         const std::optional<std::string>& colour, std::string& error, std::optional<std::int64_t> iconId)
{
    StallScope scope ("create smart folder");
    if (auto why = writesBlocked()) { error = *why; return std::nullopt; }   // SV-R26
    std::optional<virt::NodeId> parentId;
    if (parent) parentId = virt::NodeId { *parent };
    std::optional<std::int64_t> created;
    // Stream B (D-51; screen 05 deviation 8): the folder and its colour are one undo step.
    auto r = undoSession->organisation ([&]
    {
        return organiser->batch ("New smart folder \xE2\x80\x9C" + name + "\xE2\x80\x9D", [&]() -> sv::Result<void>
        {
            auto c = organiser->createSmartFolder (name, parentId, q, parentId ? std::nullopt : topLevelPosition());
            if (! c) return c.error();
            created = c->value;
            if (colour)
                if (auto x = organiser->setColour (*c, colour); ! x) return x;
            if (iconId) return organiser->setIcon (*c, iconId);
            return {};
        });
    });
    if (! r) { error = r.error().message; return std::nullopt; }
    afterOrganisationChange();
    return created;
}

bool AppModel::updateSmartFolder (std::int64_t id, const std::string& name, std::optional<std::int64_t> parent, const search::SmartQuery& q,
                                  const std::optional<std::string>& colour, std::string& error, bool setIcon, std::optional<std::int64_t> iconId)
{
    StallScope scope ("save smart folder");
    if (auto why = writesBlocked()) { error = *why; return false; }   // SV-R26
    const virt::NodeId node { id };
    auto current = organiser->node (node);
    if (! current) { error = current.error().message; return false; }
    // Stream B (D-51; screen 05 deviation 8): the rules, name, place and colour are saved as one undo step.
    const std::optional<std::int64_t> currentParent = current->parent ? std::optional<std::int64_t> (current->parent->value) : std::nullopt;
    auto r = undoSession->organisation ([&]
    {
        return organiser->batch ("Edit smart folder \xE2\x80\x9C" + current->name + "\xE2\x80\x9D", [&]() -> sv::Result<void>
        {
            if (auto stored = organiser->smartQuery (node); ! stored || ! (*stored == q))
                if (auto x = organiser->setSmartQuery (node, q); ! x) return x;
            if (current->name != name)
                if (auto x = organiser->rename (node, name); ! x) return x;
            if (currentParent != parent)
            {
                std::optional<virt::NodeId> to; if (parent) to = virt::NodeId { *parent };
                if (auto x = organiser->move (node, to, std::nullopt); ! x) return x;
            }
            if (current->colour != colour)
                if (auto x = organiser->setColour (node, colour); ! x) return x;
            const std::optional<std::int64_t> currentIcon = current->icon ? std::optional<std::int64_t> (current->icon->id) : std::nullopt;
            if (setIcon && currentIcon != iconId) return organiser->setIcon (node, iconId);
            return {};
        });
    });
    if (! r) error = r.error().message;
    const bool ok = r.ok();
    afterOrganisationChange();
    return ok;
}

bool AppModel::organise (const std::string& what, const std::function<sv::Result<void>()>& change)
{
    if (refuseWhileOrganisationJob (what)) return false;
    StallScope scope ("organisation change");
    auto r = undoSession->organisation (change);
    if (! r)
    {
        editError = what + ": " + r.error().message;
        log::error (editError);
        treeDirty = nodesDirty = true;
        notify (onStatus);
        notify (onData);
        return false;
    }
    afterOrganisationChange();
    return true;
}

// D-61: a refresh (a scan, every 1.5 s) of a long folder below. Its samples' rows are read on a worker with a connection of its
// own; the list keeps its rows until they arrive. One at a time; a refresh meanwhile asks for one more. Rows read before an
// edit or an organisation change are not used but read again; those of a folder no longer shown are dropped.
void AppModel::readManualRowsLater()
{
    if (list().manualRowsRunning) { list().manualRowsWanted = true; return; }
    list().manualRowsRunning = true;
    list().manualRowsWanted = false;
    const auto which = currentList();
    const auto flag = alive;
    background.push_back (std::async (std::launch::async, [this, flag, which, query = manualQuery (list().src.nodeId), node = list().src.nodeId,
                                                           generation = list().queryGeneration, serial = editSerial, file = opts.database]
    {
        std::vector<search::Row> rows;
        std::vector<virt::ItemInfo> items;
        bool ok = true;
        try
        {
            auto conn = db::Database::open (file, db::Database::Mode::readOnly);
            const auto vocabulary = library::Vocabulary::load (*conn);
            if (flag->load()) rows = search::Engine (*conn, vocabulary).run (query);
            if (flag->load()) if (auto read = virt::Organiser (*conn).items (virt::NodeId { node })) items = std::move (*read);
        }
        catch (const std::exception& e)
        {
            ok = false;
            if (flag->load()) log::warning (std::string ("the rows of a folder could not be read: ") + e.what());
        }
        juce::MessageManager::callAsync ([this, flag, which, ok, node, generation, serial, rows = std::move (rows), items = std::move (items)]() mutable
        {
            if (! flag->load()) return;
            StallScope scope ("rows of a long folder arrived");
            const ListScope here (*this, which);
            list().manualRowsRunning = false;
            const bool shown = list().manual && list().manual->node == node && list().queryGeneration == generation;
            const bool old = serial != editSerial;
            if (shown && ok && ! old)
            {
                ++longFolderReads;
                if (manualRowsAsRead (rows, items)) ++longFolderSame;
                else
                {
                    const auto key = selectedManualKey();
                    if (! buildManualOrder (&rows)) { runQuery(); return; }
                    list().pages.clear();
                    list().total = (std::int64_t) list().manualRows.size();
                    reselectManual (key);
                    if (list().selected >= list().total) list().selected = (int) list().total - 1;
                    notify (onResults);
                    if (! key || ! (identityAt (list().selected) == std::optional<RowIdentity> (RowIdentity { key->id, key->kind }))) selectionShown();   // another row stands there now
                }
            }
            const bool again = list().manual && (list().manualRowsWanted || (shown && ok && old));
            list().manualRowsWanted = false;
            if (again) readManualRowsLater();
        });
    }));
}

search::Query AppModel::manualQuery (std::int64_t node)
{
    search::Query q;
    q.collectionNodeId = node;
    q.music = search::Query::Music::include;
    q.limit = 1 << 20;
    return q;
}

/** The saved order this list shows is exactly what was read: the same samples, every field, in the same places, and no
    organisation change since it was made. Most refreshes of a scan change nothing in the folder below; making 3,000 rows and
    drawing them again held the window for nothing. In doubt (edited samples, references not found, Order: Name) it says no. */
bool AppModel::manualRowsAsRead (const std::vector<search::Row>& read, const std::vector<virt::ItemInfo>& items)
{
    if (! list().manual || ! list().manualView || list().manualVersion != organisationVersion()) return false;
    const auto& shown = list().manualRows;
    const auto& m = *list().manual;
    if (m.virtualItems != 0 || m.pendingItems != 0 || shown.size() != items.size()) return false;    // `read` also has the samples of folders inside this one
    std::unordered_map<std::int64_t, const search::Row*> byId;
    byId.reserve (read.size());
    for (const auto& r : read) byId.emplace (r.id, &r);
    for (std::size_t i = 0; i < shown.size(); ++i)
    {
        if (items[i].itemId != m.itemIds[i] || items[i].ref.kind != virt::ItemRef::Kind::sample || items[i].ref.id != shown[i].id) return false;
        const auto f = byId.find (shown[i].id);
        if (f == byId.end() || ! (*f->second == shown[i])) return false;
    }
    return true;
}

bool AppModel::buildManualOrder (std::vector<search::Row>* read)
{
    // Only a node whose own items are what it shows: a collection, or a folder or project without
    // sub-folders (one with sub-folders lists everything inside it, as before).
    StallScope scope ("list in manual order");
    const virt::NodeId node { list().src.nodeId };
    auto info = organiser->node (node);
    if (! info || ! virt::holdsItems (info->kind)) return false;
    if (info->kind != virt::NodeKind::collection && currentList() == ListId::library)      // Groups shows a folder's own samples; its folders are beside them
        if (auto kids = organiser->children (node); ! kids || ! kids->empty()) return false;
    auto items = organiser->items (node);
    if (! items) return false;
    ManualOrder m;
    m.node = list().src.nodeId;
    m.collection = info->kind == virt::NodeKind::collection;
    m.name = info->name;
    m.description = info->description;
    m.colour = info->colour;
    m.icon = info->icon;
    m.kindWord = info->kind == virt::NodeKind::collection ? "Collection" : info->kind == virt::NodeKind::folder ? "Folder" : "Project";
    if (auto label = organiser->label (node)) m.path = label->path;
    std::vector<virt::PendingItem> pending;
    if (auto p = organiser->pendingItems (node)) pending = std::move (*p);
    // The catalogue rows as the search engine gives them (every column the browser shows).
    std::unordered_map<std::int64_t, search::Row> byId;
    std::unordered_map<std::int64_t, std::size_t> engineRank;     // the engine's own order (by name), kept for the sorted view
    auto rows = read != nullptr ? std::move (*read) : engineSearch->run (manualQuery (list().src.nodeId));
    for (auto& r : rows) { const auto id = r.id; engineRank.emplace (id, engineRank.size()); byId.emplace (id, std::move (r)); }
    // A virtual sample (screen 07): its own name, rating and derived length and note, with the category and
    // library of the sample it is made from. Not a catalogue sample: a negative row id.
    auto virtualRow = [&] (std::int64_t virtualId) -> std::optional<search::Row>
    {
        auto st = db->prepare ("SELECT v.name, s.extension, COALESCE(v.out_duration_ms, -1), v.out_root_midi, v.out_bpm, COALESCE(v.rating, 0), v.favourite,"
                               " l.name, l.state, s.library_id, COALESCE(tp.name, ''), COALESCE(tp.slug, ''), fo.rel_path"
                               " FROM virtual_samples v JOIN sample_files s ON s.id = v.source_sample_id JOIN libraries l ON l.id = s.library_id"
                               " JOIN folders fo ON fo.id = s.folder_id"
                               " LEFT JOIN sample_labels lp ON lp.sample_id = s.id AND lp.is_primary = 1 AND lp.state = 'active'"
                               " LEFT JOIN taxonomy tp ON tp.id = lp.taxon_id WHERE v.id = ?1 AND v.trashed_at IS NULL");
        st.bind (1, virtualId);
        if (! st.step()) return std::nullopt;
        search::Row r;
        r.id = -virtualId;
        r.filename = st.text (0) + (st.text (1).empty() ? std::string() : "." + st.text (1));
        r.extension = st.text (1);
        r.durationMs = st.int64 (2);
        if (auto n = st.optInt (3)) r.rootMidi = (int) *n;
        r.bpm = st.optReal (4);
        r.rating = st.int32 (5);
        r.favourite = st.int32 (6) != 0;
        r.libraryName = st.text (7);
        r.libraryOnline = st.text (8) != "offline";
        r.libraryId = st.int64 (9);
        r.categoryName = st.text (10);
        r.categorySlug = st.text (11);
        r.folder = st.text (12);
        r.status = "virtual";
        return r;
    };
    // A reference from a restored backup that matched nothing yet: its name and where it was.
    auto pendingRow = [&] (const virt::PendingItem& p, ManualRow& extra) -> search::Row
    {
        search::Row r;
        r.id = -p.id;
        r.status = "pending";
        const auto ref = json::parse (p.referenceJson);
        if (ref && (*ref)["kind"].asString() == "virtual") { r.filename = (*ref)["name"].asString(); extra.where = "a virtual sample (from the backup)"; }
        else if (ref)
        {
            r.filename = (*ref)["filename"].asString();
            auto rel = (*ref)["relPath"].asString();
            const auto slash = rel.rfind ('/');
            rel = slash == std::string::npos ? std::string() : rel.substr (0, slash);
            std::string where = (*ref)["library"].asString();
            if (! rel.empty()) where += " \xE2\x80\xBA " + std::string (juce::String (rel).replace ("/", juce::String::fromUTF8 (" \xE2\x80\xBA ")).toStdString());
            extra.where = where + " (from the backup)";
        }
        if (r.filename.empty()) r.filename = "A sample from the backup";
        return r;
    };
    // Items and pending references in one saved order (pending ones keep the key they had in the backup).
    list().manualRows.clear();
    std::size_t pi = 0;
    std::set<std::string> offline;
    auto addPending = [&] (const virt::PendingItem& p)
    {
        ManualRow extra;
        extra.kind = ManualRow::Kind::pending;
        list().manualRows.push_back (pendingRow (p, extra));
        m.itemIds.push_back (0);
        m.rows.push_back (extra);
        ++m.pendingItems;
    };
    for (auto& it : *items)
    {
        while (pi < pending.size() && pending[pi].sortKey < it.sortKey) addPending (pending[pi++]);
        std::optional<search::Row> row;
        ManualRow extra;
        if (it.ref.kind == virt::ItemRef::Kind::virtualSample)
        {
            row = virtualRow (it.ref.id);
            extra.kind = ManualRow::Kind::virtualSample;
            extra.links = it.links;
            if (row) { ++m.virtualItems; if (it.links > 1) ++m.linkedItems; }
        }
        else if (auto f = byId.find (it.ref.id); f != byId.end()) { row = std::move (f->second); byId.erase (f); ++m.originals; }   // a folder holds a sample once
        if (! row) continue;
        if (! row->libraryOnline) { ++m.offlineItems; offline.insert (row->libraryName); }
        list().manualRows.push_back (std::move (*row));
        m.itemIds.push_back (it.itemId);
        m.rows.push_back (extra);
    }
    while (pi < pending.size()) addPending (pending[pi++]);
    m.offlineLibraries.assign (offline.begin(), offline.end());
    if (! list().manualView)
    {
        // Screen 07 deviation 8 (Stream B hook): "Order: Name" lists the same rows. Catalogue samples stay in the
        // search engine's order, untouched; virtual samples and references not found are placed among them by
        // name (sv/virtual/SortedView.h). The saved order itself is not changed.
        std::vector<virt::SortedViewRow> named;
        for (auto& r : list().manualRows)
        {
            const auto rank = r.id > 0 ? engineRank.find (r.id) : engineRank.end();
            named.push_back ({ r.filename, rank != engineRank.end() ? std::optional<std::size_t> (rank->second) : std::nullopt });
        }
        const auto order = virt::sortedViewOrder (named);
        std::vector<search::Row> rows; std::vector<std::int64_t> ids; std::vector<ManualRow> extras;
        for (auto i : order) { rows.push_back (std::move (list().manualRows[i])); ids.push_back (m.itemIds[i]); extras.push_back (m.rows[i]); }
        list().manualRows = std::move (rows); m.itemIds = std::move (ids); m.rows = std::move (extras);
    }
    list().manual = std::move (m);
    // A row this list held and no longer holds was taken out of it, deleted or matched: it leaves the selection too, so
    // no later command reaches it. Rows chosen before this node was browsed cannot be here (setSource clears them).
    std::vector<RowIdentity> now;
    for (int i = 0; i < (int) list().manualRows.size(); ++i) if (const auto r = manualIdentity (i)) now.push_back (*r);
    if (list().lastManualNode == list().src.nodeId && ! list().chosen.empty())
    {
        const std::unordered_set<RowIdentity, SelectionSet::Hash> here (now.begin(), now.end()), was (list().lastManualRows.begin(), list().lastManualRows.end());
        list().chosen.keepOnly ([&] (const RowIdentity& r) { return here.count (r) > 0 || was.count (r) == 0; });
    }
    list().lastManualRows = std::move (now);
    list().lastManualNode = list().src.nodeId;
    list().manualVersion = organisationVersion();
    return true;
}

void AppModel::moveManualItem (int from, int to)
{
    if (! list().manual || ! list().manualView || from < 0 || from >= (int) list().manual->itemIds.size() || to < 0 || from == to) return;   // not in the sorted view
    const auto item = list().manual->itemIds[(std::size_t) from];
    if (item <= 0) return;                       // a pending reference keeps the place it had in the backup
    const auto node = virt::NodeId { list().manual->node };
    const ManualKey keep { list().manualRows[(std::size_t) from].id, list().manual->rows[(std::size_t) from].kind, from };
    // Position: the index among the other items (the moved one and pending references left out), as the
    // Organiser counts; `to` is the row's index in the list without it.
    std::size_t position = 0;
    for (int i = 0, k = 0; i < (int) list().manual->itemIds.size() && k < to; ++i)
    {
        if (i == from) continue;
        ++k;
        if (list().manual->itemIds[(std::size_t) i] > 0) ++position;
    }
    organise ("Could not change the order", [&] { return organiser->moveItems ({ item }, node, position); });
    reselectManual (keep);
    notify (onSelection);
}

std::optional<std::int64_t> AppModel::sampleIdForPath (const std::filesystem::path& file)
{
    const auto target = file.lexically_normal().generic_string();
    for (auto& l : libraries())                // SV-R26: roots only, no disk (this runs on every mouse move of a drag)
    {
        const auto root = l.root.lexically_normal().generic_string();
        if (root.empty() || target.size() <= root.size() + 1 || target.compare (0, root.size(), root) != 0 || target[root.size()] != '/') continue;
        auto st = db->prepare ("SELECT id FROM sample_files WHERE library_id = ?1 AND rel_path = ?2 AND status <> 'trashed'");
        st.bind (1, l.id).bind (2, target.substr (root.size() + 1));
        if (st.step()) return st.int64 (0);
    }
    return std::nullopt;
}

void AppModel::showSmartQuery (const search::SmartQuery& q, const std::string& label)
{
    const ListScope here (*this, scoped.value_or (ListId::library));
    list().transientSmart = q;
    Source s;
    s.kind = SourceKind::smart;
    s.nodeId = 0;
    s.label = label;
    setSource (s);
}

void AppModel::startBackgroundJob (std::function<void (db::Database&)> job)
{
    background.push_back (std::async (std::launch::async, [job = std::move (job), file = opts.database]
    {
        try
        {
            auto conn = db::Database::open (file, db::Database::Mode::readOnly);
            job (*conn);
        }
        catch (const std::exception& e) { log::warning (std::string ("background job: ") + e.what()); }
    }));
}

void AppModel::evaluateSmartAny (std::optional<std::int64_t> keepSelected, bool restart)
{
    if (synchronousCounts)
    {
        StallScope scope ("smart folder rows (screenshots and measurements)");
        list().smartRows = search::resultRows (*engineSearch, *list().smartAny);
        list().smartPending = false;
        list().total = (std::int64_t) list().smartRows.size();
        placeCurrentRow();
        return;
    }
    if (! list().smartEvaluator) list().smartEvaluator = std::make_unique<search::SmartEvaluator> (opts.database);
    // A new folder or new rules supersede what is running. A data change (every 1.5 s during a scan, an
    // edit) does not restart a running evaluation: one more follows when it ends, so the worker never
    // queues up behind a scan and the rows shown are at most one evaluation old.
    if (! restart && list().smartPending) { list().smartAnyDirty = true; list().smartAnyKeep = keepSelected; return; }
    list().smartAnyDirty = false;
    list().smartPending = true;
    const auto flag = alive;
    const auto which = currentList();
    list().smartEvaluator->start (list().smartAnyQuery, list().smartAny->query.also, list().hideOffline, [this, flag, which, keepSelected] (search::SmartEvaluator::Result r)
    {
        // On the worker: hand the rows to the message thread; a newer evaluation or a closed model drops them.
        juce::MessageManager::callAsync ([this, flag, which, keepSelected, r = std::move (r)]() mutable
        {
            if (! flag->load()) return;
            const ListScope here (*this, which);
            if (! list().smartAny || ! list().smartEvaluator || r.generation != list().smartEvaluator->current()) return;
            StallScope scope ("smart folder rows arrived");
            list().smartPending = false;
            if (! r.problem.empty())
            {
                editError = "The smart folder \u201c" + list().src.label + "\u201d cannot be shown: " + r.problem;
                log::error (editError);
                notify (onStatus);
            }
            list().smartRows = std::move (r.rows);
            list().pages.clear();
            list().total = (std::int64_t) list().smartRows.size();
            placeCurrentRow();
            if (keepSelected && (list().chosen.empty() || indexOfRow (*list().chosen.primary()) < 0))
                for (std::size_t i = 0; i < list().smartRows.size(); ++i) if (list().smartRows[i].id == *keepSelected) { list().selected = (int) i; break; }
            notify (onResults);
            selectionShown();
            if (list().smartAnyDirty) evaluateSmartAny (list().smartAnyKeep ? list().smartAnyKeep : selectedId(), true);
        });
    });
}

namespace {
// Every organisation node's count: items with everything inside (one recursive query), and each smart
// folder by its rules (search::resultCount: the engine's count for All, the union for Any). Then All
// Samples, each library and each folder, with the Phase 1 sidebar's queries (AppModel::allSamplesCount
// and buildTree), so the numbers are the same as there.
AppModel::SidebarCounts computeNodeCounts (db::Database& conn, const std::function<bool()>& stop)
{
    AppModel::SidebarCounts out;
    auto st = conn.prepare ("WITH RECURSIVE tree(root, id) AS (SELECT id, id FROM collection_nodes WHERE trashed_at IS NULL AND kind <> 'smart_folder'"
                            " UNION ALL SELECT tree.root, c.id FROM collection_nodes c JOIN tree ON c.parent_id = tree.id WHERE c.trashed_at IS NULL)"
                            " SELECT tree.root, count(i.id) FROM tree LEFT JOIN collection_items i ON i.node_id = tree.id"
                            // Stream B (D-51): a reference to a virtual sample in Recently deleted is hidden, so it is not counted
                            " AND NOT EXISTS (SELECT 1 FROM virtual_samples v WHERE v.id = i.virtual_id AND v.trashed_at IS NOT NULL)"
                            " GROUP BY tree.root");
    while (st.step()) out.nodes[st.int64 (0)] = st.int64 (1);
    const auto vocabulary = library::Vocabulary::load (conn);
    search::Engine engine (conn, vocabulary);
    auto smart = conn.prepare ("SELECT n.id, q.query_json FROM collection_nodes n JOIN saved_queries q ON q.node_id = n.id WHERE n.kind = 'smart_folder' AND n.trashed_at IS NULL");
    while (smart.step())
    {
        if (stop()) return out;
        const auto parsed = search::parseSmartQuery (smart.text (1));
        if (! parsed.query) continue;
        const auto compiled = search::compile (*parsed.query, conn, vocabulary);
        if (compiled.ok()) out.nodes[smart.int64 (0)] = search::resultCount (engine, compiled);
    }
    if (stop()) return out;
    out.all = conn.scalarInt ("SELECT count(*) FROM sample_files s JOIN libraries l ON l.id = s.library_id WHERE l.enabled = 1 AND s.status <> 'trashed'");
    auto libs = conn.prepare ("SELECT library_id, count(*) FROM sample_files WHERE status <> 'trashed' GROUP BY library_id");
    while (libs.step()) out.libraries[libs.int64 (0)] = libs.int64 (1);
    if (stop()) return out;
    auto folders = conn.prepare ("SELECT f.id, (SELECT count(*) FROM sample_files s JOIN folders x ON x.id = s.folder_id WHERE s.library_id = f.library_id"
                                 "   AND (x.rel_path = f.rel_path OR substr(x.rel_path, 1, length(f.rel_path) + 1) = f.rel_path || '/'))"
                                 " FROM folders f WHERE f.rel_path <> ''");
    while (folders.step()) out.folders[folders.int64 (0)] = folders.int64 (1);
    return out;
}
} // namespace

void AppModel::countNodesLater()
{
    nodeCountsWanted = false;
    if (synchronousCounts)
    {
        StallScope scope ("count sidebar (screenshots and measurements)");
        nodeCounts = computeNodeCounts (*db, [] { return false; });
        return;
    }
    if (nodeCountsRunning) { nodeCountsWanted = true; return; }     // one at a time: counted again when this one ends
    nodeCountsRunning = true;
    const auto flag = alive;
    startBackgroundJob ([this, flag] (db::Database& conn)
    {
        SidebarCounts counts;
        bool ok = true;
        try
        {
            search::QueryInterrupt interrupt (conn, [flag] { return ! flag->load(); });   // closing: stop at once
            counts = computeNodeCounts (conn, [flag] { return ! flag->load(); });
        }
        catch (const std::exception& e) { ok = false; if (flag->load()) log::warning (std::string ("sidebar counts failed: ") + e.what()); }
        juce::MessageManager::callAsync ([this, flag, ok, counts = std::move (counts)]() mutable
        {
            if (! flag->load()) return;
            StallScope scope ("sidebar counts arrived");
            nodeCountsRunning = false;
            if (ok) nodeCounts = std::move (counts);
            treeDirty = true;                    // rebuilt with the new counts; asks again if the data changed meanwhile
            notify (onData);
        });
    });
}

// ---- details --------------------------------------------------------------------------------------
// SV-R44: every path to a sample comes from library::SamplePaths (database only: safe here). A file
// found through a Finder alias is opened by the alias's target, never by a path through the alias file.
library::SamplePath AppModel::samplePath (std::int64_t id) { return library::resolveSamplePath (*db, id); }

fs::path AppModel::absolutePath (std::int64_t id) { return samplePath (id).path; }

Detail AppModel::detail (std::int64_t id)
{
    StallScope stallScope ("load sample details");
    Detail d;
    const auto& th = theme();
    auto st = db->prepare ("SELECT s.filename, fo.rel_path, l.name, v.last_mount_path, l.root_rel_path, s.container, s.codec, s.sample_rate, s.bit_depth,"
                           " s.is_float, s.channels, s.duration_ms, s.status, COALESCE(s.content_type_user, s.content_type, ''), s.content_type_user IS NOT NULL,"
                           " COALESCE(s.error_detail, ''), l.purpose, COALESCE(s.content_type_reason, ''), s.duration_ms IS NULL, COALESCE(s.content_type_confidence, 0)"
                           " FROM sample_files s JOIN folders fo ON fo.id = s.folder_id"
                           " JOIN libraries l ON l.id = s.library_id JOIN volumes v ON v.id = l.volume_id WHERE s.id = ?1");
    st.bind (1, id);
    if (! st.step()) return d;
    d.row.id = id; d.row.filename = st.text (0); d.row.folder = st.text (1); d.row.libraryName = st.text (2);
    // Proposed refinement V-4: as in the mockup, the breadcrumb starts at the folder when only one
    // library is registered; with several libraries the library name stays first.
    const bool showLibrary = ! Theme::proposedRefinements() || db->scalarInt ("SELECT count(*) FROM libraries") > 1;
    d.breadcrumb = showLibrary ? st.text (2) : std::string();
    for (auto& part : split (st.text (1), '/'))
        if (! part.empty()) d.breadcrumb += (d.breadcrumb.empty() ? "" : " \xE2\x80\xBA ") + part;
    if (d.breadcrumb.empty()) d.breadcrumb = st.text (2);
    d.absolutePath = pathToUtf8 (samplePath (id).path);   // SV-R44: the file itself, also when found through an alias
    const int rate = st.int32 (7), bits = st.int32 (8), ch = st.int32 (10);
    std::string container = toLower (st.text (5));
    for (auto& c : container) c = (char) std::toupper ((unsigned char) c);
    if (rate > 0)
        d.formatText = container + (bits > 0 ? " " + std::to_string (bits) + "-bit" + (st.int32 (9) ? " float" : "") : "") + " "
                     + fmt1 (rate / 1000.0, rate % 1000 == 0 ? 0 : 1) + " kHz " + (ch == 1 ? "mono" : ch == 2 ? "stereo" : std::to_string (ch) + " ch")
                     + ", " + fmt1 (st.int64 (11) / 1000.0, 2) + " s";
    else if (st.text (12) == "corrupt" || st.text (12) == "unsupported")
        d.formatText = (st.text (12) == "corrupt" ? "Could not be decoded: " : "Not analysed: ") + st.text (15);
    else d.formatText = "Not analysed yet";
    d.status = st.text (12);
    d.durationMs = st.int32 (18) ? -1 : st.int64 (11);
    d.contentType = st.text (13);
    d.contentTypeUser = st.int32 (14) != 0;
    d.referenceLibrary = st.text (16) == "reference";
    d.contentTypeReason = st.text (17);
    d.contentTypeConfidence = d.contentTypeUser ? 1.0 : st.real (19);
    d.row.status = d.status;
    // The content type has its own row in the Info tab (D-26).

    // Category evidence by source (live assertions).
    auto ev = db->prepare ("SELECT a.source, max(a.confidence) FROM assertions a JOIN sample_labels l ON l.sample_id = a.sample_id AND l.taxon_id = a.taxon_id AND l.is_primary = 1 "
                           "WHERE a.sample_id = ?1 AND a.subject = 'label' AND a.superseded_at IS NULL GROUP BY a.source");
    ev.bind (1, id);
    std::map<std::string, double> bySource;
    while (ev.step()) bySource[ev.text (0)] = ev.real (1);
    auto pr = db->prepare ("SELECT t.id, t.slug, t.name, l.confidence, l.source FROM sample_labels l JOIN taxonomy t ON t.id = l.taxon_id "
                           "WHERE l.sample_id = ?1 AND l.is_primary = 1 AND l.state = 'active'");
    pr.bind (1, id);
    if (pr.step())
    {
        d.primaryTaxon = pr.int64 (0);
        const std::string slug = pr.text (1);
        d.primarySlug = slug;
        std::string top = slug.substr (0, slug.find ('.'));
        std::string parentName;
        if (auto t = vocab->bySlug ("category", top)) parentName = t->name;
        d.categoryResult = parentName.empty() || top == slug ? pr.text (2) : parentName + " \xE2\x80\xBA " + pr.text (2);
        d.categoryConfidence = pr.real (3);
        if (pr.text (4) == "user_override" || pr.text (4) == "user_confirmed")
            d.categoryEvidence.push_back ({ "You", 1.0, "set", th.colour (C::sel) });
    }
    if (bySource.count ("filename")) d.categoryEvidence.push_back ({ "Name", bySource["filename"], fmt1 (bySource["filename"], 2), th.colour (C::amber) });
    if (bySource.count ("folder"))   d.categoryEvidence.push_back ({ "Folder", bySource["folder"], fmt1 (bySource["folder"], 2), th.colour (C::gold) });

    // Tempo evidence.
    auto te = db->prepare ("SELECT source, value_num, confidence FROM assertions WHERE sample_id = ?1 AND subject = 'bpm' AND superseded_at IS NULL ORDER BY confidence DESC");
    te.bind (1, id);
    while (te.step())
    {
        const std::string s = te.text (0);
        const std::string label = s == "filename" ? "Name" : s == "folder" ? "Folder" : s == "embedded" ? "Embedded" : s == "user_override" ? "You" : s;
        const juce::Colour c = s == "embedded" ? th.colour (C::sky) : s == "user_override" ? th.colour (C::sel) : th.colour (C::amber);
        d.tempoEvidence.push_back ({ label, te.real (2), fmt1 (te.real (1), te.real (1) == std::floor (te.real (1)) ? 0 : 1), c });
    }
    auto attrs = db->prepare ("SELECT attr_key, value_num, value_text, source, locked, has_conflict FROM sample_attributes WHERE sample_id = ?1 AND value_state = 'known'");
    attrs.bind (1, id);
    while (attrs.step())
    {
        const auto key = attrs.text (0);
        d.attributeSource[key] = attrs.text (3);
        d.attributeLocked[key] = attrs.int32 (4) == 1;
        if (key == "bpm") { d.row.bpm = attrs.real (1); d.tempoResult = fmt1 (attrs.real (1), attrs.real (1) == std::floor (attrs.real (1)) ? 0 : 1) + " BPM";
                            if (attrs.int32 (5)) for (auto& e : d.tempoEvidence) if (e.value + " BPM" != d.tempoResult) { d.tempoAlternative = "alt. " + e.value; break; } }
        if (key == "root_note") d.row.rootMidi = (int) std::lround (attrs.real (1));
        if (key == "pitch_class") d.pitchClass = (int) std::lround (attrs.real (1));
        if (key == "key") d.row.key = attrs.text (2);
    }

    // Measurements (Analysis tab) and the pitch warning.
    // SV-R16, SV-R22: each measurement says whether it is current; an older result is labelled as
    // such (and as queued while a scan will redo it), never shown as current.
    const auto stages = stagesOf (id);
    auto stageOf = [&] (const char* name) -> const library::StageStatus* { for (auto& st : stages) if (st.stage == name) return &st; return nullptr; };
    auto older = [&] (const char* name) -> std::string
    {
        const auto* st = stageOf (name);
        if (! st) return {};
        if (st->state == library::StageState::queued) return " (older method; queued)";
        if (st->state == library::StageState::outdated) return " (older method; rescan to update)";
        return {};
    };
    auto fe = db->prepare ("SELECT peak_dbfs, true_peak_dbtp, rms_dbfs, loudness_lufs, loudness_max_momentary, loudness_range_lu, crest_factor_db,"
                           " dc_offset, clipped_samples, lead_silence_ms, tail_silence_ms, f0_hz, f0_confidence, pitch_stability_cents, detected_midi,"
                           " pitch_gate, algo_version, json_extract(extra_json, '$.decoder'), json_extract(extra_json, '$.loudness_convention'),"
                           " json_extract(extra_json, '$.loudness_note'), dc_uncertainty, dc_method, clip_status, hard_clip_events, clip_event_density,"
                           " clip_affected_pct, clip_longest_ms, json_extract(extra_json, '$.channels') FROM sample_features WHERE sample_id = ?1");
    fe.bind (1, id);
    if (fe.step())
    {
        auto add = [&] (const std::string& k, int col, const std::string& unit, int dec, const std::string& suffix = {})
        { d.measurements.emplace_back (k, fe.isNull (col) ? std::string ("not measured") : fmt1 (fe.real (col), dec) + unit + suffix); };
        add ("Peak", 0, " dBFS", 2); add ("True peak", 1, " dBTP", 2); add ("RMS", 2, " dBFS", 2);
        // SV-R12, D-23 (approved): a sound too short for integrated loudness says so, and the method is shown.
        const std::string lo = older ("loudness");
        if (fe.isNull (3)) d.measurements.emplace_back ("Loudness", fe.isNull (19) ? std::string ("not measured") : "unavailable (" + fe.text (19).substr (0, fe.text (19).find (':')) + ")");
        else add ("Loudness", 3, " LUFS", 1, lo);
        add ("Max momentary", 4, " LUFS", 1); add ("Loudness range", 5, " LU", 1);
        d.measurements.emplace_back ("Loudness method", fe.isNull (18) ? std::string ("BS.1770-4") : fe.text (18));
        if (! fe.isNull (19)) d.measurements.emplace_back ("Loudness note", fe.text (19));
        add ("Crest factor", 6, " dB", 1);

        // DC offset (round 4, Q2): per channel, with its uncertainty and level.
        json::Value chans;
        if (! fe.isNull (27)) if (auto v = json::parse (fe.text (27))) chans = *v;
        const std::string dco = older ("dc");
        if (fe.isNull (20))
            d.measurements.emplace_back ("DC offset", fmt1 (std::abs (fe.real (7)), 4) + dco);
        else
        {
            const auto level = analysis::dcLevel (fe.real (7), fe.real (20), dcThresholds);
            // Round 6: the uncertainty is an estimate (exact only for a pure tone's incomplete cycle),
            // not a guaranteed bound for arbitrary waveforms, and is labelled so.
            d.measurements.emplace_back ("DC offset", fmt1 (fe.real (7), 4) + ", estimated uncertainty " + fmt1 (fe.real (20), 4) + dco);
            d.measurements.emplace_back ("DC level", std::string (analysis::dcLevelName (level)) + (fe.text (21) == "quiet_passages" ? ", from quiet passages" : ""));
            if (chans.isArray() && chans.items().size() > 1)
            {
                std::string per;
                const char* names[] = { "L", "R", "C", "LFE", "Ls", "Rs" };
                std::size_t c = 0;
                for (auto& ch : chans.items())
                {
                    per += (per.empty() ? "" : ", ") + std::string (c < 6 ? names[c] : std::to_string (c + 1).c_str()) + " " + fmt1 (ch["dc"].asNumber(), 4);
                    ++c;
                }
                d.measurements.emplace_back ("DC per channel", per);
            }
        }

        // Clipping (round 4, Q1).
        const std::string co = older ("clipping");
        if (fe.isNull (22)) d.measurements.emplace_back ("Clipping", "not measured by this method" + co);
        else
        {
            const std::string status = fe.text (22);
            std::string text = status == "none" ? "none" : status == "full_scale_peak" ? "none; peaks at full scale"
                             : status == "true_peak_over" ? "none; true peak over 0 dBTP" : status == "suspected_hard_clipping" ? "suspected hard clipping"
                             : status == "over_full_scale_float" ? "float samples over full scale" : status == "inconclusive" ? "inconclusive (lossy)" : status;
            // SV-R29: your acknowledgement is shown beside the measurement, which is unchanged.
            auto ack = db->prepare ("SELECT verdict, measured_with, COALESCE(review_reason, '') FROM warning_acknowledgement_state WHERE sample_id = ?1 AND warning IN ('clipping', 'float_over')");
            ack.bind (1, id);
            if (ack.step())
            {
                text += ack.text (0) == "intentional" ? "; acknowledged by you as intentional" : "; acknowledged by you as acceptable";
                text += " (" + ack.text (1) + ")";
                if (ack.text (2) == "source_changed") text += ", needs review: the file has changed since";
                else if (ack.text (2) == "finding_changed") text += ", needs review: the finding differs from the one acknowledged";
            }
            d.measurements.emplace_back ("Clipping", text + co);
            if (! fe.isNull (23) && fe.int64 (23) > 0)
            {
                d.measurements.emplace_back ("Flat tops", std::to_string (fe.int64 (23)) + (fe.isNull (24) ? std::string() : ", " + fmt1 (fe.real (24), 1) + " per second"));
                if (! fe.isNull (25)) d.measurements.emplace_back ("Samples affected", fmt1 (fe.real (25), 2) + " %");
                if (! fe.isNull (26)) d.measurements.emplace_back ("Longest plateau", fmt1 (fe.real (26), 2) + " ms");
            }
            if (chans.isArray() && chans.items().size() > 1)
            {
                std::string per;
                const char* names[] = { "L", "R", "C", "LFE", "Ls", "Rs" };
                std::size_t c = 0;
                for (auto& ch : chans.items())
                {
                    per += (per.empty() ? "" : ", ") + std::string (c < 6 ? names[c] : "") + " " + std::to_string ((long long) ch["clip_events"].asNumber());
                    ++c;
                }
                if (fe.int64 (23) > 0) d.measurements.emplace_back ("Flat tops per channel", per);
            }
        }
        add ("Leading silence", 9, " ms", 0); add ("Trailing silence", 10, " ms", 0);
        const std::string gate = fe.text (15);
        const std::string po = older ("pitch");
        if (gate == "ok")
        {
            const double midi = fe.real (14);
            d.measurements.emplace_back ("Pitch", fmt1 (fe.real (11), 1) + " Hz (" + midiNoteName ((int) std::lround (midi), middleC4 ? NoteNaming::c4IsMiddleC : NoteNaming::c3IsMiddleC)
                                        + (std::abs (midi - std::round (midi)) > 0.05 ? (midi > std::round (midi) ? " +" : " ") + std::to_string ((int) std::lround ((midi - std::round (midi)) * 100)) + " ct" : "") + ")" + po);
            add ("Pitch confidence", 12, "", 2); add ("Pitch stability", 13, " ct", 1);
        }
        // SV-R17: why there is no root note, without claiming more than the measurement shows.
        const std::string type = d.contentType;
        const bool music = library::isMusicContent (type) || d.referenceLibrary;
        std::string why;
        if (music) why = "complete music, so single-sound pitch detection does not apply (key detection for music: Phase 4)";
        else if (gate == "silent" || gate == "too_short") why = "not enough evidence, too short or too quiet to measure";
        else if (gate == "unstable") why = "unstable pitch, it glides, wobbles or drops";
        else if (gate == "atonal")
        {
            const bool drumCategory = d.primarySlug.rfind ("drums", 0) == 0 || d.primarySlug.rfind ("loop.break", 0) == 0 || d.primarySlug.rfind ("loop.drum", 0) == 0
                                      || d.primarySlug.rfind ("loop.percussion", 0) == 0 || d.primarySlug.rfind ("loop.top", 0) == 0;
            const double conf = fe.isNull (12) ? 0.0 : fe.real (12);
            const bool shortAndPeaky = d.durationMs >= 0 && d.durationMs < 1500 && ! fe.isNull (6) && fe.real (6) >= 14.0 && conf < 0.45;
            if (drumCategory || shortAndPeaky) why = "percussive material, no stable pitch";
            else if (conf >= 0.45) why = "polyphonic or inharmonic material (a chord, layers or a detuned stack), no single pitch";
            else why = "no clear pitch, noisy or inharmonic material, or not enough evidence";
        }
        if (gate != "ok") d.measurements.emplace_back ("Pitch", (music ? std::string ("not measured for music") : why.substr (0, why.find (','))) + po);
        d.measurements.emplace_back ("Analysis", fe.text (16) + ", " + fe.text (17));
        if (! why.empty()) d.warning = pitchWarning (*db, d, id, why, music);
    }
    else if (d.status != "analysed")
        d.warning = pitchWarning (*db, d, id, d.status == "corrupt" ? "the file could not be decoded" : "the audio has not been analysed yet",
                                  library::isMusicContent (d.contentType) || d.referenceLibrary);
    // Which method produced each result (SV-R22).
    for (const auto& st : stages)
    {
        if (st.stage == "filename" || st.stage == "folder") continue;
        std::string v = library::stageStateLabel (st.state);
        if (st.state == library::StageState::outdated || st.state == library::StageState::queued) v += " (" + st.version + "; current " + st.current + ")";
        else if (st.state == library::StageState::complete || st.state == library::StageState::unavailable) v += " (" + st.version + ")";
        d.stages.emplace_back (st.label, v);
    }
    // Stream D (D-51): suggestions from the audio (tempo, key, root note, octave check). Shown, never applied: the
    // values above, yours included, are unchanged by them (ml_Suggestions.h).
    {
        static const char* const pcNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        auto gateText = [] (const std::string& g) -> std::string
        {
            if (g == "not_rhythmic") return "not rhythmic";
            if (g == "static_harmony") return "one chord or note";
            if (g == "percussive") return "mostly percussive";
            if (g == "atonal") return "no clear tonal centre";
            if (g == "ambiguous") return "two keys fit equally";
            if (g == "too_short") return "too short";
            if (g == "silent") return "silent";
            if (g == "not_single_pitch") return "not a single pitch";
            if (g == "no measured pitch to check") return "no measured pitch to check";
            if (g.rfind ("longer than", 0) == 0) return g.substr (0, g.find (':'));   // "longer than 60 s"
            return g;
        };
        auto verdictText = [] (const std::string& v) -> std::string
        {
            if (v == "consistent") return "the measured pitch is the fundamental";
            if (v == "suspect_high") return "the measured pitch is probably an octave too high";
            if (v == "suspect_low") return "the measured pitch is probably an octave too low";
            if (v == "weak_fundamental") return "weak fundamental: the octave is undetermined";
            if (v == "ambiguous") return "octave stack: the octave is undetermined";
            if (v == "inconsistent") return "the measured pitch does not explain the partials";
            return v;
        };
        const auto naming = middleC4 ? NoteNaming::c4IsMiddleC : NoteNaming::c3IsMiddleC;
        for (const auto& g : library::suggestionsFor (*db, id))
        {
            Detail::SuggestionRow row;
            row.label = g.label;
            if (g.state.empty()) row.value = "not measured yet";
            else if (g.state == "failed") row.value = "failed";
            else if (! g.applies) row.value = "not suggested for this content type";
            else if (g.hasValue)
            {
                if (g.stage == "tempo" && g.number) row.value = fmt1 (*g.number, 1) + " BPM";
                else if (g.stage == "key" && g.text) row.value = *g.text;
                else if (g.stage == "root_note") row.value = g.number ? midiNoteName ((int) std::lround (*g.number), naming)
                                                                       : std::string (pcNames[((g.pitchClass.value_or (0) % 12) + 12) % 12]) + ", octave undetermined";
                else if (g.stage == "octave_check" && g.text) row.value = verdictText (*g.text);
            }
            else row.value = "none: " + gateText (g.gate);
            const bool onRequest = opts.suggestionsOnRequest && scanningLibrary() < 0;   // D-11 option b: measured when asked
            row.meta = ! g.method.empty() ? g.method : onRequest ? std::string ("Library > Measure Suggestions measures it") : std::string ("no result yet");
            if (g.rawScore && g.stage != "octave_check") row.meta += ", raw score " + fmt1 (*g.rawScore, 2) + " (uncalibrated)";
            if (g.checkedHz) row.meta += ", checked " + fmt1 (*g.checkedHz, 1) + " Hz";
            if (g.fieldCleared) row.meta += "; you set none, kept";
            else if (g.fieldSource == "user_override" || g.fieldSource == "user_confirmed") row.meta += "; your value is kept";
            else if (g.fieldLocked) row.meta += "; the locked value is kept";
            row.stale = ! g.state.empty() && ! g.current;
            if (row.stale) row.meta += opts.suggestionsOnRequest ? (onRequest ? "; older: Library > Measure Suggestions updates it" : "; older")
                                                                 : scanningLibrary() >= 0 ? "; older, queued" : "; older, rescan to update";
            d.suggestions.push_back (std::move (row));
        }
    }
    // SV-BETA-008: the evidence for the root note, each source on its own row, and the tempo and key suggestions.
    {
        static const char* const pcNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        const auto naming = middleC4 ? NoteNaming::c4IsMiddleC : NoteNaming::c3IsMiddleC;
        const bool mine = d.attributeSource.count ("root_note") && d.attributeSource.at ("root_note").rfind ("user_", 0) == 0;
        auto note = [&] (int midi) { return midiNoteName (midi, naming) + "  (MIDI " + std::to_string (midi) + ")"; };
        auto offer = [&] (int midi) { return ! (mine && d.row.rootMidi == midi); };
        for (const auto& e : library::rootNoteEvidence (*db, id))
        {
            Detail::ReviewRow r;
            r.field = "root_note"; r.number = e.midi; r.canAccept = offer (e.midi);
            if (e.source == "embedded") { r.label = "In the file"; r.value = note (e.midi); r.meta = "the key a sampler maps it to; not a measured pitch"; }
            else if (e.source == "dsp")
            {
                r.label = "Measured";
                const double exact = e.detectedMidi.value_or (e.midi);
                const int nearest = (int) std::lround (exact);
                r.number = nearest; r.canAccept = offer (nearest);
                r.value = note (nearest);
                r.meta = (e.hz ? fmt1 (*e.hz, 1) + " Hz, " : std::string()) + "MIDI " + fmt1 (exact, 2);
            }
            else if (! e.explicitOctave) continue;       // the measured pitch under the name's letter: listed as both
            else { r.label = e.source == "folder" ? "Folder" : "File name"; r.value = note (e.midi); 
                // A name written in the other octave convention (C4 = middle C against C3) says so, or "E1" shown as E0 looks like a mistake.
                auto w = db->prepare ("SELECT COALESCE(json_extract(evidence_json, '$.matched'), ''), json_extract(evidence_json, '$.convention_note') IS NOT NULL FROM assertions"
                                      " WHERE sample_id = ?1 AND subject = 'root_note' AND source = ?2 AND superseded_at IS NULL AND value_num = ?3");
                w.bind (1, id).bind (2, e.source).bind (3, (double) e.midi);
                const bool found = w.step();
                r.meta = found && w.int32 (1) != 0 ? "written \"" + w.text (0) + "\" in the other octave convention; the measured pitch agrees" : std::string ("octave written in the name");
            }
            d.rootReview.push_back (std::move (r));
        }
        for (const char* source : { "filename", "folder" })
            if (auto pc = library::nameNoteWithoutOctave (*db, id, source))
                d.rootReview.push_back ({ "root_note", std::string (source) == "folder" ? "Folder" : "File name", pcNames[*pc], "no octave written, so no root note on its own", {}, {}, {}, false, false, false });
        for (const auto& g : library::suggestionsFor (*db, id))
        {
            if (! g.hasValue || ! g.applies || (g.stage != "root_note" && g.stage != "tempo" && g.stage != "key")) continue;
            Detail::ReviewRow r;
            r.field = g.stage == "tempo" ? "bpm" : g.stage;
            r.method = g.method;
            r.suggestion = true;
            r.meta = g.method + (g.current ? "" : ", older");
            if (g.stage == "root_note")
            {
                r.label = "Suggested";
                if (g.number) { r.number = std::round (*g.number); r.value = note ((int) *r.number); r.canAccept = offer ((int) *r.number); }
                else { r.value = pcNames[((g.pitchClass.value_or (0) % 12) + 12) % 12]; r.meta += ", octave undetermined"; }
            }
            else if (g.stage == "tempo" && g.number)
            {
                r.label = "Tempo"; r.number = std::round (*g.number * 10) / 10; r.value = fmt1 (*g.number, 1) + " BPM";
                r.canAccept = ! (g.fieldSource.rfind ("user_", 0) == 0 && d.row.bpm == r.number);
            }
            else if (g.stage == "key" && g.text)
            {
                r.label = "Key"; r.text = *g.text; r.value = *g.text;
                r.canAccept = ! (g.fieldSource.rfind ("user_", 0) == 0 && d.row.key == g.text);
            }
            else continue;
            r.rejected = library::suggestionRejected (*db, id, r.field, r.method, r.value);
            (g.stage == "root_note" ? d.rootReview : d.suggestionReview).push_back (std::move (r));
        }
    }
    // SV-R24: each editable field's provenance, and what automation would give without your value.
    {
        StallScope scope ("load field provenance");
        auto from = [] (const std::string& src)
        {
            if (src == "filename") return std::string ("from the name");
            if (src == "folder") return std::string ("from the folder");
            if (src == "embedded") return std::string ("from the file");
            if (src == "dsp") return std::string ("measured");
            return src;
        };
        for (const char* f : { "category", "content_type", "root_note", "bpm", "key" })
            d.fieldMode[f] = library::captureUserField (*db, id, f).mode;
        const auto naming = middleC4 ? NoteNaming::c4IsMiddleC : NoteNaming::c3IsMiddleC;
        if (auto a = library::automaticAttribute (*db, id, "root_note"); a && a->number)
        {
            // SV-R34: a measured root says so, with the frequency, so the octave can be checked
            // (with C3 = MIDI 60, F#0 is 46.2 Hz).
            std::string hz;
            if (a->source == "dsp")
            {
                auto f0 = db->prepare ("SELECT f0_hz FROM sample_features WHERE sample_id = ?1 AND f0_hz IS NOT NULL");
                f0.bind (1, id);
                if (f0.step()) hz = " " + fmt1 (f0.real (0), 1) + " Hz";
            }
            // SV-R41: a name written in the other octave convention, confirmed by the measured pitch.
            std::string convention;
            if (a->source == "filename" || a->source == "folder")
            {
                auto cn = db->prepare ("SELECT 1 FROM assertions WHERE sample_id = ?1 AND subject = 'root_note' AND superseded_at IS NULL AND source = ?2"
                                       " AND value_num = ?3 AND json_extract(evidence_json, '$.convention_note') IS NOT NULL");
                cn.bind (1, id).bind (2, a->source).bind (3, *a->number);
                if (cn.step()) convention = " (written in the other octave convention; the measured pitch agrees)";
            }
            d.automaticText["root_note"] = midiNoteName ((int) std::lround (*a->number), naming) + ", " + from (a->source) + hz + convention;
        }
        else if (auto pc = library::automaticAttribute (*db, id, "pitch_class"); pc && pc->number)
        {
            // SV-R34: a pitch class with no octave established.
            static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
            d.automaticText["root_note"] = std::string (names[(((int) std::lround (*pc->number)) % 12 + 12) % 12]) + ", octave not known, " + from (pc->source);
        }
        if (auto a = library::automaticAttribute (*db, id, "bpm"); a && a->number)
            d.automaticText["bpm"] = fmt1 (*a->number, *a->number == std::floor (*a->number) ? 0 : 1) + " BPM, " + from (a->source);
        if (auto a = library::automaticAttribute (*db, id, "key"); a && a->text)
            d.automaticText["key"] = *a->text + ", " + from (a->source);
        if (auto a = library::automaticCategory (*db, id); a && a->taxon)
        {
            auto t = db->prepare ("SELECT name FROM taxonomy WHERE id = ?1");
            t.bind (1, *a->taxon);
            if (t.step()) d.automaticText["category"] = t.text (0) + ", " + from (a->source);
        }
        {
            auto ct = db->prepare ("SELECT COALESCE(content_type, '') FROM sample_files WHERE id = ?1");
            ct.bind (1, id);
            if (ct.step() && ! ct.text (0).empty()) d.automaticText["content_type"] = ct.text (0);
        }
        auto ack = db->prepare ("SELECT warning, verdict || CASE WHEN review_reason IS NULL THEN '' ELSE ', needs review' END FROM warning_acknowledgement_state WHERE sample_id = ?1");
        ack.bind (1, id);
        while (ack.step()) d.acknowledged[ack.text (0)] = ack.text (1);
        // SV-R41: root note evidence that disagrees (octave or pitch class) is described in the
        // warning box, with each source's value; nothing is said once the root note is yours.
        if (auto conflict = library::rootNoteConflictText (*db, id, middleC4))
            d.warning = d.warning ? *d.warning + "\n\n" + *conflict : *conflict;
    }
    auto tg = db->prepare ("SELECT g.name FROM sample_tags x JOIN tags g ON g.id = x.tag_id WHERE x.sample_id = ?1 ORDER BY g.name");
    tg.bind (1, id);
    while (tg.step()) d.tags.push_back (tg.text (0));
    auto u = db->prepare ("SELECT COALESCE(rating, 0), COALESCE(favourite, 0), COALESCE(notes, '') FROM sample_user WHERE sample_id = ?1");
    u.bind (1, id);
    if (u.step()) { d.row.rating = u.int32 (0); d.row.favourite = u.int32 (1) == 1; d.notes = u.text (2); }
    return d;
}

std::shared_ptr<const waveform::Levels> AppModel::waveform (const search::Row& row, int priority)
{
    if (! waveforms || row.id <= 0 || row.status == "missing" || ! row.libraryOnline || ! row.linkAvailable) return nullptr;
    // A file whose analysis could not decode it is not decoded again to draw it (the same decoders
    // would fail the same way); the display says why, and Library Health lists it.
    if (row.status == "corrupt" || row.status == "unsupported") return nullptr;
    const auto key = waveform::makeKey (row.audioHash, row.sizeBytes, row.mtimeNs);
    if (auto l = waveforms->find (key)) return l;
    // Not in memory: queue it (merged with an earlier request for the same key). The path comes from
    // the interface's own connection (an indexed lookup, once per row while it is missing).
    auto it = waveformPaths.find (row.id);
    if (it == waveformPaths.end())
    {
        if (waveformPaths.size() > 20000) waveformPaths.clear();
        it = waveformPaths.emplace (row.id, absolutePath (row.id)).first;
    }
    waveform::Request r;
    r.key = key; r.file = it->second; r.expectedSize = row.sizeBytes; r.expectedMtimeNs = row.mtimeNs; r.priority = priority;
    waveforms->request (std::move (r));
    return nullptr;
}

std::string AppModel::waveformFailure (const search::Row& row)
{
    if (row.status == "corrupt") return "the file could not be decoded when it was analysed (see Library Health › Decode failures)";
    if (row.status == "unsupported") return "a format this build does not analyse (see Library Health › Unsupported)";
    return waveforms ? waveforms->failure (waveform::makeKey (row.audioHash, row.sizeBytes, row.mtimeNs)) : std::string();
}

// ---- your edits (SV-R24): every change is recorded for undo -----------------------------------------
namespace {
std::string fieldLabel (const std::string& f)
{
    if (f == "root_note") return "Root Note";
    if (f == "bpm") return "Tempo";
    if (f == "key") return "Key";
    if (f == "category") return "Category";
    if (f == "content_type") return "Type";
    if (f == "rating") return "Rating";
    if (f == "favourite") return "Favourite";
    if (f == "tags") return "Tags";
    if (f == "notes") return "Notes";
    return f;
}
} // namespace

void AppModel::recordEdit (std::int64_t id, const std::string& field, const std::string& label, const std::function<void()>& change)
{
    StallScope scope ("edit metadata");
    if (refuseWhileOrganisationJob ("Could not save \u201c" + label + "\u201d")) return;   // SV-R26 (writesBlocked): nothing changed or recorded
    UndoEntry e;
    e.label = label;
    // A database error (for example the lock not obtained within 5 s) must not end the app: the
    // change is not made, nothing is recorded for undo, and the status line says so.
    UndoEntry::Part p;
    p.sampleId = id;
    try
    {
        p.uuid = sampleUuid (id);
        p.before = library::captureUserField (*db, id, field);
        change();
        p.after = library::captureUserField (*db, id, field);
    }
    catch (const std::exception& ex)
    {
        log::error ("could not save a change to " + label + " of sample " + std::to_string (id) + ": " + ex.what());
        editError = "Could not save the change to " + label + ": " + ex.what();
        notify (onStatus);
        return;
    }
    editError.clear();
    if (p.before == p.after) return;
    e.parts.push_back (std::move (p));
    undoStack.push_back (std::move (e));
    if (undoStack.size() > 200) undoStack.erase (undoStack.begin());
    redoStack.clear();
    undoSession->otherStepRecorded();
}

// ---- one edit of several samples (SV-BETA-022, D-57) ----------------------------------------------------
bool AppModel::recordBatch (const std::vector<std::int64_t>& ids, const std::string& field, const std::string& label, const std::function<void (std::int64_t)>& change)
{
    StallScope scope ("edit metadata (several samples)");
    if (refuseWhileOrganisationJob ("Could not save \u201c" + label + "\u201d")) return false;
    UndoEntry e;
    e.label = label;
    try
    {
        // All or nothing, with each statement compiled once and the search index written once (db::Batch, SV-R26).
        db::Batch t (*db);
        auto there = db->prepare ("SELECT uuid FROM sample_files WHERE id = ?1");
        for (const auto id : ids)
        {
            there.reset();
            there.bind (1, id);
            if (! there.step()) continue;
            UndoEntry::Part p;
            p.sampleId = id;
            p.uuid = there.text (0);
            p.before = library::captureUserField (*db, id, field);
            change (id);
            p.after = library::captureUserField (*db, id, field);
            if (! (p.before == p.after)) e.parts.push_back (std::move (p));
        }
        there.reset();
        t.commit();
    }
    catch (const std::exception& ex)
    {
        log::error ("could not save a change to " + label + " of " + std::to_string (ids.size()) + " samples: " + ex.what());
        editError = "Could not save the change to " + label + "; no sample was changed: " + ex.what();
        notify (onStatus);
        return false;
    }
    editError.clear();
    if (! e.parts.empty())
    {
        if (e.parts.size() > 1) e.label += " of " + std::to_string (e.parts.size()) + " Samples";
        undoStack.push_back (std::move (e));
        if (undoStack.size() > 200) undoStack.erase (undoStack.begin());
        redoStack.clear();
        undoSession->otherStepRecorded();
    }
    afterEdit (ids, field == "category");
    return true;
}

bool AppModel::setRatings (const std::vector<std::int64_t>& ids, int stars)
{
    return recordBatch (ids, "rating", "Rating", [&] (std::int64_t id) { library::setRating (*db, id, stars); });
}
bool AppModel::setFavourites (const std::vector<std::int64_t>& ids, bool favourite)
{
    return recordBatch (ids, "favourite", "Favourite", [&] (std::int64_t id) { library::setFavourite (*db, id, favourite); });
}
bool AppModel::setPrimaryCategories (const std::vector<std::int64_t>& ids, std::int64_t taxonId)
{
    return recordBatch (ids, "category", "Category", [&] (std::int64_t id) { library::setUserPrimaryCategory (*db, id, taxonId); });
}
bool AppModel::addTagTo (const std::vector<std::int64_t>& ids, const std::string& tag)
{
    return recordBatch (ids, "tags", "Tags", [&] (std::int64_t id) { library::addTag (*db, id, tag); });
}
bool AppModel::removeTagFrom (const std::vector<std::int64_t>& ids, const std::string& tag)
{
    return recordBatch (ids, "tags", "Tags", [&] (std::int64_t id) { library::removeTag (*db, id, tag); });
}
std::vector<std::string> AppModel::tagsOf (const std::vector<std::int64_t>& ids)
{
    // One query for the whole selection: a right-click on 100,000 samples must not run 100,000.
    std::string list = "[";
    for (const auto id : ids) { if (list.size() > 1) list += ','; list += std::to_string (id); }
    list += ']';
    std::set<std::string> all;
    auto st = db->prepare ("SELECT name FROM tags WHERE id IN (SELECT tag_id FROM sample_tags WHERE sample_id IN (SELECT value FROM json_each (?1)))");
    st.bind (1, list);
    while (st.step()) all.insert (st.text (0));
    return { all.begin(), all.end() };
}

/** The edited samples' rows in a saved order, read again where they stand: an edit moves no row of it. False when the whole list
    must be made again: many were edited, or a virtual sample shows the category of the one it is made from. */
bool AppModel::rereadManualRows (const std::vector<std::int64_t>& edited, bool labelsChanged)
{
    if (edited.empty() || edited.size() > 200 || (labelsChanged && list().manual->virtualItems > 0)) return false;
    std::unordered_map<std::int64_t, search::Row> now;
    for (auto& r : engineSearch->rows (edited)) { const auto id = r.id; now.emplace (id, std::move (r)); }
    for (auto& r : list().manualRows)
        if (r.id > 0)
            if (const auto it = now.find (r.id); it != now.end()) r = it->second;
    return true;
}

void AppModel::afterEdit (const std::vector<std::int64_t>& edited, bool labelsChanged)
{
    ++editSerial;
    // A rating, favourite or category can change what a smart folder holds: recount, and list an Any
    // folder again (its rows are kept in memory). Both lists: the same sample can be in each.
    clearSmartCounts();
    treeDirty = true;
    forEachList ([&]
    {
        list().pages.clear();
        if (list().smartAny) evaluateSmartAny (selectedId(), false);
        if (! list().manual || rereadManualRows (edited, labelsChanged)) return;
        const auto key = selectedManualKey();
        if (! buildManualOrder()) { runQuery(); return; }
        list().total = (std::int64_t) list().manualRows.size();
        reselectManual (key);
        if (list().selected >= list().total) list().selected = (int) list().total - 1;
    });
    if (labelsChanged) updateReviewCount();
    notify (onResults);
    notify (onSelection);
}

void AppModel::setRating (std::int64_t id, int stars) { recordEdit (id, "rating", "Rating", [&] { library::setRating (*db, id, stars); }); afterEdit ({ id }, false); }
void AppModel::toggleFavourite (std::int64_t id)
{
    const bool fav = db->prepare ("SELECT favourite FROM sample_user WHERE sample_id = ?1 AND favourite = 1").bind (1, id).step();
    recordEdit (id, "favourite", "Favourite", [&] { library::setFavourite (*db, id, ! fav); });
    afterEdit ({ id }, false);
}
void AppModel::setUserNumber (std::int64_t id, const std::string& key, std::optional<double> v)
{
    recordEdit (id, key, v ? fieldLabel (key) : "Clear " + fieldLabel (key), [&] { library::setUserAttribute (*db, id, key, v, std::nullopt, false); });
    afterEdit ({ id }, false);
}
void AppModel::setUserText (std::int64_t id, const std::string& key, std::optional<std::string> v)
{
    recordEdit (id, key, v ? fieldLabel (key) : "Clear " + fieldLabel (key), [&] { library::setUserAttribute (*db, id, key, std::nullopt, v, false); });
    afterEdit ({ id }, false);
}
void AppModel::setPrimaryCategory (std::int64_t id, std::int64_t taxon)
{
    recordEdit (id, "category", "Category", [&] { library::setUserPrimaryCategory (*db, id, taxon); });
    afterEdit ({ id }, true);
}
void AppModel::setTags (std::int64_t id, const std::vector<std::string>& tags)
{
    recordEdit (id, "tags", "Tags", [&]
    {
        const auto current = library::captureUserField (*db, id, "tags").tags;
        for (auto& t : current) if (std::find (tags.begin(), tags.end(), t) == tags.end()) library::removeTag (*db, id, t);
        for (auto& t : tags) if (std::find (current.begin(), current.end(), t) == current.end()) library::addTag (*db, id, t);
    });
    notify (onSelection);
}
void AppModel::setNotes (std::int64_t id, const std::string& n) { recordEdit (id, "notes", "Notes", [&] { library::setNotes (*db, id, n); }); notify (onSelection); }

void AppModel::resetField (std::int64_t id, const std::string& field)
{
    recordEdit (id, field, "Reset " + fieldLabel (field), [&]
    {
        if (field == "category") library::resetUserCategory (*db, id, middleC4);
        else if (field == "content_type") library::setUserContentType (*db, id, std::nullopt, middleC4);
        else library::resetUserAttribute (*db, id, field, middleC4);
    });
    afterEdit ({ id }, true);
}

void AppModel::acceptReview (std::int64_t id, const Detail::ReviewRow& r)
{
    if (! r.canAccept || (! r.number && ! r.text)) return;
    recordEdit (id, r.field, "Accept " + fieldLabel (r.field), [&]
    {
        db::Transaction t (*db);                 // the value and the answer: both, or neither
        library::setUserAttribute (*db, id, r.field, r.number, r.text, false);
        if (r.suggestion) library::answerSuggestion (*db, id, r.field, r.method, r.value, true);
        t.commit();
    });
    afterEdit ({ id }, false);
}
void AppModel::rejectReview (std::int64_t id, const Detail::ReviewRow& r)
{
    if (! r.suggestion || refuseWhileOrganisationJob ("Could not record the decision")) return;   // SV-R26 (writesBlocked)
    try { library::answerSuggestion (*db, id, r.field, r.method, r.value, false); editError.clear(); }
    catch (const std::exception& ex) { editError = std::string ("Could not record the decision: ") + ex.what(); log::error (editError); notify (onStatus); return; }
    notify (onSelection);
}

void AppModel::clearField (std::int64_t id, const std::string& field)
{
    recordEdit (id, field, "Clear " + fieldLabel (field), [&]
    {
        if (field == "category") library::clearUserCategory (*db, id);
        else if (field == "content_type") library::setUserContentType (*db, id, std::string ("unknown"), middleC4);
        else library::clearUserAttribute (*db, id, field);
    });
    afterEdit ({ id }, true);
}

virt::UndoSession::StepResult AppModel::restoreStep (bool redo)
{
    using Kind = virt::UndoSession::StepResult::Kind;
    auto& from = redo ? redoStack : undoStack;
    auto& to = redo ? undoStack : redoStack;
    if (from.empty()) return false;
    const std::string what = redo ? "redo" : "undo";
    StallScope scope (redo ? "redo" : "undo");
    auto e = from.back();
    std::size_t gone = 0;
    try
    {
        db::Batch t (*db);           // a batch goes back whole, or not at all
        std::vector<std::pair<std::int64_t, const library::UserFieldState*>> states;
        {
            // SV-ENG-005: only samples that are still the ones the step changed.
            auto there = db->prepare ("SELECT 1 FROM sample_files WHERE id = ?1 AND uuid = ?2");
            for (const auto& p : e.parts)
            {
                there.reset();
                there.bind (1, p.sampleId).bind (2, p.uuid);
                if (there.step()) states.emplace_back (p.sampleId, redo ? &p.after : &p.before);
                else ++gone;
            }
        }
        if (! states.empty()) library::restoreUserFields (*db, states, middleC4);
        t.commit();
    }
    catch (const std::exception& ex) { editError = "Could not " + what + ": " + ex.what(); log::error (editError); notify (onStatus); return false; }
    editError.clear();
    const bool dropped = gone == e.parts.size();
    from.pop_back();
    if (! dropped) to.push_back (e);
    if (gone > 0)
        editError = dropped ? "Nothing to " + what + " for \u201c" + e.label + "\u201d: " + (gone == 1 ? "its file is" : "its files are") + " no longer in the library."
                            : (redo ? "Redo" : "Undo") + std::string (" left out ") + std::to_string (gone) + " of " + std::to_string (e.parts.size())
                                  + " samples of \u201c" + e.label + "\u201d: " + (gone == 1 ? "its file is" : "their files are") + " no longer in the library.";
    std::vector<std::int64_t> changed;
    for (const auto& p : e.parts) changed.push_back (p.sampleId);
    afterEdit (changed, true);
    if (gone > 0) notify (onStatus);
    return dropped ? Kind::gone : Kind::done;
}

void AppModel::dropDeadSteps()
{
    auto there = db->prepare ("SELECT 1 FROM sample_files WHERE id = ?1 AND uuid = ?2");
    auto dropFrom = [&] (std::vector<UndoEntry>& steps)
    {
        std::vector<std::size_t> places;                        // counted from the newest
        for (std::size_t i = steps.size(); i-- > 0;)
        {
            const bool living = std::any_of (steps[i].parts.begin(), steps[i].parts.end(), [&] (const UndoEntry::Part& p)
            {
                there.reset();
                there.bind (1, p.sampleId).bind (2, p.uuid);
                return there.step();
            });
            if (! living) places.push_back (steps.size() - 1 - i);
        }
        const auto n = steps.size();
        for (const auto place : places) steps.erase (steps.begin() + (std::ptrdiff_t) (n - 1 - place));   // the newest first: the others keep their index
        return places;
    };
    const auto undone = dropFrom (undoStack);
    const auto redone = dropFrom (redoStack);
    undoSession->otherStepsDropped (undone, redone);
}

// ---- screen 08 on the organisation worker (SV-R26) ---------------------------------------------------
virt::OrganisationWorker& AppModel::organisationWorker()
{
    if (! worker) worker = std::make_unique<virt::OrganisationWorker> (opts.database);
    return *worker;
}

std::optional<std::string> AppModel::writesBlocked() const
{
    if (! organisationJob) return std::nullopt;
    if (! organisationJobText.empty()) return organisationJobText + " Wait for it to finish.";   // a large undo or redo
    return std::string ("a backup check or restore is running. Wait for it to finish, or stop it.");
}

bool AppModel::refuseWhileOrganisationJob (const std::string& what)
{
    const auto why = writesBlocked();
    if (! why) return false;
    editError = what + ": " + *why;
    notify (onStatus);
    return true;
}

void AppModel::checkBackupLater (std::filesystem::path file, std::function<void (sv::Result<virt::RestorePlan>)> done)
{
    if (synchronousCounts)
    {
        // Screenshots and measurements: at once, on this thread (as the sidebar counts there).
        StallScope scope ("check backup (screenshots and measurements)");
        auto backup = virt::readBackupFile (file);
        if (! backup) { done (backup.error()); return; }
        done (virt::planRestore (*organiser, *backup));
        return;
    }
    organisationJob = true;
    jobProgress->stage = 0; jobProgress->done = 0; jobProgress->total = 0;
    const auto flag = alive;
    const auto progress = jobProgress;
    organisationWorker().check (std::move (file), [progress] (std::size_t d, std::size_t t) { progress->done = d; progress->total = t; },
        [this, flag, done] (sv::Result<virt::RestorePlan> r)
        {
            auto shared = std::make_shared<sv::Result<virt::RestorePlan>> (std::move (r));
            juce::MessageManager::callAsync ([this, flag, done, shared]
            {
                if (! flag->load()) return;
                StallScope scope ("backup checked");
                organisationJob = false;
                jobProgress->stage = -1;
                done (std::move (*shared));
            });
        });
}

void AppModel::restoreLater (std::shared_ptr<const virt::RestorePlan> plan, virt::RestoreOptions options, std::function<void (sv::Result<virt::RestoreReport>)> done)
{
    if (refuseWhileOrganisationJob ("Could not restore")) { done (sv::Error { virt::errc::notAllowed, editError }); return; }
    if (synchronousCounts)
    {
        StallScope scope ("restore organisation (screenshots and measurements)");
        sv::Result<virt::RestoreReport> report = sv::Error { virt::errc::database, "not run" };
        organise ("Could not restore the organisation", [&]() -> sv::Result<void>
        {
            report = virt::restore (*organiser, *plan, options);
            if (! report) return report.error();
            return {};
        });
        done (std::move (report));
        return;
    }
    organisationJob = true;
    jobProgress->stage = 1; jobProgress->done = 0; jobProgress->total = 0;
    const auto flag = alive;
    const auto progress = jobProgress;
    organisationWorker().restore (std::move (plan), std::move (options),
        [progress] (const virt::RestoreProgress& p) { progress->stage = 1 + (int) p.stage; progress->done = p.done; progress->total = p.total; },
        [this, flag, done] (sv::Result<virt::OrganisationWorker::Restored> r)
        {
            auto shared = std::make_shared<sv::Result<virt::OrganisationWorker::Restored>> (std::move (r));
            juce::MessageManager::callAsync ([this, flag, done, shared]
            {
                if (! flag->load()) return;
                StallScope scope ("restore finished");
                organisationJob = false;
                jobProgress->stage = -1;
                if (! shared->ok()) { done (shared->error()); return; }
                // The worker's Organiser recorded the step in the shared journal: Edit > Undo takes it next.
                if (auto id = (*shared)->journalId) undoSession->adoptOrganisationStep (*id);
                afterOrganisationChange();
                const auto& report = (*shared)->report;
                if (! report.undoable)
                {
                    // Over the undo step bound (Organiser.h: 16 MiB of changes): said, with the way back.
                    editError = report.safetyBackup ? "Restored. It was too large to undo; the organisation before it was saved to "
                                                          + report.safetyBackup->filename().string() + " (in the backups folder)."
                                                    : std::string ("Added. It was too large to undo; delete the new group to take it back.");
                    notify (onStatus);
                }
                done (std::move ((*shared)->report));
            });
        });
}

void AppModel::backupLater (std::filesystem::path file, virt::BackupOptions options, std::function<void (sv::Result<void>)> done)
{
    if (synchronousCounts)
    {
        StallScope scope ("back up organisation (screenshots and measurements)");
        done (virt::writeBackupFile (*organiser, file, options));
        return;
    }
    organisationJob = true;
    jobProgress->stage = 0; jobProgress->done = 0; jobProgress->total = 0;
    const auto flag = alive;
    organisationWorker().backup (std::move (file), std::move (options), [this, flag, done] (sv::Result<void> r)
    {
        juce::MessageManager::callAsync ([this, flag, done, r]
        {
            if (! flag->load()) return;
            organisationJob = false;
            jobProgress->stage = -1;
            done (r);
        });
    });
}

bool AppModel::largeStep (std::int64_t journalId)
{
    auto st = db->prepare ("SELECT length(CAST(payload_json AS BLOB)) FROM command_journal WHERE id = ?1");
    st.bind (1, journalId);
    return st.step() && st.int64 (0) > largeStepBytes;
}

void AppModel::applyLargeStepLater (std::int64_t journalId, bool redo)
{
    // A restore's step (seconds at 50,000 items) on the worker's own connection; the session's order moves
    // when it is done. Meanwhile organisation edits and undo are refused with a message (the worker holds
    // the write lock), and the status line says what runs.
    const auto label = redo ? undoSession->redoLabel() : undoSession->undoLabel();
    organisationJob = true;
    organisationJobText = std::string (redo ? "Redoing" : "Undoing") + " \u201c" + label + "\u201d\u2026";
    notify (onStatus);
    const auto flag = alive;
    organisationWorker().undo (journalId, redo, [this, flag, journalId, redo] (sv::Result<void> r)
    {
        juce::MessageManager::callAsync ([this, flag, journalId, redo, r]
        {
            if (! flag->load()) return;
            StallScope scope (redo ? "redo organisation (worker finished)" : "undo organisation (worker finished)");
            organisationJob = false;
            organisationJobText.clear();
            auto moved = r.ok() ? (redo ? undoSession->redoneElsewhere (journalId) : undoSession->undoneElsewhere (journalId)) : sv::Result<void> (r.error());
            if (! moved)
            {
                editError = std::string (redo ? "Could not redo: " : "Could not undo: ") + moved.error().message;
                log::error (editError);
            }
            afterOrganisationChange();
            if (! moved) { editError = std::string (redo ? "Could not redo: " : "Could not undo: ") + moved.error().message; }
            notify (onStatus);
        });
    });
}

void AppModel::afterOrganisationChange()
{
    editError.clear();
    ++editSerial;
    treeDirty = nodesDirty = true;
    sidebarCountsWanted = true;      // SV-R26: the Phase 1 sidebar's numbers (a collection, an undone fold) on the worker
    clearSmartCounts();
    forEachList ([this] { list().pages.clear(); });
    notify (onData);
    forEachList ([this] { listSourceAgain(); });
}

void AppModel::listSourceAgain()
{
    // A collection's items or a smart folder's rules may have changed: list the source again. In a saved order or its
    // sorted view the selection stays on the row it was on (runQuery alone selects the first row: after a rename or a
    // rating in a virtual sample's Info tab the inspector then showed another row's sample).
    const auto key = selectedManualKey();
    if (list().src.kind == SourceKind::collection || list().src.kind == SourceKind::smart)
    {
        runQuery();
        if (key && list().manual && list().manual->node == list().src.nodeId) { reselectManual (key); selectionShown(); }
    }
    else notify (onResults);
}

void AppModel::undo()
{
    if (refuseWhileOrganisationJob ("Could not undo")) return;
    if (! undoSession->nextUndoIsOrganisation()) { (void) undoSession->undo(); return; }   // metadata: errors reported by metadataUndo
    if (auto id = undoSession->nextUndoStep(); id && ! synchronousCounts && largeStep (*id)) { applyLargeStepLater (*id, false); return; }
    StallScope scope ("undo organisation");
    if (auto r = undoSession->undo(); ! r)
    {
        editError = "Could not undo: " + r.error().message;
        log::error (editError);
        notify (onStatus);
        treeDirty = nodesDirty = true;
        notify (onData);
        return;
    }
    afterOrganisationChange();
}

void AppModel::redo()
{
    if (refuseWhileOrganisationJob ("Could not redo")) return;
    if (! undoSession->nextRedoIsOrganisation()) { (void) undoSession->redo(); return; }
    if (auto id = undoSession->nextRedoStep(); id && ! synchronousCounts && largeStep (*id)) { applyLargeStepLater (*id, true); return; }
    StallScope scope ("redo organisation");
    if (auto r = undoSession->redo(); ! r)
    {
        editError = "Could not redo: " + r.error().message;
        log::error (editError);
        notify (onStatus);
        return;
    }
    afterOrganisationChange();
}

std::vector<virt::UndoneSlices> AppModel::undoneSlices()
{
    if (undoSession == nullptr || organiser == nullptr || ! undoSession->canRedo()) return {};
    auto found = virt::undoneSlices (*undoSession, *organiser);
    if (! found) { log::error ("Undone slices: " + found.error().message); return {}; }
    return *std::move (found);
}

std::optional<std::string> AppModel::restoreUndoneSlices (std::optional<std::int64_t> onlyFor)
{
    if (refuseWhileOrganisationJob ("Could not restore the slices")) return "Another change to the library is running. Try again when it has finished.";
    const auto r = onlyFor ? virt::redoUndoneSlices (*undoSession, *organiser, *onlyFor)
                           : virt::restoreUndoneSlices (*undoSession, *organiser, []() -> std::optional<std::string> { return std::nullopt; });
    if (! r) return r.error().message;
    afterOrganisationChange();
    return std::nullopt;
}

void AppModel::undoEarlier()
{
    if (refuseWhileOrganisationJob ("Could not undo")) return;
    StallScope scope ("undo earlier organisation");
    if (auto r = undoSession->undoEarlier(); ! r)
    {
        editError = "Could not undo: " + r.error().message;
        log::error (editError);
        notify (onStatus);
        return;
    }
    afterOrganisationChange();
}

void AppModel::acknowledgeWarnings (const std::vector<std::int64_t>& ids, const std::string& warning, const std::string& verdict)
{
    if (refuseWhileOrganisationJob ("Could not record the decision")) return;   // SV-R26 (writesBlocked)
    const auto version = library::currentStageVersion (warning == "dc_offset" ? "dc" : warning == "truncated" ? "decode" : "clipping");
    db::Transaction t (*db);
    for (auto id : ids) library::acknowledgeWarning (*db, id, warning, verdict, version);
    t.commit();
    notify (onSelection);
}

void AppModel::removeAcknowledgements (const std::vector<std::int64_t>& ids, const std::string& warning)
{
    if (refuseWhileOrganisationJob ("Could not record the decision")) return;   // SV-R26 (writesBlocked)
    db::Transaction t (*db);
    for (auto id : ids) library::removeAcknowledgement (*db, id, warning);
    t.commit();
    notify (onSelection);
}

std::vector<library::Term> AppModel::categoryChoices() const
{
    std::vector<library::Term> v;
    for (auto& t : vocab->all()) if (t.kind == "category") v.push_back (t);
    return v;
}

// ---- scanning ----------------------------------------------------------------------------------------
std::int64_t AppModel::addLibrary (const fs::path& folder, const std::string& purpose)
{
    if (refuseWhileOrganisationJob ("Could not add the library")) return 0;   // SV-R26 (writesBlocked)
    const auto id = library::registerLibrary (*db, folder);
    if (purpose != "samples") library::setLibraryPurpose (*db, id, purpose, middleC4);
    treeDirty = true;
    sidebarCountsWanted = true;
    startWatching();
    scanAdded ("library added");
    return id;
}

std::vector<library::FolderResult> AppModel::addLibraries (const std::vector<fs::path>& folders, const std::string& purpose)
{
    if (refuseWhileOrganisationJob ("Could not add the folders"))   // SV-R26 (writesBlocked)
    {
        std::vector<library::FolderResult> none (folders.size());
        for (std::size_t i = 0; i < folders.size(); ++i) { none[i].given = folders[i]; none[i].reason = editError; }
        return none;
    }
    auto results = library::addFolders (*db, folders, purpose, middleC4);
    if (std::none_of (results.begin(), results.end(), [] (const auto& r) { return r.outcome == library::FolderOutcome::added; })) return results;
    treeDirty = true;
    sidebarCountsWanted = true;
    startWatching();
    scanAdded ("libraries added");
    return results;
}

void AppModel::scanAdded (const std::string& reason)
{
    if (scanRunning()) pendingScanReason = reason;       // that scan took its list of libraries when it began
    else rescan (false, 0, reason);
}

void AppModel::renameLibrary (std::int64_t id, const std::string& name) { if (refuseWhileOrganisationJob ("Could not rename the library")) return; library::renameLibrary (*db, id, name); treeDirty = true; refresh (true); notify (onData); }
void AppModel::setLibraryEnabled (std::int64_t id, bool on) { if (refuseWhileOrganisationJob ("Could not change the library")) return; library::setLibraryEnabled (*db, id, on); treeDirty = true; refresh (true); notify (onData); }
void AppModel::setLibraryPurpose (std::int64_t id, const std::string& purpose)
{
    // The library's content types become outdated; the scan's metadata pass reclassifies them with
    // progress instead of blocking the interface (SV-R22).
    if (refuseWhileOrganisationJob ("Could not change the library")) return;   // SV-R26 (writesBlocked)
    library::setLibraryPurpose (*db, id, purpose, middleC4, false);
    if (scanRunning()) pendingScanReason = "library purpose changed";
    else rescan (false, id, "library purpose changed");
    refresh (true);
    notify (onData);
}
library::LibraryImpact AppModel::libraryImpact (std::int64_t id) { return library::libraryImpact (*db, id); }
void AppModel::removeLibrary (std::int64_t id)
{
    if (scanner && scanner->running()) throw std::runtime_error ("wait for the scan to finish (or cancel it) before removing a library");
    if (refuseWhileOrganisationJob ("Could not remove the library")) return;   // SV-R26 (writesBlocked)
    const auto stamp = juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H%M%S").toStdString();
    library::removeLibrary (*db, id, opts.database.parent_path() / "backups" / ("before removing a library " + stamp + ".sqlite"));
    // SV-ENG-005: nothing that names a removed sample by its id outlives it: the undo history, the selection, decoded
    // sounds, paths, and what the list shows (read again here, not when the worker has counted).
    dropDeadSteps();
    forEachList ([this]
    {
        list().chosen.forget ([this] (const RowIdentity& r) { return stillThere (r); });
        ++list().selectionSerial;
    });
    loader.clear();
    forgetPaths();
    revalidatedAuditionId = 0;
    forEachList ([this, id] { if (list().src.libraryId == id) list().src = Source(); runQuery(); });
    treeDirty = true; startWatching(); refresh (true); notify (onData);
    notify (onSamplesRemoved);
}
library::RelocationCheck AppModel::relocateLibrary (std::int64_t id, const fs::path& root, bool apply)
{
    if (apply && refuseWhileOrganisationJob ("Could not move the library")) return library::relocateLibrary (*db, id, root, false);   // the check only
    auto c = library::relocateLibrary (*db, id, root, apply);
    if (apply) { treeDirty = true; sidebarCountsWanted = true; startWatching(); rescan (false, 0, "library location changed"); }
    return c;
}
void AppModel::rescanLibrary (std::int64_t id, bool full)
{
    if (scanner && scanner->running()) return;
    rescan (full, id, full ? "Re-analyse Every File (library menu)" : "Rescan New and Changed Files (library menu)");
}
void AppModel::cancelScan() { if (scanner) scanner->cancel(); measureCancelled = scanRunning(); notify (onStatus); }
std::optional<library::LibraryRow> AppModel::libraryInfo (std::int64_t id)
{
    for (auto& l : libraries()) if (l.id == id) return l;
    return std::nullopt;
}

std::vector<library::LibraryRow> AppModel::libraries() const
{
    auto rows = library::listLibraries (*db, false);
    for (auto& l : rows)
        if (const auto it = libraryOnline.find (l.id); it != libraryOnline.end()) l.online = it->second;
    return rows;
}

// SV-R26 (Stream A, 14 December 2026): whether each library's root is reachable is asked of the disk on a
// worker with its own read-only connection; a sleeping, slow or stale drive (an external disk spinning up,
// a network share gone) took the message thread with it before. One check at a time; a sidebar rebuild
// meanwhile asks for one more. Between libraries it stops once the model is closing; one root's check in
// progress is waited for on exit (the exit rule). A change of state redraws the sidebar and watches the
// libraries now reachable.
void AppModel::checkLibrariesLater()
{
    if (! libraryCheckWanted || libraryCheckRunning) return;
    libraryCheckWanted = false;
    if (countsInline)
    {
        // Screenshots and measurements: at once, on the calling thread, as Phase 1 did in the sidebar rebuild.
        StallScope scope ("check library roots");
        for (const auto& l : library::listLibraries (*db, false)) libraryOnline[l.id] = library::rootOnline (l.root);
        return;
    }
    libraryCheckRunning = true;
    const auto flag = alive;
    background.push_back (std::async (std::launch::async, [this, flag, file = opts.database]
    {
        std::map<std::int64_t, bool> online;
        bool ok = true;
        const auto t0 = std::chrono::steady_clock::now();
        try
        {
            auto conn = db::Database::open (file, db::Database::Mode::readOnly);
            for (const auto& l : library::listLibraries (*conn, false))
            {
                if (! flag->load()) { ok = false; break; }
                online[l.id] = library::rootOnline (l.root);
            }
        }
        catch (const std::exception& e)
        {
            ok = false;
            if (flag->load()) log::warning (std::string ("library check failed: ") + e.what());
        }
        const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
        juce::MessageManager::callAsync ([this, flag, ok, ms, online = std::move (online)]() mutable
        {
            if (! flag->load()) return;
            StallScope scope ("library states arrived");
            libraryCheckRunning = false;
            if (ok)
            {
                ++libraryCheckRuns;
                libraryCheckMs = ms;
                if (online != libraryOnline)
                {
                    libraryOnline = std::move (online);
                    treeDirty = true;
                    startWatching();
                    notify (onData);
                    notify (onStatus);
                }
            }
            checkLibrariesLater();             // a rebuild asked again meanwhile
        });
    }));
}
void AppModel::retryAnalysis (const std::vector<std::int64_t>& ids)
{
    if (refuseWhileOrganisationJob ("Could not retry the analysis")) return;   // SV-R26 (writesBlocked)
    db::Transaction t (*db);
    auto st = db->prepare ("UPDATE sample_files SET status = 'discovered', scan_stage = 0 WHERE id = ?1 AND status IN ('corrupt', 'unsupported', 'analysed')");
    for (auto id : ids) st.bind (1, id).exec();
    t.commit();
    rescan (false, 0, "Retry Analysis (" + std::to_string (ids.size()) + " files)");
}
std::int64_t AppModel::retryAllFailed()
{
    if (refuseWhileOrganisationJob ("Could not retry the analysis")) return 0;   // SV-R26 (writesBlocked)
    db::Transaction t (*db);
    const auto n = db->scalarInt ("SELECT count(*) FROM sample_files WHERE status IN ('corrupt', 'unsupported')");
    // The failure is kept in the stage table until the retry replaces it; the file is queued.
    db->exec ("UPDATE sample_files SET status = 'discovered', scan_stage = 0 WHERE status IN ('corrupt', 'unsupported')");
    t.commit();
    const std::string why = "Retry All Failed (" + std::to_string (n) + " files)";
    if (scanRunning()) pendingScanReason = why;    // retried when the running scan ends
    else rescan (false, 0, why);
    refresh (true);
    notify (onData);
    return n;
}
std::vector<library::StageStatus> AppModel::stageStatuses (std::int64_t id) { return stagesOf (id); }
std::vector<library::StageCounts> AppModel::stageCounts() { return library::stageCounts (*db); }

void AppModel::setUserContentType (std::int64_t id, std::optional<std::string> type)
{
    recordEdit (id, "content_type", type ? "Type" : "Reset Type", [&] { library::setUserContentType (*db, id, type, middleC4); });
    refresh (true);
    notify (onData);
}

void AppModel::rescan (bool full, std::int64_t libraryId, const std::string& reason) { rescanWithScope (full, libraryId, reason, false); }

void AppModel::measureSuggestions()
{
    if (scanRunning()) return;
    rescanWithScope (false, 0, "Measure Suggestions (Library menu)", true);   // the pass counts its files itself (no count here: SV-R26)
    scanMeasures = true;
    ++measureSerial;
}

void AppModel::measureSamples (const std::vector<std::int64_t>& ids)
{
    std::vector<std::int64_t> wanted;                                   // each once, in the order given
    std::unordered_set<std::int64_t> seen;
    for (auto id : ids) if (id > 0 && seen.insert (id).second) wanted.push_back (id);
    if (wanted.empty()) return;
    if (scanRunning())
    {
        editError = "The samples can be analysed when the scan that is running has ended";
        notify (onStatus);
        return;
    }
    editError.clear();
    library::ScanOptions o;
    o.measureOnly = std::move (wanted);
    o.reason = "Analyse Selected Samples";
    scanAllSuggestions = false;
    scanner = std::make_unique<library::Scanner> (opts.database, o);
    scanLibraryId = 0;
    scanStartCpu = processCpuSeconds();
    scanFull = false;
    scanReason = o.reason;
    scanRecorded = false;
    measureCancelled = false;
    scanMeasures = true;
    ++measureSerial;
    log::info ("analysing " + std::to_string (o.measureOnly.size()) + " selected samples");
    if (! scanActivityHeld) { beginUserInitiatedActivity ("Analysing samples"); scanActivityHeld = true; }
    scanner->start (0);
    if (paused) scanner->pause();
    lastAnalysedSeen = 0;
    notify (onStatus);
}

AppModel::Measuring AppModel::measuring() const
{
    Measuring v;
    if (! scanner || ! scanMeasures) return lastMeasured;
    const auto& p = scanner->progress();
    v.serial = measureSerial;
    v.done = p.suggestionDone.load();
    v.total = p.suggestionTotal.load();
    v.running = scanner->running();
    v.cancelling = v.running && measureCancelled;
    v.waiting = v.running && ! p.suggesting.load();
    if (v.running) return v;
    auto files = [] (std::int64_t n) { return std::to_string (n) + (n == 1 ? " sample" : " samples"); };
    if (! scanner->options().measureOnly.empty())
    {
        const auto r = scanner->measureReport();
        v.summary = files (r.measured) + " measured";
        if (r.alreadyMeasured > 0) v.summary += ", " + files (r.alreadyMeasured) + " already up to date";
        if (! r.skipped.empty()) v.summary += ", " + files ((std::int64_t) r.skipped.size()) + " left out";
        if (r.cancelled) v.summary = "Cancelled: " + v.summary + ". What was measured is kept";
        for (auto& s : r.skipped) v.skipped.push_back (s.name + ": " + s.reason);
    }
    else v.summary = std::string (p.state.load() == 5 ? "Cancelled: " : "") + std::to_string (v.done) + " of " + files (v.total) + " measured" + (p.state.load() == 5 ? ". What was measured is kept" : "");
    if (! scanner->lastError().empty()) v.skipped.push_back (scanner->lastError());
    return v;
}

std::int64_t AppModel::unmeasuredSuggestionCount() { return library::outdatedSuggestionCount (*db); }

std::vector<library::StageStatus> AppModel::stagesOf (std::int64_t id)
{
    auto stages = library::stageStatuses (*db, id, scanningLibrary());
    // D-11 option b: a scan that measures new and changed files only does not queue the suggestions of the others.
    if (! scanAllSuggestions && scanningLibrary() >= 0)
        for (auto& st : stages)
            if (st.state == library::StageState::queued && ! library::currentSuggestionVersion (st.stage).empty())
                st.state = st.version.empty() ? library::StageState::notAnalysed : library::StageState::outdated;
    return stages;
}

void AppModel::rescanWithScope (bool full, std::int64_t libraryId, const std::string& reason, bool allSuggestions)
{
    if (scanner && scanner->running()) return;
    StallScope scope ("start scan");
    library::ScanOptions o;
    o.full = full;
    o.peaksDatabase = opts.peaks;
    o.c4IsMiddleC = middleC4;
    o.reason = reason;
    o.suggestions = true;   // Stream D (D-51): tempo, key and root-note suggestions after the decode pass (never applied)
    // D-11: option b measures the existing library only when asked (Measure Suggestions) or with a full rescan.
    scanAllSuggestions = ! opts.suggestionsOnRequest || full || allSuggestions;
    o.suggestionScope = scanAllSuggestions ? library::ScanOptions::SuggestionScope::all : library::ScanOptions::SuggestionScope::newOrChanged;
    scanner = std::make_unique<library::Scanner> (opts.database, o);
    scanLibraryId = libraryId;
    scanStartCpu = processCpuSeconds();
    scanFull = full;
    scanMeasures = measureCancelled = false;
    scanReason = reason;
    scanRecorded = false;
    log::info ("scan started (" + std::string (full ? "full" : "incremental") + "): " + reason);
    // SV-R26: a scan is user-initiated work; macOS must not nap the app while it runs (App Nap
    // throttles timers and slows the scan when the window is hidden).
    if (! scanActivityHeld) { beginUserInitiatedActivity ("Scanning sample libraries"); scanActivityHeld = true; }
    scanner->start (libraryId);
    if (paused) scanner->pause();
    lastAnalysedSeen = 0;
    notify (onStatus);
}

void AppModel::pauseAnalysis (bool p)
{
    paused = p;
    if (scanner) { if (p) scanner->pause(); else scanner->resume(); }
    notify (onStatus);
}

std::string AppModel::statusText() const
{
    if (! editError.empty()) return editError;
    if (! playProblem.empty()) return playProblem;
    if (! playPending.empty()) return playPending;
    if (! organisationJobText.empty()) return organisationJobText;     // Stream B: a large undo or redo on the worker
    if (! scanner) return "Library up to date";
    const auto& p = scanner->progress();
    switch (p.state.load())
    {
        case 7: return "Updating classifications " + std::to_string (p.metadataDone.load()) + " of " + std::to_string (p.metadataTotal.load());
        case 1: return "Finding samples: " + std::to_string (p.discovered.load()) + " in " + std::to_string (p.directoriesVisited.load()) + " folders";
        case 2:
        {
            if (p.suggesting.load())   // Stream D (D-51): the suggestion pass after the decode pass
                return "Measuring suggestions (tempo, key, root note) " + std::to_string (p.suggestionDone.load()) + " of " + std::to_string (p.suggestionTotal.load());
            const auto done = p.analysed.load() + p.failed.load();
            const double eta = p.etaSeconds();
            const auto again = p.remeasured.load();
            return "Analysing " + std::to_string (done) + " of " + std::to_string (p.queued.load())
                   + (again > 0 ? " (" + std::to_string (again) + " re-measured)" : "")
                   + (eta > 0 ? ", about " + (eta < 90 ? std::to_string ((int) eta) + " s" : std::to_string ((int) (eta / 60)) + " min") + " left" : "");
        }
        case 3: return "Analysis paused";
        case 6: return "Scan failed: " + scanner->lastError();
        default:
        {
            // SV-R42: a folder that could not be read is said, never hidden behind "up to date".
            const auto w = scanner->warnings();
            if (! scanner->lastError().empty()) return scanner->lastError();
            if (const auto n = p.metadataFailed.load(); n > 0)   // SV-ENG-010
                return std::to_string (n) + (n == 1 ? " file" : " files") + " not updated (see log)";   // short: this area is narrow; the log names each with its reason
            if (! w.empty()) return w.front() + (w.size() > 1 ? " (and " + std::to_string (w.size() - 1) + " more)" : "") + ": see Library Health › Folder walk";
            return "Library up to date";
        }
    }
}

std::string AppModel::healthText()
{
    library::refreshVolumeStates (*db);
    return library::healthReport (*db).text() + "\n" + measurementsText() + "\n" + soundText()
         + "\n\nTo save these figures with the performance measurements, use Help > Export Health and Engineering Report.";
}

void AppModel::poll()
{
    // SV-R26: every interval is recorded (never filtered or reset), with the message-thread
    // operations that ran inside the long ones.
    midiChanged();   // SV-BETA-005: the input shown follows the one being played
    const double nowMs = StallMonitor::nowMs();
    const bool scanningNow = scanner && scanner->running();
    // SV-R35: a JUCE pop-up menu or modal window open during an interval is recorded with it.
    StallMonitor::get().noteState ("pop-up menu or modal window", juce::ModalComponentManager::getInstance()->getNumModalComponents() > 0, nowMs);
    const double interval = StallMonitor::get().tick (nowMs, scanningNow, scanningNow ? scanner->workerLimitNow() : 0,
                                                      scanningNow ? scanner->workerCount() : 0, appInFrontAndVisible());
    // Adaptive concurrency (SV-R26): when the interface misses a frame during a scan, decode with
    // half the workers for 10 s, then return to all of them.
    if (scanningNow && scanner->workerCount() > 1)
    {
        if (interval > 83.3)
        {
            if (scanner->workerLimitNow() > std::max (1, scanner->workerCount() / 2))
                log::info ("interface interval " + fmt1 (interval) + " ms during a scan: decoding with " + std::to_string (std::max (1, scanner->workerCount() / 2))
                           + " of " + std::to_string (scanner->workerCount()) + " workers for 10 s");
            scanner->setWorkerLimit (std::max (1, scanner->workerCount() / 2));
            workerReducedAtMs = nowMs;
        }
        else if (workerReducedAtMs > 0 && nowMs - workerReducedAtMs > 10000)
        {
            scanner->setWorkerLimit (scanner->workerCount());
            workerReducedAtMs = 0;
        }
    }
    { StallScope scope ("free finished sounds"); engine.collectGarbage(); }   // large buffers are released here, never on the audio thread
    completeAuditionIfStarted();
    if (scanner)
    {
        const auto analysed = scanner->progress().analysed.load() + scanner->progress().discovered.load() + scanner->progress().metadataDone.load();
        const double now = nowMs / 1000.0;
        // While the scan runs, results are refreshed at most every 1.5 s as files are added. (SV-R25:
        // this also ran after the scan had ended and re-armed the "finished" branch below, so the
        // last scan was recorded again, and the results refreshed, every 1.5 s indefinitely.)
        if (scanner->running() && analysed != lastAnalysedSeen && now - lastRefresh > 1.5)
        {
            StallScope scope ("refresh results during scan");
            lastAnalysedSeen = analysed;
            lastRefresh = now;
            {
                StallScope v ("reload vocabulary");
                vocab = std::make_unique<library::Vocabulary> (library::Vocabulary::load (*db));
                engineSearch = std::make_unique<search::Engine> (*db, *vocab);
            }
            refresh (true);
        }
        if (! scanner->running() && scanner->progress().state.load() >= 4 && ! scanRecorded)
        {
            StallScope scope ("scan finished");
            scanRecorded = true;
            if (scanActivityHeld) { endUserInitiatedActivity(); scanActivityHeld = false; }
            if (scanMeasures) lastMeasured = measuring();                      // kept when a scan follows at once
            if (scanner->options().measureOnly.empty()) recordFinishedScan();  // a measurement of chosen samples is not a scan
            if (similar && opts.autoUpdate) similar->requestUpdate (true);   // Stream E: index what the scan added or changed
            forgetPaths();    // SV-R44: the scan may have recorded aliases and links (paths change)
            refresh (true);
            log::info ("scan finished: " + scanReason + "\n" + measurementsText());
        }
        if (! scanner->running() && ! pendingScanReason.empty() && scanner->progress().state.load() != 5)
        {
            const auto why = pendingScanReason;
            pendingScanReason.clear();
            rescan (false, 0, why + " (requested during the previous scan)");
        }
    }
    if (similar) similar->setPaused (paused || scanningNow);   // Stream E: indexing waits for scans and "Pause analysis"
    handleFileChanges (nowMs);
    handleVolumeChanges (nowMs);
    // With automatic checkpoints off on this connection, an idle app checkpoints the WAL on a worker
    // with its own connection every 30 s (a scan's connections checkpoint on their own).
    if (! scanningNow && nowMs - lastCheckpointMs > 30000.0)
    {
        lastCheckpointMs = nowMs;
        background.push_back (std::async (std::launch::async, [file = opts.database]
        {
            try { db::Database::open (file)->exec ("PRAGMA wal_checkpoint(PASSIVE)"); }
            catch (const std::exception& e) { log::warning (std::string ("background checkpoint: ") + e.what()); }
        }));
    }
    background.erase (std::remove_if (background.begin(), background.end(),
                                      [] (std::future<void>& f) { return f.wait_for (std::chrono::seconds (0)) == std::future_status::ready; }),
                      background.end());
    // The status line is updated when its text changes (it used to be rebuilt, with a database
    // count, on every tick while a scanner existed).
    if (const auto st = statusText(); st != lastStatusText)
    {
        StallScope scope ("status update");
        lastStatusText = st;
        notify (onStatus);
    }
    notes.fade (0.85f);
    {
        StallScope scope ("transport update");
        notify (onTransport);
    }
}

void AppModel::handleFileChanges (double nowMs)
{
    // SV-R25: notifications are checked against the catalogue (on a worker thread) and a scan starts
    // only if a file a scan would act on was added, changed or removed, at most every 5 s.
    if (changeCheck.valid())
    {
        if (changeCheck.wait_for (std::chrono::seconds (0)) != std::future_status::ready) return;
        library::ChangeSummary s;
        try { s = changeCheck.get(); }
        catch (const std::exception& e) { s.unchecked = 1; log::warning (std::string ("file change check failed: ") + e.what()); }
        ++watch.checks;
        watch.lastCheck = s.text();
        if (! s.any())
        {
            ++watch.checksWithoutChange;
            log::info ("file notifications checked, no scan needed: " + s.text());
            return;
        }
        const std::string why = "files changed on disk: " + s.text();
        if (scanner && scanner->running()) { pendingScanReason = why; return; }
        ++watch.scansStarted;
        lastAutoScanMs = nowMs;
        rescan (false, 0, why);
        return;
    }
    if (! filesChanged.load() || (scanner && scanner->running()) || nowMs - lastAutoScanMs < 5000) return;
    filesChanged = false;
    std::vector<platform::FileEvent> events;
    { std::lock_guard<std::mutex> l (watchMutex); events.swap (watchEvents); }
    if (events.empty()) return;
    const fs::path file = opts.database;
    changeCheck = std::async (std::launch::async, [file, events = std::move (events)]
    {
        auto readDb = db::Database::open (file, db::Database::Mode::readOnly);
        return library::verifyChanges (*readDb, events);
    });
}

void AppModel::handleVolumeChanges (double nowMs)
{
    // SV-R44: when a drive is connected, ejected or remounted, the volume states and every recorded
    // Finder alias and folder link target are looked for again on a worker (never here: that asks
    // drives), at most every 2 s and not while a scan runs (a scan does it itself). Files behind an
    // alias whose drive came back are then available again, with no rescan.
    if (volumeCheck.valid())
    {
        if (volumeCheck.wait_for (std::chrono::seconds (0)) != std::future_status::ready) return;
        const VolumeCheck r = volumeCheck.get();
        mountSignature = r.signature;
        if (! r.error.empty()) log::warning ("volume and alias check failed: " + r.error);
        if (r.changes > 0)
        {
            StallScope scope ("volumes or alias targets changed");
            forgetPaths();
            refresh (true);
            notify (onData);
        }
        return;
    }
    // Review 02: also when the app comes to the front (a target may have been moved or renamed in Finder
    // meanwhile) or when the waveform service newly found a file not available, whatever the volumes.
    if (const bool front = appInFrontAndVisible(); front != wasInFront) { if (front) linkCheckWanted = true; wasInFront = front; }
    if (waveforms)
    {
        const auto c = waveforms->counters();
        const auto it = c.failuresByReason.find ("not_available");
        const std::int64_t n = it == c.failuresByReason.end() ? 0 : it->second;
        if (n > waveformNotAvailableSeen) { linkCheckWanted = true; waveformNotAvailableSeen = n; }
    }
    if ((scanner && scanner->running()) || nowMs - lastVolumeCheckMs < 2000.0) return;
    lastVolumeCheckMs = nowMs;
    const bool force = linkCheckWanted;
    linkCheckWanted = false;
    volumeCheck = std::async (std::launch::async, [file = opts.database, known = mountSignature, force]
    {
        VolumeCheck r;
        try
        {
            r.signature = platform::mountedVolumesSignature();
            const bool volumesChanged = known.empty() || r.signature != known;
            if (! volumesChanged && ! force) return r;                 // nothing mounted or ejected since the last check, nothing asked
            auto conn = db::Database::open (file);
            if (volumesChanged) r.changes = library::refreshVolumeStates (*conn);
            r.changes += library::refreshLibraryLinks (*conn);          // no system call when no alias or link is recorded
        }
        catch (const std::exception& e) { r.error = e.what(); }
        return r;
    });
}

void AppModel::revalidateAfterFailedLoad (std::int64_t id)
{
    // Only for files found through an alias or link (database only, here), once per selection, and,
    // like the volume check, not while a scan runs (the scan records that library's aliases itself).
    if (revalidatedAuditionId == id || samplePath (id).linkId == 0 || (scanner && scanner->running())) return;
    revalidatedAuditionId = id;
    const auto flag = alive;
    const fs::path file = opts.database;
    background.push_back (std::async (std::launch::async, [this, flag, file, id, asked = browserRequests]
    {
        library::Revalidation r;
        std::string error;
        try { auto conn = db::Database::open (file); r = library::revalidateSamplePath (*conn, id); }
        catch (const std::exception& e) { error = e.what(); }
        juce::MessageManager::callAsync ([this, flag, id, r, error, asked]
        {
            if (! *flag) return;
            if (! error.empty()) { log::warning ("alias check after a failed load: " + error); return; }
            if (r.changedSinceScan) log::info ("a file found through an alias differs from its catalogue entry; the next scan analyses it again");
            if (r.linksChanged <= 0) return;
            forgetPaths();
            refresh (true);
            notify (onData);
            if (r.present && selectedId() == id && asked == browserRequests) auditionSelected();     // tried once more (revalidatedAuditionId stops a loop)
        });
    }));
}

// ---- audition -----------------------------------------------------------------------------------------
double percentileOf (std::vector<double> v, double p) { return search::percentile (std::move (v), p); }

std::string AppModel::measurementsText() const
{
    std::ostringstream o;
    const auto& gaps = StallMonitor::get().intervals (true);
    const auto& gapCounts = StallMonitor::get().counts (true);
    o << "UI message-thread intervals while scanning (timer at 30 Hz, expected ~33 ms): ";
    if (gapCounts.ticks == 0) o << "no scan observed";
    else o << "p50 " << fmt1 (percentileOf (gaps, 0.5)) << " ms, p95 " << fmt1 (percentileOf (gaps, 0.95))
           << " ms, max " << fmt1 (gapCounts.maxMs) << " ms over " << gapCounts.ticks << " ticks; " << gapCounts.over83 << " over 83 ms";
    o << "\nSelection to first audio block (from the key press or click to the audio thread rendering the sound): ";
    if (auditionFirstBlockMs.empty()) o << "no auditions yet";
    else o << "p50 " << fmt1 (percentileOf (auditionFirstBlockMs, 0.5)) << " ms, p95 " << fmt1 (percentileOf (auditionFirstBlockMs, 0.95))
           << " ms, max " << fmt1 (*std::max_element (auditionFirstBlockMs.begin(), auditionFirstBlockMs.end())) << " ms over " << auditionFirstBlockMs.size() << " auditions";
    o << "\nAudition request to play command (decode and convert, or cache hit): ";
    if (auditionLatencyMs.empty()) o << "no auditions yet";
    else o << "p50 " << fmt1 (percentileOf (auditionLatencyMs, 0.5)) << " ms, p95 " << fmt1 (percentileOf (auditionLatencyMs, 0.95)) << " ms over "
           << auditionLatencyMs.size() << " auditions";
    if (devices)
        if (auto* d = devices->getCurrentAudioDevice())
            o << "\nOutput device latency: " << fmt1 (1000.0 * (d->getOutputLatencyInSamples() + d->getCurrentBufferSizeSamples()) / d->getCurrentSampleRate())
              << " ms (" << d->getName() << ", " << d->getCurrentBufferSizeSamples() << " samples at " << (int) d->getCurrentSampleRate() << " Hz)";
    return o.str();
}

int AppModel::outputChannels() const
{
    if (auto* d = devices ? devices->getCurrentAudioDevice() : nullptr) return d->getActiveOutputChannels().countNumberOfSetBits();
    return simulatedRunning ? simulatedChannels.load() : 0;
}

std::string AppModel::soundText() const
{
    std::ostringstream o;
    o << "Sound output: ";
    if (auto* d = devices ? devices->getCurrentAudioDevice() : nullptr)
    {
        const auto names = d->getOutputChannelNames();
        const auto on = d->getActiveOutputChannels();
        o << d->getName() << " (" << d->getTypeName() << "), " << names.size() << (names.size() == 1 ? " output channel, " : " output channels, ") << (int) d->getCurrentSampleRate() << " Hz; in use: ";
        juce::StringArray used;
        for (int i = 0; i < names.size(); ++i) if (on[i]) used.add (names[i]);
        o << (used.isEmpty() ? juce::String ("none") : used.joinIntoString (", ")) << ". ";
        o << (used.size() >= 2 ? "Left goes to the first, right to the second" : used.size() == 1 ? "One channel only: it gets left and right added together, (L + R) / 2, so stereo width cannot be heard" : "Nothing is heard");
    }
    else if (simulatedRunning) o << "none (a test's own, " << simulatedChannels << (simulatedChannels == 1 ? " channel, " : " channels, ") << (int) opts.simulatedRate << " Hz)" << (simulatedChannels == 1 ? "; it gets left and right added together, (L + R) / 2, so stereo width cannot be heard" : "");
    else o << "none open";
    o << "\nPlayed last: " << lastPlayed << "\n";
    return o.str();
}

void AppModel::completeAuditionIfStarted()
{
    if (auditionRequestedNanos == 0 || engine.clipsStarted() == clipsStartedSeen) return;
    {
        clipsStartedSeen = engine.clipsStarted();
        // SV-R36: one event, two named spans with fixed boundaries, both recorded together:
        //  - selection to first audio block (authoritative): from the selection input event (the
        //    key press or click, before the interface updates for the new selection), or from the
        //    audition request when there was no selection event (Space, a repeat), to the audio
        //    thread starting to render the sound;
        //  - audition request to first audio block: the same end point, from the audition request,
        //    after the interface has handled the selection. The difference is selection handling.
        const double requestToBlock = (double) (engine.lastStartNanos() - auditionRequestedNanos) / 1.0e6;
        const double selection = pendingAudition ? std::max (0.0, pendingAudition->selectionMs) : 0.0;
        if (requestToBlock >= 0 && auditionFirstBlockMs.size() < 100000)
        {
            auditionFirstBlockMs.push_back (requestToBlock + selection);
            auditionRequestToBlockMs.push_back (requestToBlock);
        }
        if (pendingAudition && playCommandNs > 0)
        {
            pendingAudition->commandToBlockMs = (double) (engine.lastStartNanos() - playCommandNs) / 1e6;
            pendingAudition->requestToBlockMs = requestToBlock;
            pendingAudition->totalMs = requestToBlock + selection;
            if (auditions.size() < 100000) auditions.push_back (*pendingAudition);
        }
        pendingAudition.reset();
        playCommandNs = 0;
        auditionRequestedNanos = 0;
    }
}

void AppModel::auditionNotPlayed (const std::string& why)
{
    if (! pendingAudition) return;
    pendingAudition->notPlayed = why;
    if (auditionsNotPlayed.size() < 100000) auditionsNotPlayed.push_back (*pendingAudition);
    pendingAudition.reset();
    playCommandNs = 0;
    auditionRequestedNanos = 0;
}

std::vector<std::int64_t> AppModel::auditionedSampleIds() const
{
    std::set<std::int64_t> ids;
    for (auto* list : { &auditions, &auditionsNotPlayed })
        for (auto& a : *list) ids.insert (a.sampleId);
    return { ids.begin(), ids.end() };
}

void AppModel::auditionSelected()
{
    StallScope stallScope ("start audition");
    auto* r = row (list().selected);
    if (r && r->id < 0)
    {
        // a virtual sample of a saved order (doc 10): rendered on a worker, then played; a pending reference plays nothing
        if (const auto v = selectedVirtualId(); v && audioAvailable()) auditionVirtual (*v);
        return;
    }
    if (! r || r->id <= 0 || ! audioAvailable()) return;
    const auto id = r->id;
    // Closeout: an audition whose first block was rendered since the last poll is recorded now, not
    // lost when this request replaces it (fast browsing); one that never played is recorded as such.
    completeAuditionIfStarted();
    auditionNotPlayed ("replaced by a newer audition request before it played");
    if (revalidatedAuditionId != id) revalidatedAuditionId = 0;     // Review 02: one alias check per selected file
    auditionRequestedAt = juce::Time::getMillisecondCounterHiRes();
    clipsStartedSeen = engine.clipsStarted();
    auditionRequestedNanos = steadyNs();
    // SV-R18: one record per audition, completed when the first audio block containing it is rendered.
    AuditionRecord rec;
    rec.extension = r->extension;
    rec.sourceSeconds = r->durationMs >= 0 ? (double) r->durationMs / 1000.0 : -1.0;
    // SV-R38: the storage kind the system reported for the volume (internal, external, network or
    // unknown); never assumed internal.
    // Closeout: the library and volume are recorded too (numbers, no names), so the report can show
    // which volume each audition was attributed to.
    rec.sampleId = id;
    {
        auto vk = db->prepare ("SELECT v.storage_kind, l.id, v.id FROM sample_files s JOIN libraries l ON l.id = s.library_id"
                               " JOIN volumes v ON v.id = l.volume_id WHERE s.id = ?1");
        vk.bind (1, id);
        if (vk.step()) { rec.location = vk.text (0); rec.libraryId = vk.int64 (1); rec.volumeId = vk.int64 (2); }
        else rec.location = "unknown";
    }
    if (selectionStartNs > 0) rec.selectionMs = (double) (auditionRequestedNanos - selectionStartNs) / 1e6;
    selectionStartNs = 0;
    const auto name = r->filename;
    const auto asked = newListRequest();
    const auto have = loader.cached (id, engine.deviceRate());
    // D-77: a float file's clip is played only after the loader has looked whether the file is still the one that was measured
    if (have && (! have->canExceed || ! samplePath (id).available()))
    {
        rec.cacheHit = true;
        playCommandNs = steadyNs();
        pendingAudition = rec;
        if (offerListSound (name, have, "the lists: the original")) auditionLatencyMs.push_back (juce::Time::getMillisecondCounterHiRes() - auditionRequestedAt);
        else auditionNotPlayed ("it was asked about first, or refused");
        notify (onTransport);
        return;
    }
    pendingAudition = rec;
    // SV-R44: a file found through a Finder alias or folder link whose target is away is not asked of
    // the disk; the report counts it with the reason (no names). Offline libraries are as before.
    const auto where = samplePath (id);
    if (where.access == library::FileAccess::targetUnavailable || where.access == library::FileAccess::targetBroken)
    {
        auditionNotPlayed ("the file is not available: the target of the Finder alias or folder link it was found through is not available");
        return;
    }
    const auto flag = alive;
    loader.request (id, where.path, engine.deviceRate(), [this, flag, id, asked, name] (engine::ClipPtr clip, std::string)
    {
        if (! clip)
        {
            // Closeout: a failed load is recorded (the reason only; the loader's message can name the file).
            // Review 02: a file found through an alias may have had its target moved or renamed; it is
            // checked on a worker and, if found again, auditioned once more.
            juce::MessageManager::callAsync ([this, flag, id, asked]
            {
                if (! *flag || asked != browserRequests) return;          // D-62: an editor has the sound since; D-77: or something else was chosen
                measuringDone();
                if (pendingAudition && pendingAudition->sampleId == id) auditionNotPlayed ("the file could not be loaded");
                revalidateAfterFailedLoad (id);
            });
            return;
        }
        juce::MessageManager::callAsync ([this, flag, clip, id, asked, name]
        {
            if (! *flag || asked != browserRequests) return;              // D-62: an editor has the sound since; D-77: or something else was chosen
            measuringDone();
            if (selectedId() != id)
            {
                if (pendingAudition && pendingAudition->sampleId == id && playCommandNs == 0)
                    auditionNotPlayed ("another sample was selected before the sound was ready");
                return;
            }
            {
                playCommandNs = steadyNs();
                if (pendingAudition && clip->timing.requestedNs < auditionRequestedNanos) pendingAudition->cacheHit = true;       // from the cache, after a look at the file
                else if (pendingAudition)
                {
                    const auto& tm = clip->timing;
                    auto& p = *pendingAudition;
                    p.queueMs = (double) (tm.startedNs - tm.requestedNs) / 1e6;
                    p.openMs = (double) (tm.openedNs - tm.startedNs) / 1e6;
                    p.firstChunkMs = (double) (tm.firstReadyNs - tm.openedNs) / 1e6;
                    p.handoffMs = (double) (playCommandNs - tm.firstReadyNs) / 1e6;
                    p.progressive = tm.progressive;
                    p.limited = clip->limitedForAudition;
                }
                if (offerListSound (name, clip, "the lists: the original")) auditionLatencyMs.push_back (juce::Time::getMillisecondCounterHiRes() - auditionRequestedAt);
                else auditionNotPlayed ("it was asked about first, or refused");
                notify (onTransport);
            }
        });
    }, [this, flag, asked, name] { juce::MessageManager::callAsync ([this, flag, asked, name] { if (*flag) showMeasuring (asked, name); }); });
}

void AppModel::auditionSample (std::int64_t id)
{
    // Stream E (the Similar tab): a match is played without selecting it. A pending audition of the selection
    // that has not started is recorded as replaced, as a newer request would (SV-R18 evidence stays exact).
    if (id <= 0 || ! audioAvailable()) return;
    completeAuditionIfStarted();
    auditionNotPlayed ("replaced by a sound played from the Similar tab before it played");
    const auto asked = newListRequest();
    const auto where = samplePath (id);
    const auto name = pathToUtf8 (where.path.filename());
    if (const auto c = loader.cached (id, engine.deviceRate()); c && (! c->canExceed || ! where.available()))
    {
        (void) offerListSound (name, c, "the lists: the original");
        notify (onTransport);
        return;
    }
    if (! where.available()) return;
    const auto flag = alive;
    loader.request (id, where.path, engine.deviceRate(), [this, flag, asked, name] (engine::ClipPtr clip, std::string)
    {
        juce::MessageManager::callAsync ([this, flag, clip, asked, name]
        {
            if (! *flag || asked != browserRequests) return;
            measuringDone();
            if (! clip) return;
            (void) offerListSound (name, clip, "the lists: the original");
            notify (onTransport);
        });
    }, [this, flag, asked, name] { juce::MessageManager::callAsync ([this, flag, asked, name] { if (*flag) showMeasuring (asked, name); }); });
}

std::uint64_t AppModel::newListRequest()
{
    dropPendingBrowserSounds();
    if (! playProblem.empty()) { playProblem.clear(); notify (onStatus); }      // about the sound chosen before
    return browserRequests;
}

void AppModel::showMeasuring (std::uint64_t asked, const std::string& name)
{
    if (asked != browserRequests) return;
    measuringPeak = true;
    playPending = "Measuring \xE2\x80\x9C" + name + "\xE2\x80\x9D before it plays\xE2\x80\xA6";
    notify (onStatus);
}

void AppModel::measuringDone()
{
    if (! std::exchange (measuringPeak, false)) return;
    playPending.clear();
    notify (onStatus);
}

std::optional<std::string> AppModel::recordPairDecision (std::int64_t sampleId, std::int64_t otherId,
                                                         std::optional<similarity::PairDecision> decision, std::optional<double> shownScore)
{
    if (! similar) return std::string ("Similarity is not available in this build.");
    if (auto why = writesBlocked()) return why;
    StallScope scope ("near-duplicate decision");
    const auto r = decision ? similar->decide (*db, sampleId, otherId, *decision, shownScore) : similar->withdraw (*db, sampleId, otherId);
    if (! r) return r.error().message;
    return std::nullopt;
}

std::optional<std::string> AppModel::chooseDuplicateToKeep (similarity::Classification kind, const std::string& groupKey, std::optional<std::int64_t> sampleId)
{
    if (auto why = writesBlocked()) return why;
    StallScope scope ("duplicate review note");
    const auto r = similarity::service::chooseToKeep (*db, kind, groupKey, sampleId);
    if (! r) return r.error().message;
    return std::nullopt;
}

AppModel::BrowsePlace AppModel::placeToShow (std::int64_t id)
{
    StallScope scope ("where a sample is listed");
    const ListScope here (*this, ListId::library);
    auto st = db->prepare ("SELECT s.library_id, l.name, l.enabled, s.filename FROM sample_files s JOIN libraries l ON l.id = s.library_id"
                           " WHERE s.id = ? AND s.status <> 'trashed'");
    st.bind (1, id);
    if (! st.step()) return { std::nullopt, "Not in the library", "This file is no longer in the library. Refresh the list you came from." };
    if (st.int64 (2) == 0)
        return { std::nullopt, "In a disabled library", "This file is no longer in an enabled library: \"" + st.text (1) + "\" is disabled. To see its files again, "
                                                        "right-click the library in the sidebar and enable it." };
    search::Query all, own;
    own.libraryId = st.int64 (0);
    all.hideOffline = own.hideOffline = list().hideOffline;
    if (engineSearch->indexOf (all, id)) return { Source(), {}, {} };
    if (engineSearch->indexOf (own, id))
    {
        Source s;
        s.kind = SourceKind::folder;
        s.libraryId = *own.libraryId;
        s.label = st.text (1);
        return { s, {}, {} };
    }
    own.hideOffline = false;
    if (list().hideOffline && engineSearch->indexOf (own, id))
        return { std::nullopt, "Hidden because it is offline", "\"" + st.text (3) + "\" is on a drive that is not connected, and \"Hide files that are offline\" is on, "
                 "so the browser does not list it. Connect the drive, or click Smart or Text at the end of the search field and untick \"Hide files that are offline\"." };
    return { std::nullopt, "Not in the list", "The browser does not list \"" + st.text (3) + "\". Refresh the list you came from." };
}

bool AppModel::selectSample (std::int64_t id)
{
    const ListScope here (*this, scoped.value_or (ListId::library));
    StallScope scope ("show a sample in the browser");
    const auto at = engineSearch->indexOf (list().parsed.query, id);
    if (! at) return false;
    select ((int) *at, false);
    return true;
}

void AppModel::togglePlay() { if (editorTransport && editorTransport (true)) return; if (engine.isPlaying() || measuringPeak) stop(); else auditionSelected(); }

// ------------------------------------------------------------------------- virtual samples (doc 10)
std::optional<std::int64_t> AppModel::selectedVirtualId()
{
    const auto* r = row (list().selected);
    const auto* m = manualRow (list().selected);
    if (r && r->id < 0 && m && m->kind == ManualRow::Kind::virtualSample) return -r->id;
    return std::nullopt;
}

std::optional<std::int64_t> AppModel::virtualSampleSource (std::int64_t virtualId)
{
    auto v = editor::RecipeStore (*db).virtualSample (virtualId);
    if (! v) return std::nullopt;
    return v->sourceSampleId;
}

bool AppModel::addVirtualSamples (std::int64_t node, const std::vector<std::int64_t>& virtualIds)
{
    std::vector<virt::ItemRef> refs;
    for (auto id : virtualIds) refs.push_back ({ virt::ItemRef::Kind::virtualSample, id });
    return organise ("Could not add the virtual sample", [&]() -> sv::Result<void>
    {
        auto r = organiser->addItems (virt::NodeId { node }, refs);
        if (! r) return r.error();
        return {};
    });
}

void AppModel::keepVirtualRender (const std::string& key, engine::ClipPtr clip)
{
    if (! clip) return;
    for (auto it = virtualRenders.begin(); it != virtualRenders.end(); ++it)
        if (it->key == key) { virtualRenders.splice (virtualRenders.begin(), virtualRenders, it); return; }
    const std::size_t bytes = clip->samples.size() * sizeof (float);
    if (bytes > virtualRenderBudget) return;
    // the least recently used go first; the engine keeps its own reference to a clip that is sounding
    while (! virtualRenders.empty() && virtualRenderBytes + bytes > virtualRenderBudget)
    {
        virtualRenderBytes -= virtualRenders.back().bytes;
        virtualRenders.pop_back();
    }
    virtualRenders.push_front ({ key, std::move (clip), bytes });
    virtualRenderBytes += bytes;
}

AppModel::EditedSound AppModel::editedSound (std::int64_t virtualId)
{
    EditedSound e;
    e.name = "virtual sample " + std::to_string (virtualId);
    editor::RecipeStore store (*db);
    auto v = store.virtualSample (virtualId);
    if (! v) { e.problem = v.error().message; return e; }
    e.name = v->name;
    e.recipeId = v->recipeId;
    e.sourceId = v->sourceSampleId;
    // the source: its library online, its file there, and still the PCM the recipe was made from (the
    // catalogue's PCM hash; the render verifies the decoded PCM again)
    std::string libraryName, libraryState, status, audioHash;
    bool enabled = true, listed = false;
    {
        auto st = db->prepare ("SELECT l.name, l.state, l.enabled, s.status, lower(hex(s.audio_hash)), s.filename FROM sample_files s"
                               " JOIN libraries l ON l.id = s.library_id WHERE s.id = ?1");
        st.bind (1, v->sourceSampleId);
        if ((listed = st.step()))
        {
            libraryName = st.text (0); libraryState = st.text (1); enabled = st.int32 (2) != 0; status = st.text (3); audioHash = st.text (4);
            e.sourceName = st.text (5);
        }
    }
    auto recipe = store.recipe (v->recipeId);
    const bool there = listed && enabled && libraryState != "offline" && status != "missing";
    if (! recipe) { e.problem = recipe.error().message; e.notMade = true; e.sourceThere = there; return e; }
    e.edit = std::make_shared<const recipe::Recipe> (*recipe);
    // a recipe this renderer refuses plays nothing and is not drawn, with the renderer's own reason
    if (const auto problems = render::checkRenderable (*recipe); ! problems.empty()) { e.problem = render::inPlainWords (problems.front(), *recipe); e.notMade = true; e.sourceThere = there; return e; }
    e.sourceAway = true;
    if (! listed) { e.problem = "its source sample is no longer in the library"; return e; }
    if (libraryState == "offline" || ! enabled) { e.problem = "its source is on " + libraryName + ", which is offline"; return e; }
    if (status == "missing") { e.problem = "its source file is missing"; return e; }
    // the catalogue keeps the 16 bytes of the same hash (sv-pcm-f32le/1) that the recipe writes as "xxh3-128:<32 hex>"
    if (audioHash.size() == 32 && recipe->source.audioHash.rfind ("xxh3-128:", 0) == 0 && recipe->source.audioHash.substr (9) != audioHash)
    {
        e.problem = "its source file has changed since the virtual sample was made";
        return e;
    }
    const auto where = samplePath (v->sourceSampleId);
    if (where.access == library::FileAccess::targetUnavailable || where.access == library::FileAccess::targetBroken)
    {
        e.problem = "its source file is not available (the target of the Finder alias or folder link it was found through is away)";
        return e;
    }
    e.sourceAway = false;
    e.file = where.path;
    // the render key (C4) from the recipe's own description of its source: no audio is read for a key
    contracts::PcmInfo info;
    info.channels = (int) recipe->source.channels;
    info.sampleRate = (double) recipe->source.sampleRate;
    info.frames = recipe->source.frames;
    info.pcmHash = recipe->source.audioHash;
    const auto key = render::FileRenderer().keyFor (info, *recipe, render::RenderSettings {});
    if (! key) { e.problem = key.error().message; return e; }
    e.renderKey = contracts::renderKeyDigest (*key);
    return e;
}

// ---- the waveform of an edited sample (D-61) ---------------------------------------------------------------------
struct AppModel::RenderSource      // used on the waveform service's render thread only
{
    std::string audioHash;
    std::filesystem::path file;
    std::shared_ptr<const render::SourcePcm> pcm;
};

const AppModel::EditedSound& AppModel::knownEditedSound (std::int64_t virtualId)
{
    // the version is asked every time (one indexed row), so that a new one is seen however it was saved
    auto st = db->prepare ("SELECT recipe_id FROM virtual_samples WHERE id = ?1");
    st.bind (1, virtualId);
    const auto version = st.step() ? st.int64 (0) : std::int64_t (0);
    if (const auto it = editedSounds.find (virtualId); it != editedSounds.end() && it->second.recipeId == version) return it->second;
    if (editedSounds.size() > 5000) editedSounds.clear();
    return editedSounds[virtualId] = editedSound (virtualId);
}

std::string AppModel::editedFrom (std::int64_t virtualId) { return knownEditedSound (virtualId).sourceName; }

AppModel::EditedWave AppModel::editedWaveform (const search::Row& row, int priority)
{
    EditedWave out;
    if (! waveforms || row.id >= 0) return out;
    const auto& e = knownEditedSound (-row.id);
    if (! e.problem.empty()) { out.note = (e.sourceAway ? "No waveform: " : "This edit cannot be drawn: ") + e.problem; return out; }
    const auto key = "edited:" + e.renderKey;
    if ((out.levels = waveforms->find (key)) != nullptr) return out;
    waveform::Request r;
    r.key = key;
    r.priority = priority;
    if (! renderSource) renderSource = std::make_shared<RenderSource>();
    r.make = [recipe = e.edit, file = e.file, last = renderSource] (const waveform::Request::Unwanted& unwanted, std::string& error) -> std::shared_ptr<const waveform::Levels>
    {
        const auto& hash = recipe->source.audioHash;
        if (last->pcm == nullptr || last->audioHash != hash || last->file != file)      // the edits of one break share it
        {
            last->pcm.reset();
            std::error_code ec;
            if (! std::filesystem::exists (file, ec)) { error = "the file is not available"; return nullptr; }
            if (audio::isCloudPlaceholder (file)) { error = "the file is in the cloud and not on this Mac"; return nullptr; }
            auto reader = audio::PcmReader::open (file);
            if (! reader) { error = reader.error().message; return nullptr; }
            if (unwanted()) return nullptr;
            auto all = render::readAll (**reader);
            if (! all) { error = all.error().message; return nullptr; }
            *last = RenderSource { hash, file, std::make_shared<const render::SourcePcm> (*std::move (all)) };
        }
        if (unwanted()) return nullptr;
        const render::CancelCheck stop { &unwanted, [] (const void* f) { return (*static_cast<const waveform::Request::Unwanted*> (f))(); } };
        const auto made = render::renderAudio (*last->pcm, *recipe, {}, stop);            // what the audition and the exported file hold
        std::size_t bytes = 0;
        for (const auto& c : last->pcm->channels) bytes += c.size() * sizeof (float);
        if (bytes > virtualSourceBudget) last->pcm.reset();
        if (! made)
        {
            if (! unwanted()) error = made.error().message;
            return nullptr;
        }
        const int channels = (int) made->channels.size();
        waveform::LevelBuilder b (channels, made->sampleRate);
        std::vector<float> block;
        for (std::int64_t at = 0; at < made->frames(); at += 8192)
        {
            const auto n = std::min<std::int64_t> (8192, made->frames() - at);
            block.resize ((std::size_t) (n * channels));
            for (std::int64_t i = 0; i < n; ++i)
                for (int c = 0; c < channels; ++c) block[(std::size_t) (i * channels + c)] = (float) made->channels[(std::size_t) c][(std::size_t) (at + i)];
            b.add (block.data(), n);
        }
        auto levels = std::make_shared<const waveform::Levels> (b.finish());
        if (levels->frames == 0) { error = "the edit holds no audio"; return nullptr; }
        return levels;
    };
    waveforms->request (std::move (r));
    const auto why = waveforms->failure (key);
    out.note = why.empty() ? "Drawing the waveform" : "No waveform: " + (why == "the file is not available" ? std::string ("its source file is not available") : why);
    return out;
}

void AppModel::editedInView (const std::vector<std::int64_t>& virtualIds)
{
    auto& wanted = editedWanted[(std::size_t) currentList()];
    if (wanted == virtualIds) return;
    wanted = virtualIds;
    dropUnseenRenders();
}

void AppModel::editedInStrip (std::optional<std::int64_t> virtualId)
{
    const std::vector<std::int64_t> now = virtualId ? std::vector<std::int64_t> { *virtualId } : std::vector<std::int64_t>();
    if (editedWanted[2] == now) return;
    editedWanted[2] = now;
    dropUnseenRenders();
}

void AppModel::dropUnseenRenders()
{
    if (! waveforms) return;
    std::set<std::string> keys;
    for (const auto& ids : editedWanted) for (const auto id : ids) if (const auto& e = knownEditedSound (id); ! e.renderKey.empty()) keys.insert ("edited:" + e.renderKey);
    waveforms->keepRenders (keys);
}

void AppModel::auditionVirtual (std::int64_t virtualId)
{
    StallScope stallScope ("start virtual sample audition");
    // a catalogue audition waiting for its sound is replaced, as by another sample (the report counts it)
    completeAuditionIfStarted();
    auditionNotPlayed ("replaced by a newer audition request before it played");
    (void) newListRequest();
    const int generation = virtualAuditionGeneration->fetch_add (1) + 1;
    auto refuse = [this] (const std::string& name, const std::string& why)
    {
        playProblem = "Cannot play \xE2\x80\x9C" + name + "\xE2\x80\x9D: " + why;
        notify (onStatus);
    };
    const auto v = editedSound (virtualId);
    if (v.notMade)         // Review 12, ruling 7: silent, with the reason and the original's name
    {
        playProblem = editor::notPlayed (v.name, v.problem, v.sourceName, v.sourceThere);
        notify (onStatus);
        return;
    }
    if (! v.problem.empty()) { refuse (v.name, v.problem); return; }
    const double rate = engine.deviceRate();
    const std::string cacheKey = v.renderKey + "@" + std::to_string ((long long) std::llround (rate));
    for (auto it = virtualRenders.begin(); it != virtualRenders.end(); ++it)
        if (it->key == cacheKey)
        {
            virtualRenders.splice (virtualRenders.begin(), virtualRenders, it);
            (void) offerListSound (v.name, it->clip, "the lists: an edited sample as it is saved");
            return;
        }
    playPending = "Rendering \xE2\x80\x9C" + v.name + "\xE2\x80\x9D\xE2\x80\xA6";
    notify (onStatus);
    // on a worker: the source decoded through C1 (unless it is the one decoded last), rendered by Stream C's
    // renderer (which checks the PCM against the recipe) and resampled to the device rate; the audio thread
    // only reads the clip (rule 3)
    std::shared_ptr<const render::SourcePcm> decoded;
    if (lastVirtualSource.pcm && lastVirtualSource.sampleId == v.sourceId && lastVirtualSource.audioHash == v.edit->source.audioHash)
        decoded = lastVirtualSource.pcm;
    const auto flag = alive;
    const auto gen = virtualAuditionGeneration;
    startWorker ([this, flag, gen, generation, virtualId, name = v.name, sourceId = v.sourceId, file = v.file, decoded,
                  rec = *v.edit, rate, cacheKey]() mutable
    {
        struct Ticket { const std::atomic<int>* g; int n; } ticket { gen.get(), generation };
        const render::CancelCheck stale { &ticket, [] (const void* t)
        {
            const auto* k = static_cast<const Ticket*> (t);
            return k->g->load() != k->n;
        } };
        std::string error;
        auto source = decoded;
        if (! source)
        {
            if (auto reader = audio::PcmReader::open (file); ! reader) error = reader.error().message;
            else if (auto all = render::readAll (**reader); ! all) error = all.error().message;
            else source = std::make_shared<const render::SourcePcm> (*std::move (all));
        }
        const std::string hash = rec.source.audioHash;
        engine::ClipPtr clip;
        if (source && gen->load() == generation)
        {
            auto made = editor::EditorDocument::processedClip (source, std::move (rec), rate, -virtualId, stale);
            if (made) clip = *made; else error = made.error().message;
        }
        juce::MessageManager::callAsync ([this, flag, gen, generation, virtualId, name, sourceId, source, hash, clip, error, cacheKey]
        {
            if (! flag->load()) return;   // the app is closing: nothing here may touch the model
            if (source && source != lastVirtualSource.pcm)
            {
                std::size_t bytes = 0;
                for (const auto& c : source->channels) bytes += c.size() * sizeof (float);
                if (bytes <= virtualSourceBudget) lastVirtualSource = { sourceId, hash, source };
            }
            if (clip) { keepVirtualRender (cacheKey, clip); ++virtualRenderCount; }
            if (gen->load() != generation) return;   // another row was chosen meanwhile
            playPending.clear();
            if (! clip) { playProblem = "Cannot play \xE2\x80\x9C" + name + "\xE2\x80\x9D: " + error; notify (onStatus); return; }
            notify (onStatus);
            if (selectedVirtualId() != virtualId) return;
            (void) offerListSound (name, clip, "the lists: an edited sample as it is saved");
        });
    }, true);
}
bool AppModel::offerListSound (const std::string& name, engine::ClipPtr clip, const char* what)
{
    listsGate.onAsk = [this, name] (const engine::ClipLevel& level) { if (onLoudInList) onLoudInList (name, level); };
    listsGate.onWithdrawn = [this] { if (onLoudInListWithdrawn) onLoudInListWithdrawn(); };
    listsGate.onRefused = [this, name] (const std::string& why) { playProblem = "Cannot play \xE2\x80\x9C" + name + "\xE2\x80\x9D: " + why; notify (onStatus); };
    const auto outcome = listsGate.offer (editor::SoundGate::Way::transport, std::move (clip), [this, what] (editor::LoudGuard::Pass pass)
    {
        playBrowserClip (pass, what);
        notify (onTransport);
    });
    if (outcome != editor::SoundGate::Outcome::started && browserSounds) { browserSounds = false; engine.stop(); notify (onTransport); }     // the row before it does not sound on under this one's name
    return outcome == editor::SoundGate::Outcome::started;
}

void AppModel::stop()
{
    completeAuditionIfStarted();
    auditionNotPlayed ("stopped before it played");
    dropPendingBrowserSounds();                         // D-77: also a file that is being measured or loaded, or an edit being rendered
    browserSounds = false;
    engine.stop();
    notify (onTransport);
}

void AppModel::playBrowserClip (const editor::LoudGuard::Pass& pass, const char* what)
{
    listsGate.withdraw();                               // something else was chosen while a very loud one waited
    ++listSounds;
    browserSounds = true;
    lastPlayed = what;
    engine.play (pass.clip(), loop);
}

void AppModel::dropPendingBrowserSounds()
{
    listsGate.withdraw();
    ++browserRequests;                                  // a file that is being loaded
    virtualAuditionGeneration->fetch_add (1);           // an edited sample that is being rendered
    if (std::exchange (measuringPeak, false)) loader.cancel();      // a long file on a slow drive is not read to its end for nothing
    if (! playPending.empty()) { playPending.clear(); notify (onStatus); }
}

void AppModel::stopBrowserSound()
{
    ++browserSerial;
    dropPendingBrowserSounds();
    completeAuditionIfStarted();
    auditionNotPlayed ("the sample editor was opened before it played");
    if (browserSounds) stop();                          // asked of what was given to the engine, not of the engine: it takes a new clip at its next block
}
double AppModel::positionSeconds() const { return engine.deviceRate() > 0 ? (double) engine.positionFrames() / engine.deviceRate() : 0; }
double AppModel::lengthSeconds() const { return engine.deviceRate() > 0 ? (double) engine.lengthFrames() / engine.deviceRate() : 0; }
double AppModel::cpuPercent() const { return devices ? devices->getCpuUsage() * 100.0 : 0.0; }

juce::String AppModel::midiDeviceName() const
{
    return midiShown;
}

void AppModel::midiChanged()
{
    const auto now = juce::String::fromUTF8 (midi != nullptr ? midi->display().c_str() : "");
    if (now == midiShown) return;
    midiShown = now;
    notify (onStatus);
    notify (onTransport);
}

std::array<float, 8> AppModel::midiActivity() const
{
    return notes.activity();
}

} // namespace sv::gui
