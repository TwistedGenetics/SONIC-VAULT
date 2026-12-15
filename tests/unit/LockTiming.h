#pragma once
// KI-66 / D-42: what an interface write waits for during a scan (SV-R26 test), measured, not assumed.
//
// LockTimingVfs is a pass-through SQLite VFS, registered as the default for the duration of one test, so
// every connection the test and the scanner open goes through it unchanged. It records, with the
// calling thread, the times SQLite itself takes and releases the WAL write lock and the checkpoint lock
// (slots 0 and 1 of the WAL-index locks; https://sqlite.org/walformat.html, "the WAL-index locks"),
// each failed attempt to take the write lock (each one is followed by one call of the connection's busy
// handler), and every xSync (fsync) and xSleep (SQLite's own back-off sleeps). Reads and writes are only
// timed per thread. Nothing is changed in what SQLite does; only clock reads and a short mutex are added.
//
// ProcessCpu reads the process's CPU time (all threads), so a long wall-clock interval can be told apart
// from a busy one. Test-only code: product code is not instrumented.
#include <sqlite3.h>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>
#if defined(_WIN32)
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <windows.h>
#else
  #include <sys/resource.h>
  #include <time.h>
#endif
#if defined(__APPLE__)
  #include <libproc.h>
  #include <mach/mach_time.h>
  #include <unistd.h>
#endif

