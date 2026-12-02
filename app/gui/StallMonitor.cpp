#include "StallMonitor.h"
#include <algorithm>
#if defined(_WIN32)
  #define NOMINMAX
  #include <windows.h>
#else
  #include <sys/resource.h>
  #include <time.h>
#endif

namespace sv::gui {

StallMonitor& StallMonitor::get()
{
    static StallMonitor m;
    return m;
}

double StallMonitor::nowMs()
{
    using namespace std::chrono;
    return duration<double, std::milli> (steady_clock::now().time_since_epoch()).count();
}

void StallMonitor::beginOp (const char* name, double atMs)
{
    if (foreign()) return;
    open.push_back ({ name, atMs, 0, (int) open.size() });
}

void StallMonitor::endOp (double atMs)
{
    if (foreign() || open.empty()) return;
    Op op = open.back();
    open.pop_back();
    op.endMs = atMs;
    const double ms = op.endMs - op.startMs;
    auto it = std::find_if (opTotals.begin(), opTotals.end(), [&] (const OpTotal& t) { return t.name == op.name; });
    if (it == opTotals.end()) { opTotals.push_back ({ op.name, 0, 0, 0 }); it = opTotals.end() - 1; }
    ++it->count; it->totalMs += ms; it->maxMs = std::max (it->maxMs, ms);
    if (recent.size() < 4096) recent.push_back (std::move (op));
}

double StallMonitor::threadCpuNow() const
{
    if (useTestCounters) return testCpu;
#if defined(_WIN32)
    FILETIME c, e, k, u;
    if (! GetThreadTimes (GetCurrentThread(), &c, &e, &k, &u)) return -1;
    auto ms = [] (const FILETIME& f) { return (double) ((ULONGLONG) f.dwHighDateTime << 32 | f.dwLowDateTime) / 10000.0; };
    return ms (k) + ms (u);
#else
    timespec ts {};
    if (clock_gettime (CLOCK_THREAD_CPUTIME_ID, &ts) != 0) return -1;
    return (double) ts.tv_sec * 1000.0 + (double) ts.tv_nsec / 1.0e6;
#endif
}

std::int64_t StallMonitor::majorFaultsNow() const
{
    if (useTestCounters) return testFaults;
#if defined(_WIN32)
    return -1;
#else
    rusage r {};
    if (getrusage (RUSAGE_SELF, &r) != 0) return -1;
    return (std::int64_t) r.ru_majflt;
#endif
}

void StallMonitor::noteEvent (const std::string& name, double atMs)
{
    if (foreign()) return;
    if (events.size() < 256) events.push_back ({ name, atMs });
}

void StallMonitor::noteState (const std::string& name, bool active, double atMs)
{
    if (foreign()) return;
    auto it = std::find_if (activeStates.begin(), activeStates.end(), [&] (const auto& p) { return p.first == name; });
    const bool was = it != activeStates.end();
    if (active && ! was) activeStates.push_back ({ name, atMs });
    if (! active && was) activeStates.erase (it);
    if ((active || was) && std::find (statesDuring.begin(), statesDuring.end(), name) == statesDuring.end()) statesDuring.push_back (name);
}

double StallMonitor::tick (double atMs, bool scanning, int workerLimit, int workers, bool inFront)
{
    if (owner == std::thread::id()) owner = std::this_thread::get_id();
    if (foreign()) return 0;
    if (started < 0) started = atMs;
    const double cpu = threadCpuNow();
    const std::int64_t faults = majorFaultsNow();
    double interval = 0;
    if (lastTick >= 0)
    {
        interval = atMs - lastTick;
        auto& v = scanning ? scanIntervals : idleIntervals;
        if (v.size() < 2'000'000) v.push_back (interval);
        auto& c = scanning ? scanCounts : idleCounts;
        ++c.ticks;
        if (interval > 50.0) ++c.over50;
        if (interval > 83.3) ++c.over83;
        c.maxMs = std::max (c.maxMs, interval);
        if (inFront)
        {
            c.frontMaxMs = std::max (c.frontMaxMs, interval);
            if (interval > 50.0) ++c.frontOver50;
            if (interval > 83.3) ++c.frontOver83;
        }
        else
        {
            ++c.backgroundTicks;
            if (interval > 83.3) ++c.backgroundOver83;
            c.backgroundMaxMs = std::max (c.backgroundMaxMs, interval);
        }
        if (interval >= recordFromMs)
        {
            Stall s;
            s.atSeconds = (atMs - started) / 1000.0;
            s.intervalMs = interval;
            s.scanning = scanning;
            s.inFront = inFront;
            s.workerLimit = workerLimit;
            s.workers = workers;
            // Operations that finished in this interval, plus any still open (the timer itself
            // runs inside none, but a nested event loop could).
            std::vector<Op> ops;
            for (auto& o : recent) if (o.endMs > lastTick) ops.push_back (o);
            for (auto& o : open) { Op still = o; still.endMs = atMs; ops.push_back (still); }
            for (auto& o : ops) if (o.depth == 0) s.attributedMs += std::min (o.endMs, atMs) - std::max (o.startMs, lastTick);
            std::sort (ops.begin(), ops.end(), [] (const Op& a, const Op& b) { return a.endMs - a.startMs > b.endMs - b.startMs; });
            if (ops.size() > 6) ops.resize (6);
            s.ops = std::move (ops);
            if (cpu >= 0 && lastCpu >= 0) s.threadCpuMs = cpu - lastCpu;
            if (faults >= 0 && lastFaults >= 0) s.majorFaults = faults - lastFaults;
            for (auto& e : events) s.events.push_back (e.name);
            for (auto& st : activeStates)
                if (std::find (statesDuring.begin(), statesDuring.end(), st.first) == statesDuring.end()) statesDuring.push_back (st.first);
            for (auto& st : statesDuring) s.events.push_back (st + " (during)");
            if (lastInput >= 0) s.sinceInputMs = atMs - lastInput;
            if (stallList.size() < 2000) stallList.push_back (std::move (s));
            else ++dropped;
        }
    }
    lastTick = atMs;
    lastCpu = cpu;
    lastFaults = faults;
    recent.clear();
    events.clear();
    statesDuring.clear();
    for (auto& st : activeStates) statesDuring.push_back (st.first);   // still active: counts for the next interval too
    return interval;
}

std::vector<StallMonitor::OpTotal> StallMonitor::totals() const
{
    auto t = opTotals;
    std::sort (t.begin(), t.end(), [] (const OpTotal& a, const OpTotal& b) { return a.maxMs > b.maxMs; });
    return t;
}

void StallMonitor::reset() { *this = StallMonitor(); }

} // namespace sv::gui
