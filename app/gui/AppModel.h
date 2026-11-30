#pragma once
// The interface's view of the library: queries, selection, sidebar tree, details, edits, scanning and
// audition. Runs on the message thread; background work happens in sv_library / sv_engine threads.
#include "sv/audio_io/Peaks.h"
#include "sv/engine/Audition.h"
#include "sv/library/Library.h"
#include "sv/platform/Platform.h"
#include "sv/search/Search.h"
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <atomic>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <thread>
#include <vector>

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
    std::int64_t discovered = 0, analysed = 0, failed = 0, skipped = 0, missing = 0, bytes = 0;
    double wallSeconds = 0, analysisSeconds = 0, cpuSeconds = 0, peakRssMb = 0;
    int analysisThreads = 0;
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
    enum class Kind { heading, library, folder, collection, smart } kind = Kind::heading;
    std::string label, iconKey, nodeKind;
    std::int64_t id = 0, libraryId = 0;
    std::string relPath;
    int depth = 0;
    std::int64_t count = -1;
    std::optional<juce::Colour> colour;
    bool collapsed = false, hasChildren = false, offline = false;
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
};

class AppModel
{
public:
    struct Options { std::filesystem::path database, peaks; bool audio = true; bool watchFolders = true; };
    explicit AppModel (Options);
    ~AppModel();

    db::Database& database() { return *db; }
    const library::Vocabulary& vocabulary() const { return *vocab; }

    // ---- browsing ------------------------------------------------------------------------------
    void setQueryText (const juce::String& text);
    juce::String queryText() const { return text; }
    const std::vector<search::Chip>& chips() const { return parsed.chips; }
    void setSource (const Source& s);
    const Source& source() const { return src; }
    void setView (View v) { view = v; notify (onResults); }
    View currentView() const { return view; }
    std::int64_t resultCount() const { return total; }
    const search::Row* row (int index);
    int selectedIndex() const { return selected; }
    std::optional<std::int64_t> selectedId();
    void select (int index, bool audition);
    bool selectBySubstring (const std::string& nameFragment);
    void refresh (bool keepSelection = true);
    std::string resultSummary() const;

    // ---- sidebar ---------------------------------------------------------------------------------
    const std::vector<TreeItem>& tree();
    void toggleCollapsed (const TreeItem& item);
    void rebuildTree() { treeDirty = true; }

    // ---- details and edits -------------------------------------------------------------------
    Detail detail (std::int64_t id);
    std::filesystem::path absolutePath (std::int64_t id);
    const audio::OverviewPeaks* peaks (const std::vector<std::uint8_t>& audioHash);
    void setRating (std::int64_t id, int stars);
    void toggleFavourite (std::int64_t id);
    void setUserNumber (std::int64_t id, const std::string& key, std::optional<double> value);
    void setUserText (std::int64_t id, const std::string& key, std::optional<std::string> value);
    void setPrimaryCategory (std::int64_t id, std::int64_t taxonId);
    void setTags (std::int64_t id, const std::vector<std::string>& tags);
    void setNotes (std::int64_t id, const std::string& notes);
    std::vector<library::Term> categoryChoices() const;

    // ---- libraries and scanning --------------------------------------------------------------
    void addLibrary (const std::filesystem::path& folder);
    void rescan (bool full);
    void pauseAnalysis (bool pause);
    bool analysisPaused() const { return paused; }
    bool scanRunning() const { return scanner && scanner->running(); }
    std::string statusText() const;
    std::string healthText();
    void poll();     // ~30 Hz from the UI timer
    /** Measurements for the Phase 1 exit criteria (also written to the log). */
    std::string measurementsText() const;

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
    /** The evidence report (Markdown and JSON). It contains counts and timings only: no file names,
        folder names or paths. */
    std::string evidenceMarkdown();
    std::string evidenceJson();
    /** Where the report may be written: the Desktop, unless that is inside a registered library
        (sources are read-only), in which case the app data folder. */
    std::filesystem::path evidenceFolder();

    // ---- audition ------------------------------------------------------------------------------
    void auditionSelected();
    void togglePlay();
    void stop();
    void setLoop (bool l) { loop = l; engine.setLoop (l); notify (onTransport); }
    bool looping() const { return loop; }
    void setVolume (float v) { volume = v; engine.setVolume (v); }
    float getVolume() const { return volume; }
    bool playing() const { return engine.isPlaying(); }
    double positionSeconds() const;
    double lengthSeconds() const;
    juce::AudioDeviceManager* audioDevices() { return devices.get(); }
    double cpuPercent() const;

    // ---- MIDI activity (display only in Phase 1) ----------------------------------------------
    juce::String midiDeviceName() const;
    std::array<float, 8> midiActivity() const;
    bool noteHeld (int midi) const { return midi >= 0 && midi < 128 && notes[(size_t) midi].load() > 0; }

    // ---- preferences -------------------------------------------------------------------------
    bool c4IsMiddleC() const { return middleC4; }
    void setC4IsMiddleC (bool b) { middleC4 = b; notify (onData); }

    std::function<void()> onResults, onSelection, onData, onStatus, onTransport;

private:
    void notify (const std::function<void()>& f) { if (f) f(); }
    void runQuery();
    void loadPage (int page);
    void startWatching();

    Options opts;
    std::unique_ptr<db::Database> db, peaksDb;
    std::unique_ptr<library::Vocabulary> vocab;
    std::unique_ptr<search::Engine> engineSearch;
    juce::String text;
    search::ParsedQuery parsed;
    Source src;
    View view = View::grid;
    std::int64_t total = 0;
    std::map<int, std::vector<search::Row>> pages;
    int selected = -1;
    std::vector<TreeItem> treeItems;
    bool treeDirty = true;
    std::map<std::string, std::unique_ptr<audio::OverviewPeaks>> peakCache;

    std::unique_ptr<library::Scanner> scanner;
    bool paused = false, middleC4 = false;
    std::int64_t lastAnalysedSeen = 0;
    double lastRefresh = 0;
    std::unique_ptr<platform::FileWatcher> watcher;
    std::atomic<bool> filesChanged { false };

    engine::AuditionEngine engine;
    engine::ClipLoader loader;
    bool loop = false;
    float volume = 1.0f;
    std::unique_ptr<juce::AudioDeviceManager> devices;
    std::unique_ptr<juce::AudioIODeviceCallback> callback;
    std::vector<std::unique_ptr<juce::MidiInput>> midiInputs;
    std::unique_ptr<juce::MidiInputCallback> midiCallback;
    std::array<std::atomic<int>, 128> notes {};
    std::array<std::atomic<float>, 8> activity {};
    std::atomic<int> activityIndex { 0 };
    // Exit-criteria instrumentation: message-thread gaps while scanning, selection-to-play latency.
    double lastPoll = 0, maxStallDuringScanMs = 0;
    std::vector<double> stallsDuringScanMs, auditionLatencyMs;
    double auditionRequestedAt = 0;
    // Selection to the first rendered audio block (steady_clock ns), and query latencies.
    std::int64_t auditionRequestedNanos = 0;
    std::uint64_t clipsStartedSeen = 0;
    std::vector<double> auditionFirstBlockMs, queryMsIdle, queryMsDuringScan;
    std::vector<ScanRecord> scans;
    double scanStartCpu = 0;
    bool scanFull = false;
    PerformanceCheck perf, synth;
    std::thread perfThread;
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
    void recordFinishedScan();
};

} // namespace sv::gui