namespace svtest {

/** CPU time of the whole process (user + system, every thread), in milliseconds. */
inline double processCpuMs()
{
#if defined(_WIN32)
    FILETIME created, exited, kernel, user;
    if (! GetProcessTimes (GetCurrentProcess(), &created, &exited, &kernel, &user)) return -1.0;
    auto ms = [] (const FILETIME& f) { return (double) ((((unsigned long long) f.dwHighDateTime) << 32) | f.dwLowDateTime) / 10'000.0; };
    return ms (kernel) + ms (user);
#else
    rusage u {};
    if (getrusage (RUSAGE_SELF, &u) != 0) return -1.0;
    auto ms = [] (const timeval& t) { return (double) t.tv_sec * 1000.0 + (double) t.tv_usec / 1000.0; };
    return ms (u.ru_utime) + ms (u.ru_stime);
#endif
}

/** CPU time of the calling thread, in milliseconds (-1 if the system cannot say). */
inline double threadCpuMs()
{
#if defined(_WIN32)
    FILETIME created, exited, kernel, user;
    if (! GetThreadTimes (GetCurrentThread(), &created, &exited, &kernel, &user)) return -1.0;
    auto ms = [] (const FILETIME& f) { return (double) ((((unsigned long long) f.dwHighDateTime) << 32) | f.dwLowDateTime) / 10'000.0; };
    return ms (kernel) + ms (user);
#else
    timespec t {};
    if (clock_gettime (CLOCK_THREAD_CPUTIME_ID, &t) != 0) return -1.0;
    return (double) t.tv_sec * 1000.0 + (double) t.tv_nsec / 1.0e6;
#endif
}

/** Linux only: how long the calling thread has been ready to run but waiting for a processor (the
    scheduler's run-queue delay, /proc/thread-self/schedstat), in milliseconds; -1 elsewhere. */
inline double threadRunWaitMs()
{
#if defined(__linux__)
    std::FILE* f = std::fopen ("/proc/thread-self/schedstat", "r");
    if (! f) return -1.0;
    unsigned long long onCpu = 0, waiting = 0;
    const int n = std::fscanf (f, "%llu %llu", &onCpu, &waiting);
    std::fclose (f);
    return n == 2 ? (double) waiting / 1.0e6 : -1.0;
#else
    return -1.0;
#endif
}

/** macOS only: how long the process's threads, added together, have been ready to run but not
    running (ri_runnable_time of proc_pid_rusage, the kernel's per-thread runnable timers summed over
    the task, in Mach absolute-time units), in milliseconds; -1 elsewhere. macOS gives no per-thread
    figure, so this is the process-wide counterpart of threadRunWaitMs. */
inline double processRunnableMs()
{
#if defined(__APPLE__)
    rusage_info_v4 ri {};
    if (proc_pid_rusage (getpid(), RUSAGE_INFO_V4, reinterpret_cast<rusage_info_t*> (&ri)) != 0) return -1.0;
    static const double msPerTick = []
    {
        mach_timebase_info_data_t tb {};
        if (mach_timebase_info (&tb) != 0 || tb.denom == 0) return -1.0;
        return (double) tb.numer / (double) tb.denom / 1.0e6;
    }();
    return msPerTick < 0 ? -1.0 : (double) ri.ri_runnable_time * msPerTick;
#else
    return -1.0;
#endif
}

/** Per-thread totals the shim adds to as it forwards calls (each thread sees only its own). */
struct ThreadIoTimes
{
    double readMs = 0, writeMs = 0, syncMs = 0, sleepMs = 0;
    int writeLockBusy = 0;                          // failed attempts to take the WAL write lock
    bool collectBusyTimes = false;                  // set by a thread that wants busyAt (the test's editor)
    std::vector<double> busyAt;                     // times of those failed attempts, while collecting
};
inline thread_local ThreadIoTimes threadIoTimes;

class LockTimingVfs
{
public:
    enum class Kind { writeLock, checkpoint, recovery, sync, sleep };   // recovery: of the WAL index, when a connection opens
    /** For a write-lock hold, also what the holding thread did meanwhile: its own CPU time and its time in
        SQLite's file calls (read, write, fsync). A long hold with little of either: the thread waited for
        something else, or was not run. */
    struct Event { Kind kind; int thread; double atMs, ms; double cpuMs = -1, fileMs = 0, syncMs = 0, sleepMs = 0, runWaitMs = -1; int database = 0;
                   double procRunnableMs = -1; };   // macOS: the process's threads runnable but not running meanwhile (all together)

    explicit LockTimingVfs (std::chrono::steady_clock::time_point origin_) : origin (origin_)
    {
        real = sqlite3_vfs_find (nullptr);
        std::memset (&vfs, 0, sizeof (vfs));
        vfs.iVersion = std::min (real->iVersion, 3);
        vfs.szOsFile = (int) sizeof (ShimFile) + real->szOsFile;
        vfs.mxPathname = real->mxPathname;
        vfs.zName = "sv_lock_timing";
        vfs.pAppData = this;
        vfs.xOpen = xOpen;
        vfs.xDelete = [] (sqlite3_vfs* v, const char* n, int d) { return self (v)->real->xDelete (self (v)->real, n, d); };
        vfs.xAccess = [] (sqlite3_vfs* v, const char* n, int f, int* o) { return self (v)->real->xAccess (self (v)->real, n, f, o); };
        vfs.xFullPathname = [] (sqlite3_vfs* v, const char* n, int s, char* o) { return self (v)->real->xFullPathname (self (v)->real, n, s, o); };
        vfs.xDlOpen = [] (sqlite3_vfs* v, const char* n) { return self (v)->real->xDlOpen (self (v)->real, n); };
        vfs.xDlError = [] (sqlite3_vfs* v, int n, char* o) { self (v)->real->xDlError (self (v)->real, n, o); };
        vfs.xDlSym = [] (sqlite3_vfs* v, void* h, const char* s) { return self (v)->real->xDlSym (self (v)->real, h, s); };
        vfs.xDlClose = [] (sqlite3_vfs* v, void* h) { self (v)->real->xDlClose (self (v)->real, h); };
        vfs.xRandomness = [] (sqlite3_vfs* v, int n, char* o) { return self (v)->real->xRandomness (self (v)->real, n, o); };
        vfs.xSleep = [] (sqlite3_vfs* v, int us)
        {
            auto* s = self (v);
            const double a = s->nowMs();
            const int r = s->real->xSleep (s->real, us);
            const double ms = s->nowMs() - a;
            threadIoTimes.sleepMs += ms;
            s->record ({ Kind::sleep, s->threadNumber(), a, ms });
            return r;
        };
        vfs.xCurrentTime = [] (sqlite3_vfs* v, double* o) { return self (v)->real->xCurrentTime (self (v)->real, o); };
        vfs.xGetLastError = [] (sqlite3_vfs* v, int n, char* o) { return self (v)->real->xGetLastError ? self (v)->real->xGetLastError (self (v)->real, n, o) : 0; };
        if (vfs.iVersion >= 2)
            vfs.xCurrentTimeInt64 = [] (sqlite3_vfs* v, sqlite3_int64* o) { return self (v)->real->xCurrentTimeInt64 (self (v)->real, o); };
        if (vfs.iVersion >= 3)
        {
            vfs.xSetSystemCall = [] (sqlite3_vfs* v, const char* n, sqlite3_syscall_ptr p) { return self (v)->real->xSetSystemCall (self (v)->real, n, p); };
            vfs.xGetSystemCall = [] (sqlite3_vfs* v, const char* n) { return self (v)->real->xGetSystemCall (self (v)->real, n); };
            vfs.xNextSystemCall = [] (sqlite3_vfs* v, const char* n) { return self (v)->real->xNextSystemCall (self (v)->real, n); };
        }
        sqlite3_vfs_register (&vfs, 1);
    }
    ~LockTimingVfs()
    {
        sqlite3_vfs_unregister (&vfs);
        sqlite3_vfs_register (real, 1);              // the previous default again
    }
    LockTimingVfs (const LockTimingVfs&) = delete;
    LockTimingVfs& operator= (const LockTimingVfs&) = delete;

    double nowMs() const { return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - origin).count(); }

    /** A small number for the calling thread, the same on every call from it (1, 2, ... in order of first use). */
    int threadNumber()
    {
        thread_local int number = 0;
        thread_local const LockTimingVfs* numberedBy = nullptr;
        if (numberedBy != this) { std::lock_guard<std::mutex> l (mutex); number = ++threads; numberedBy = this; }
        return number;
    }

    std::vector<Event> events() const { std::lock_guard<std::mutex> l (mutex); return log; }

    /** The database files seen, numbered from 1 in order of first opening (a WAL or journal file counts
        as its database); sleeps are not tied to a database (0). */
    std::vector<std::string> databases() const { std::lock_guard<std::mutex> l (mutex); return names; }

private:
    // WAL-index lock slots (walformat.html): 0 = WAL_WRITE_LOCK, 1 = WAL_CKPT_LOCK.
    static constexpr int writeSlot = 0, checkpointSlot = 1;

    struct ShimFile
    {
        sqlite3_file base;                          // first: SQLite sees this
        sqlite3_file* realFile;                     // the real VFS's file, in the memory after this struct
        LockTimingVfs* owner;
        double writeSince, checkpointSince;         // < 0: not held by this connection
        double cpuAtWrite, fileAtWrite, syncAtWrite, sleepAtWrite, runWaitAtWrite;   // the holder's totals when it took the write lock
        double processRunnableAtWrite;              // macOS: the process's runnable time then
        int writeThread, checkpointThread;
        int database, checkpointIsRecovery;         // sizeof is a multiple of 8: the real file after it is aligned
    };
    static_assert (sizeof (ShimFile) % 8 == 0);

    static LockTimingVfs* self (sqlite3_vfs* v) { return static_cast<LockTimingVfs*> (v->pAppData); }
    static ShimFile* shim (sqlite3_file* f) { return reinterpret_cast<ShimFile*> (f); }
    static sqlite3_file* realOf (sqlite3_file* f) { return shim (f)->realFile; }
    static const sqlite3_io_methods* m (sqlite3_file* f) { return realOf (f)->pMethods; }

    void record (Event e, int database = 0) { e.database = database; std::lock_guard<std::mutex> l (mutex); log.push_back (e); }

    int databaseNumber (std::string name)
    {
        for (const char* suffix : { "-wal", "-journal", "-shm" })
            if (name.size() > std::strlen (suffix) && name.compare (name.size() - std::strlen (suffix), std::string::npos, suffix) == 0)
                name.resize (name.size() - std::strlen (suffix));
        std::lock_guard<std::mutex> l (mutex);
        for (std::size_t i = 0; i < names.size(); ++i) if (names[i] == name) return (int) i + 1;
        names.push_back (name);
        return (int) names.size();
    }

    static int xOpen (sqlite3_vfs* v, const char* name, sqlite3_file* f, int flags, int* outFlags)
    {
        auto* s = self (v);
        auto* sf = shim (f);
        sf->realFile = reinterpret_cast<sqlite3_file*> (reinterpret_cast<char*> (sf) + sizeof (ShimFile));
        sf->owner = s;
        sf->writeSince = sf->checkpointSince = -1.0;
        sf->writeThread = sf->checkpointThread = 0;
        sf->cpuAtWrite = sf->fileAtWrite = sf->syncAtWrite = sf->sleepAtWrite = sf->runWaitAtWrite = sf->processRunnableAtWrite = 0;
        sf->base.pMethods = nullptr;
        sf->database = name ? s->databaseNumber (name) : 0;
        sf->checkpointIsRecovery = 0;
        std::memset (sf->realFile, 0, (size_t) s->real->szOsFile);
        const int rc = s->real->xOpen (s->real, name, sf->realFile, flags, outFlags);
        if (sf->realFile->pMethods) sf->base.pMethods = &ioMethods();
        return rc;
    }

    template <typename F> static int timed (sqlite3_file* f, double ThreadIoTimes::* total, F&& call)
    {
        auto* s = shim (f)->owner;
        const double a = s->nowMs();
        const int rc = call();
        threadIoTimes.*total += s->nowMs() - a;
        return rc;
    }

    static int xShmLock (sqlite3_file* f, int offset, int n, int flags)
    {
        auto* sf = shim (f);
        auto* s = sf->owner;
        const double a = s->nowMs();
        const int rc = m (f)->xShmLock (realOf (f), offset, n, flags);
        const double b = s->nowMs();
        const bool exclusive = (flags & SQLITE_SHM_EXCLUSIVE) != 0;
        auto covers = [&] (int slot) { return offset <= slot && slot < offset + n; };
        if (exclusive && (flags & SQLITE_SHM_LOCK))
        {
            if (covers (writeSlot))
            {
                if (rc == SQLITE_OK)
                {
                    sf->writeSince = b; sf->writeThread = s->threadNumber();
                    sf->cpuAtWrite = threadCpuMs();
                    sf->fileAtWrite = threadIoTimes.readMs + threadIoTimes.writeMs + threadIoTimes.syncMs;
                    sf->syncAtWrite = threadIoTimes.syncMs;
                    sf->sleepAtWrite = threadIoTimes.sleepMs;
                    sf->runWaitAtWrite = threadRunWaitMs();
                    sf->processRunnableAtWrite = processRunnableMs();
                }
                else if ((rc & 0xff) == SQLITE_BUSY)
                {
                    ++threadIoTimes.writeLockBusy;
                    if (threadIoTimes.collectBusyTimes) threadIoTimes.busyAt.push_back (a);
                }
            }
            // Slot 1 alone exclusively: a checkpoint (walCheckpoint, sqlite3WalCheckpoint). Slots 1 and 2
            // together: a recovery of the WAL index (walIndexRecover), when a connection opens; told apart
            // so a recovery is not counted as a checkpoint (D-42).
            if (covers (checkpointSlot) && rc == SQLITE_OK)
            { sf->checkpointSince = b; sf->checkpointThread = s->threadNumber(); sf->checkpointIsRecovery = n > 1 ? 1 : 0; }
        }
        else if (flags & SQLITE_SHM_UNLOCK)
        {
            if (covers (writeSlot) && sf->writeSince >= 0)
            {
                const double cpu = threadCpuMs(), runWait = threadRunWaitMs(), runnable = processRunnableMs();
                s->record ({ Kind::writeLock, sf->writeThread, sf->writeSince, b - sf->writeSince,
                             cpu >= 0 && sf->cpuAtWrite >= 0 ? cpu - sf->cpuAtWrite : -1.0,
                             threadIoTimes.readMs + threadIoTimes.writeMs + threadIoTimes.syncMs - sf->fileAtWrite,
                             threadIoTimes.syncMs - sf->syncAtWrite, threadIoTimes.sleepMs - sf->sleepAtWrite,
                             runWait >= 0 && sf->runWaitAtWrite >= 0 ? runWait - sf->runWaitAtWrite : -1.0, 0,
                             runnable >= 0 && sf->processRunnableAtWrite >= 0 ? runnable - sf->processRunnableAtWrite : -1.0 }, sf->database);
                sf->writeSince = -1.0;
            }
            if (covers (checkpointSlot) && sf->checkpointSince >= 0)
            {
                s->record ({ sf->checkpointIsRecovery ? Kind::recovery : Kind::checkpoint, sf->checkpointThread, sf->checkpointSince,
                             b - sf->checkpointSince }, sf->database);
                sf->checkpointSince = -1.0;
            }
        }
        return rc;
    }

    static const sqlite3_io_methods& ioMethods()
    {
        static const sqlite3_io_methods methods = []
        {
            sqlite3_io_methods x {};
            x.iVersion = 3;
            x.xClose = [] (sqlite3_file* f)
            {
                auto* sf = shim (f);
                if (sf->writeSince >= 0) sf->owner->record ({ Kind::writeLock, sf->writeThread, sf->writeSince, sf->owner->nowMs() - sf->writeSince }, sf->database);
                const int rc = m (f)->xClose (realOf (f));
                sf->base.pMethods = nullptr;
                return rc;
            };
            x.xRead = [] (sqlite3_file* f, void* p, int n, sqlite3_int64 o) { return timed (f, &ThreadIoTimes::readMs, [&] { return m (f)->xRead (realOf (f), p, n, o); }); };
            x.xWrite = [] (sqlite3_file* f, const void* p, int n, sqlite3_int64 o) { return timed (f, &ThreadIoTimes::writeMs, [&] { return m (f)->xWrite (realOf (f), p, n, o); }); };
            x.xTruncate = [] (sqlite3_file* f, sqlite3_int64 s) { return m (f)->xTruncate (realOf (f), s); };
            x.xSync = [] (sqlite3_file* f, int flags)
            {
                auto* s = shim (f)->owner;
                const double a = s->nowMs();
                const int rc = m (f)->xSync (realOf (f), flags);
                const double ms = s->nowMs() - a;
                threadIoTimes.syncMs += ms;
                s->record ({ Kind::sync, s->threadNumber(), a, ms }, shim (f)->database);
                return rc;
            };
            x.xFileSize = [] (sqlite3_file* f, sqlite3_int64* s) { return m (f)->xFileSize (realOf (f), s); };
            x.xLock = [] (sqlite3_file* f, int l) { return m (f)->xLock (realOf (f), l); };
            x.xUnlock = [] (sqlite3_file* f, int l) { return m (f)->xUnlock (realOf (f), l); };
            x.xCheckReservedLock = [] (sqlite3_file* f, int* o) { return m (f)->xCheckReservedLock (realOf (f), o); };
            x.xFileControl = [] (sqlite3_file* f, int op, void* a) { return m (f)->xFileControl (realOf (f), op, a); };
            x.xSectorSize = [] (sqlite3_file* f) { return m (f)->xSectorSize (realOf (f)); };
            x.xDeviceCharacteristics = [] (sqlite3_file* f) { return m (f)->xDeviceCharacteristics (realOf (f)); };
            x.xShmMap = [] (sqlite3_file* f, int i, int sz, int ext, void volatile** pp)
            { return m (f)->iVersion >= 2 ? m (f)->xShmMap (realOf (f), i, sz, ext, pp) : SQLITE_IOERR; };
            x.xShmLock = [] (sqlite3_file* f, int o, int n, int fl) { return m (f)->iVersion >= 2 ? xShmLock (f, o, n, fl) : SQLITE_IOERR; };
            x.xShmBarrier = [] (sqlite3_file* f) { if (m (f)->iVersion >= 2) m (f)->xShmBarrier (realOf (f)); };
            x.xShmUnmap = [] (sqlite3_file* f, int d) { return m (f)->iVersion >= 2 ? m (f)->xShmUnmap (realOf (f), d) : SQLITE_OK; };
            x.xFetch = [] (sqlite3_file* f, sqlite3_int64 o, int n, void** pp)
            {
                if (m (f)->iVersion >= 3) return m (f)->xFetch (realOf (f), o, n, pp);
                *pp = nullptr;
                return SQLITE_OK;
            };
            x.xUnfetch = [] (sqlite3_file* f, sqlite3_int64 o, void* p) { return m (f)->iVersion >= 3 ? m (f)->xUnfetch (realOf (f), o, p) : SQLITE_OK; };
            return x;
        }();
        return methods;
    }

    std::chrono::steady_clock::time_point origin;
    sqlite3_vfs* real = nullptr;
    sqlite3_vfs vfs {};
    mutable std::mutex mutex;
    std::vector<Event> log;
    std::vector<std::string> names;
    int threads = 0;
};

} // namespace svtest
