#pragma once
// Message-thread stall attribution (SV-R26). Every interval of the interface timer is kept, none
// filtered or reset. Operations on the message thread are timed in scopes; when an interval is long,
// it is stored with the operations that ran inside it, so a slow tick can be tied to a cause.
// Message thread only (no locking). JUCE-free so the arithmetic is unit-tested.
#include <chrono>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

namespace sv::gui {

class StallMonitor
{
public:
    struct Op { std::string name; double startMs = 0, endMs = 0; int depth = 0; };
    struct Stall
    {
        double atSeconds = 0;          // since the monitor started
        double intervalMs = 0;
        bool scanning = false;
        bool inFront = true;           // the app was active with a visible window (not napped by macOS)
        int workerLimit = 0, workers = 0;
        std::vector<Op> ops;           // operations inside the interval, longest first (at most 6)
        double attributedMs = 0;       // time inside top-level operations
        // SV-R35: what the message thread and the system did during the interval.
        double threadCpuMs = -1;       // CPU time the message thread used in the interval (-1: not measured).
                                       // Near the interval: the thread was busy (timed or not); near 0: it
                                       // was waiting or not scheduled.
        std::int64_t majorFaults = -1; // pages the process had to read from disk during the interval (-1: not measured)
        std::vector<std::string> events;   // system events in the interval, and states active during it
        double sinceInputMs = -1;      // time from the last mouse or key input to the end of the interval (-1: none)
    };

    static StallMonitor& get();
    static double nowMs();

    /** Long interval threshold: the agreed criterion counts intervals over 83 ms (a 50 ms stall at
        a 33 ms timer); stalls from 60 ms are kept so near misses are visible too. */
    static constexpr double recordFromMs = 60.0;

    /** Called at the start of each timer callback. Returns the interval since the previous tick
        (0 for the first) and stores it, with its attribution when long. */
    double tick (double atMs, bool scanning, int workerLimit = 0, int workers = 0, bool inFront = true);
    void beginOp (const char* name, double atMs);
    void endOp (double atMs);
    /** SV-R35: a system event on the message thread (application activated, system woke, ...). */
    void noteEvent (const std::string& name, double atMs);
    /** SV-R35: a state that lasts (menu tracking, live resize, modal window): recorded on any long
        interval it overlaps. */
    void noteState (const std::string& name, bool active, double atMs);
    /** SV-R35: the time of the latest mouse or key input. */
    void noteInput (double atMs) { lastInput = atMs; }
    /** Test hook: replaces the message thread CPU and fault counters (both cumulative). */
    void setCountersForTests (double threadCpuMs, std::int64_t majorFaults) { testCpu = threadCpuMs; testFaults = majorFaults; useTestCounters = true; }

    /** Every interval, kept for percentiles (up to 2 million per mode; the counts below are exact
        even beyond that). */
    const std::vector<double>& intervals (bool scanning) const { return scanning ? scanIntervals : idleIntervals; }
    /** Exact counts. The background figures are the subset of intervals that ended while the app
        was not in front with a visible window, when macOS may throttle its timers; they are part of
        the totals, not removed from them. */
    struct Counts { std::int64_t ticks = 0, over50 = 0, over83 = 0; double maxMs = 0;
                    std::int64_t backgroundTicks = 0, backgroundOver83 = 0; double backgroundMaxMs = 0;
                    double frontMaxMs = 0; std::int64_t frontOver50 = 0, frontOver83 = 0; };
    const Counts& counts (bool scanning) const { return scanning ? scanCounts : idleCounts; }
    const std::vector<Stall>& stalls() const { return stallList; }
    std::int64_t droppedStalls() const { return dropped; }
    /** Total time and count of each operation name over the session (for the report). */
    struct OpTotal { std::string name; std::int64_t count = 0; double totalMs = 0, maxMs = 0; };
    std::vector<OpTotal> totals() const;
    void reset();                      // tests only

private:
    double started = -1, lastTick = -1;
    std::thread::id owner;             // the message thread (set by the first tick); other threads are ignored
    bool foreign() const { return owner != std::thread::id() && owner != std::this_thread::get_id(); }
    std::vector<Op> open, recent;      // open scopes; finished ops since the last tick
    std::vector<double> scanIntervals, idleIntervals;
    Counts scanCounts, idleCounts;
    std::vector<Stall> stallList;
    std::vector<OpTotal> opTotals;
    std::int64_t dropped = 0;
    struct Event { std::string name; double atMs; };
    std::vector<Event> events;         // since the last tick
    std::vector<std::pair<std::string, double>> activeStates;   // name, since
    std::vector<std::string> statesDuring;                      // states active at some point since the last tick
    double lastInput = -1, lastCpu = -1;
    std::int64_t lastFaults = -1;
    bool useTestCounters = false;
    double testCpu = 0;
    std::int64_t testFaults = 0;
    double threadCpuNow() const;
    std::int64_t majorFaultsNow() const;
};

/** Times one message-thread operation for StallMonitor. */
struct StallScope
{
    explicit StallScope (const char* name) { StallMonitor::get().beginOp (name, StallMonitor::nowMs()); }
    ~StallScope() { StallMonitor::get().endOp (StallMonitor::nowMs()); }
    StallScope (const StallScope&) = delete;
    StallScope& operator= (const StallScope&) = delete;
};

} // namespace sv::gui
