#pragma once
// D-52/D-53 (Stream 1): storage faults for the migration tests, injected where SQLite meets the file system.
//
// FaultVfs is a pass-through SQLite VFS, registered as the default while one object of it lives, so every connection
// opened meanwhile goes through it. It counts the writes to the files whose names the test selects and, from the
// chosen write on, makes them fail the way the system reports a full disk (SQLITE_FULL), a failing device
// (SQLITE_IOERR_WRITE) or a read-only volume (SQLITE_READONLY). Nothing else is changed in what SQLite does.
// Test-only code: product code is not instrumented.
#include <sqlite3.h>
#include <atomic>
#include <cstring>
#include <functional>
#include <string>

namespace svtest {

class FaultVfs
{
public:
    /** `selects`: which files are counted and failed (by full name, as SQLite opens them: the database, its -wal,
        its -journal, a backup). `failFrom`: the first counted write that fails (1 = the first); 0 = none fail.
        Every later counted write fails too (a full disk stays full). */
    FaultVfs (std::function<bool (const std::string& name)> selects, long failFrom, int errorCode = SQLITE_FULL)
        : selected (std::move (selects)), failAt (failFrom), error (errorCode)
    {
        real = sqlite3_vfs_find (nullptr);
        vfs = *real;
        vfs.zName = "sv-fault";
        vfs.pAppData = this;
        vfs.szOsFile = (int) sizeof (ShimFile) + real->szOsFile;
        vfs.xOpen = xOpen;
        vfs.xDelete = [] (sqlite3_vfs* v, const char* n, int s) { auto* r = self (v)->real; return r->xDelete (r, n, s); };
        vfs.xAccess = [] (sqlite3_vfs* v, const char* n, int f, int* o) { auto* r = self (v)->real; return r->xAccess (r, n, f, o); };
        vfs.xFullPathname = [] (sqlite3_vfs* v, const char* n, int s, char* o) { auto* r = self (v)->real; return r->xFullPathname (r, n, s, o); };
        sqlite3_vfs_register (&vfs, 1);
    }
    ~FaultVfs()
    {
        sqlite3_vfs_unregister (&vfs);
        sqlite3_vfs_register (real, 1);
    }
    FaultVfs (const FaultVfs&) = delete;
    FaultVfs& operator= (const FaultVfs&) = delete;

    long writes() const { return counted.load(); }      // counted writes attempted so far
    long failed() const { return failures.load(); }     // of them, how many were failed

private:
    struct ShimFile
    {
        sqlite3_file base;          // first: SQLite sees this
        sqlite3_file* realFile;     // the real VFS's file, in the memory after this struct
        FaultVfs* owner;
        long long counts;           // non-zero: writes to this file are counted
    };
    static FaultVfs* self (sqlite3_vfs* v) { return static_cast<FaultVfs*> (v->pAppData); }
    static ShimFile* shim (sqlite3_file* f) { return reinterpret_cast<ShimFile*> (f); }
    static sqlite3_file* realOf (sqlite3_file* f) { return shim (f)->realFile; }
    static const sqlite3_io_methods* m (sqlite3_file* f) { return realOf (f)->pMethods; }

    static int xOpen (sqlite3_vfs* v, const char* name, sqlite3_file* f, int flags, int* outFlags)
    {
        auto* s = self (v);
        auto* sf = shim (f);
        sf->realFile = reinterpret_cast<sqlite3_file*> (reinterpret_cast<char*> (sf) + sizeof (ShimFile));
        sf->owner = s;
        sf->counts = name != nullptr && s->selected && s->selected (name) ? 1 : 0;
        sf->base.pMethods = nullptr;
        std::memset (sf->realFile, 0, (std::size_t) s->real->szOsFile);
        const int rc = s->real->xOpen (s->real, name, sf->realFile, flags, outFlags);
        if (sf->realFile->pMethods) sf->base.pMethods = &ioMethods();
        return rc;
    }
    static int xWrite (sqlite3_file* f, const void* data, int amount, sqlite3_int64 offset)
    {
        auto* sf = shim (f);
        if (sf->counts)
        {
            auto* s = sf->owner;
            const long n = ++s->counted;
            if (s->failAt > 0 && n >= s->failAt) { ++s->failures; return s->error; }
        }
        return m (f)->xWrite (realOf (f), data, amount, offset);
    }
    static const sqlite3_io_methods& ioMethods()
    {
        static const sqlite3_io_methods methods = []
        {
            sqlite3_io_methods io {};
            io.iVersion = 2;                     // through the shared-memory methods (WAL); no memory mapping
            io.xClose = [] (sqlite3_file* f) { return m (f)->xClose (realOf (f)); };
            io.xRead = [] (sqlite3_file* f, void* b, int n, sqlite3_int64 o) { return m (f)->xRead (realOf (f), b, n, o); };
            io.xWrite = xWrite;
            io.xTruncate = [] (sqlite3_file* f, sqlite3_int64 s) { return m (f)->xTruncate (realOf (f), s); };
            io.xSync = [] (sqlite3_file* f, int fl) { return m (f)->xSync (realOf (f), fl); };
            io.xFileSize = [] (sqlite3_file* f, sqlite3_int64* s) { return m (f)->xFileSize (realOf (f), s); };
            io.xLock = [] (sqlite3_file* f, int l) { return m (f)->xLock (realOf (f), l); };
            io.xUnlock = [] (sqlite3_file* f, int l) { return m (f)->xUnlock (realOf (f), l); };
            io.xCheckReservedLock = [] (sqlite3_file* f, int* o) { return m (f)->xCheckReservedLock (realOf (f), o); };
            io.xFileControl = [] (sqlite3_file* f, int op, void* a) { return m (f)->xFileControl (realOf (f), op, a); };
            io.xSectorSize = [] (sqlite3_file* f) { return m (f)->xSectorSize (realOf (f)); };
            io.xDeviceCharacteristics = [] (sqlite3_file* f) { return m (f)->xDeviceCharacteristics (realOf (f)); };
            io.xShmMap = [] (sqlite3_file* f, int p, int sz, int e, void volatile** pp) { return m (f)->xShmMap (realOf (f), p, sz, e, pp); };
            io.xShmLock = [] (sqlite3_file* f, int o, int n, int fl) { return m (f)->xShmLock (realOf (f), o, n, fl); };
            io.xShmBarrier = [] (sqlite3_file* f) { m (f)->xShmBarrier (realOf (f)); };
            io.xShmUnmap = [] (sqlite3_file* f, int d) { return m (f)->xShmUnmap (realOf (f), d); };
            return io;
        }();
        return methods;
    }

    std::function<bool (const std::string&)> selected;
    long failAt = 0;
    int error = SQLITE_FULL;
    std::atomic<long> counted { 0 }, failures { 0 };
    sqlite3_vfs* real = nullptr;
    sqlite3_vfs vfs {};
};

} // namespace svtest
