// Rendered-audio cache, contract C6 (architecture §4.2): LRU budget, per-owner pins, the kept area (D-10),
// crash-safe index (restart, torn journal, orphans, staging leftovers), concurrency, and the guarantee
// that sources and exports are never touched.
#include "ExportTestSupport.h"
#include "SourceGuard.h"
#include "sv/export/RenderCache.h"

#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <atomic>
#include <mutex>
#include <functional>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <future>
#include <random>
#include <stdexcept>
#include <thread>

using namespace svtest::exp;

namespace {

RenderKey keyN (int n) { return { sv::contracts::hashText (std::string (32, 'a')), sv::sha256Hex ("recipe " + std::to_string (n)), "settings-44k1-24", "renderer/0-test" }; }

/** Deterministic content per key (synthetic): the same key always renders the same bytes. */
std::string contentFor (const RenderKey& k, std::size_t bytes)
{
    std::string s;
    const std::string seed = sv::contracts::renderKeyDigest (k);
    while (s.size() < bytes) s += seed;
    s.resize (bytes);
    return s;
}

/** A C6 render function: writes the key's content into the staging directory, as C4 names its output. */
RenderCache::RenderInto writer (const RenderKey& k, std::size_t bytes, std::atomic<int>* calls = nullptr, int sleepMs = 0)
{
    return [=] (const fs::path& dir) -> Result<RenderResult>
    {
        if (calls) ++*calls;
        if (sleepMs) std::this_thread::sleep_for (std::chrono::milliseconds (sleepMs));
        const auto content = contentFor (k, bytes);
        RenderResult r;
        r.key = k;
        r.file = dir / (sv::contracts::renderKeyDigest (k) + ".wav");
        std::ofstream out (r.file, std::ios::binary);
        out << content;
        out.close();
        if (! out) return sv::Error { "io_error", "test render function could not write " + sv::pathToUtf8 (r.file) };
        r.outputSha256 = sv::sha256Hex (content);
        return r;
    };
}

struct Dirs
{
    svtest::TempDir tmp;
    fs::path cache, kept, index, sources, exports;
    std::map<std::string, std::string> sourcesBefore, exportsBefore;
    std::optional<SourceGuard> guard;   // rule 1: hashed again when the fixture goes
    Dirs()
    {
        cache = tmp.path / "Caches";
        kept = tmp.path / "Rendered";
        index = tmp.path / "AppData";
        sources = tmp.path / "Library";
        exports = tmp.path / "Exports";
        svtest::writeWav (sources / "kick.wav", svtest::sine (55, 0.8, 0.1, 44100), 44100, 1);
        svtest::writeWav (exports / "Pack" / "kick.wav", svtest::sine (55, 0.8, 0.1, 44100), 44100, 1);
        sourcesBefore = snapshot (sources);
        guard.emplace (sources);
        exportsBefore = snapshot (exports);
    }
    RenderCacheConfig config (std::uint64_t budget = 1 << 20) const
    {
        RenderCacheConfig c;
        c.cacheRoot = cache;
        c.keptRoot = kept;
        c.indexDir = index;
        c.budgetBytes = budget;
        c.libraryRoots = { sources };
        return c;
    }
    std::unique_ptr<RenderCache> open (RenderCacheConfig c, OpenReport* rep = nullptr) const
    {
        auto r = RenderCache::open (std::move (c), rep);
        INFO ((r.ok() ? std::string() : r.error().message));
        REQUIRE (r.ok());
        return std::move (*r);
    }
    void checkUntouched() const
    {
        CHECK (snapshot (sources) == sourcesBefore);
        CHECK (snapshot (exports) == exportsBefore);
    }
};

/** The first failure seen by any thread, for INFO after the threads join. */
struct FirstFailure
{
    std::mutex m;
    std::string text;
    void note (const std::string& t) { std::lock_guard lk (m); if (text.empty()) text = t; }
};

const PinOwner job1 { PinOwner::Kind::exportJob, "job-1" };
const PinOwner job2 { PinOwner::Kind::exportJob, "job-2" };
const PinOwner pack { PinOwner::Kind::packProject, "42" };

} // namespace

TEST_CASE ("render cache: renders once, then reuses; pins per owner", "[export][cache]")
{
    Dirs d;
    auto rc = d.open (d.config());
    std::atomic<int> calls { 0 };
    const auto k = keyN (1);
    auto a = rc->acquire (k, CacheArea::cache, job1, writer (k, 1000, &calls));
    INFO (resultText (a));
    REQUIRE (a.ok());
    CHECK (calls == 1);
    CHECK (a->id == sv::contracts::renderKeyDigest (k));
    CHECK (a->bytes == 1000);
    CHECK (readBytes (a->file) == contentFor (k, 1000));
    CHECK (a->outputSha256 == sv::sha256Hex (contentFor (k, 1000)));
    CHECK (sv::pathToUtf8 (a->file.filename()) == a->id + ".wav");                  // C6: the digest is the file stem
    CHECK (sv::pathToUtf8 (a->file.parent_path().filename()) == a->id.substr (0, 2));
    auto b = rc->acquire (k, CacheArea::cache, job2, writer (k, 1000, &calls));
    REQUIRE (b.ok());
    CHECK (calls == 1);
    CHECK (b->pins.size() == 2);
    CHECK (rc->stats().pinnedEntries == 1);
    CHECK_OK (rc->release (k, job1));
    const auto again = rc->release (k, job1);                                      // C6: no such pin
    REQUIRE_FALSE (again.ok());
    CHECK (again.error().code == errc::notFound);
    CHECK (rc->releaseOwner (job2) == 1);
    CHECK (rc->stats().pinnedEntries == 0);
    CHECK (rc->find (k).has_value());
    CHECK_FALSE (rc->find (keyN (2)).has_value());
    // A different key (e.g. other render settings) is another entry: a stale render is never reused.
    auto other = keyN (1);
    other.settingsHash = "settings-48k-16";
    CHECK (sv::contracts::renderKeyDigest (other) != sv::contracts::renderKeyDigest (k));
    d.checkUntouched();
}

TEST_CASE ("render cache: paths it asks a renderer to write fit Windows' MAX_PATH budget", "[export][cache][paths]")
{
    // Windows without long-path support (a test executable has no longPathAware manifest) refuses paths of
    // 260 characters or more. On the hosted runner the cache folder alone is about 91 characters
    // (C:\Users\runneradmin\AppData\Local\Temp\sv-test-<uuid>\Caches), and C4 names the output
    // <64-hex digest>.<format>, so everything the store adds below its folder must stay within 120
    // characters. Linux has no such limit, so the length is checked here directly.
    Dirs d;
    auto rc = d.open (d.config());
    const auto k = keyN (1);
    std::size_t deepest = 0;
    const auto root = fs::weakly_canonical (d.cache);
    auto measuring = [&] (const fs::path& dir) -> Result<RenderResult>
    {
        auto r = writer (k, 100) (dir);
        if (r.ok()) deepest = std::max (deepest, sv::pathToUtf8 (fs::weakly_canonical (r->file).lexically_relative (root)).size());
        return r;
    };
    REQUIRE_OK (rc->acquire (k, CacheArea::cache, job1, measuring));
    INFO ("deepest path below the cache folder: " << deepest << " characters");
    CHECK (deepest > 0);
    CHECK (deepest <= 120);
    const auto e = rc->find (k);
    REQUIRE (e.has_value());
    CHECK (sv::pathToUtf8 (fs::weakly_canonical (e->file).lexically_relative (root)).size() <= 120);
}

TEST_CASE ("render cache: failed renders leave nothing behind", "[export][cache]")
{
    Dirs d;
    auto rc = d.open (d.config());
    const auto k = keyN (1);
    // The render function's own error is returned unchanged (C6).
    auto failing = rc->acquire (k, CacheArea::cache, job1, [] (const fs::path&) -> Result<RenderResult> { return fail ("source_changed", "synthetic failure"); });
    CHECK (failing.error().code == "source_changed");
    // C6: a result whose file is missing, outside the staging directory, of another key or another hash
    // is refused as render_mismatch, and nothing is stored.
    auto withResult = [&] (std::function<void (RenderResult&, const fs::path&)> change)
    {
        return rc->acquire (k, CacheArea::cache, job1, [&] (const fs::path& dir) -> Result<RenderResult>
        {
            RenderResult r;
            r.key = k;
            r.file = dir / (sv::contracts::renderKeyDigest (k) + ".wav");
            std::ofstream (r.file, std::ios::binary) << "render";
            r.outputSha256 = sv::sha256Hex ("render");
            change (r, dir);
            return r;
        });
    };
    CHECK (withResult ([] (RenderResult& r, const fs::path&) { fs::remove (r.file); }).error().code == errc::renderMismatch);
    CHECK (withResult ([] (RenderResult& r, const fs::path&) { r.key.rendererVersion = "other"; }).error().code == errc::renderMismatch);
    CHECK (withResult ([] (RenderResult& r, const fs::path&) { r.outputSha256 = sv::sha256Hex ("other"); }).error().code == errc::renderMismatch);
    const auto outside = d.tmp.path / "outside.wav";
    std::ofstream (outside) << "render";
    CHECK (withResult ([&] (RenderResult& r, const fs::path&) { r.file = outside; }).error().code == errc::renderMismatch);
    CHECK (fs::exists (outside));                                                  // not ours: left alone
    auto none = rc->acquire (k, CacheArea::cache, job1, nullptr);
    CHECK (none.error().code == errc::renderUnavailable);
    CHECK (rc->stats().cacheEntries == 0);
    CHECK (listNames (d.cache / "Renders" / ".staging").empty());
}

TEST_CASE ("render cache: a render function that throws is an error and does not leave the key in flight", "[export][cache]")
{
    Dirs d;
    auto rc = d.open (d.config());
    const auto k = keyN (1);
    auto throwing = [&] (const fs::path& dir) -> Result<RenderResult>
    {
        std::ofstream (dir / "half.part", std::ios::binary) << "half a render";
        throw std::runtime_error ("synthetic render exception");
    };
    auto first = rc->acquire (k, CacheArea::cache, job1, throwing);
    REQUIRE_FALSE (first.ok());
    CHECK (first.error().code == errc::renderFailed);
    CHECK (first.error().message.find ("synthetic render exception") != std::string::npos);
    CHECK (listNames (d.cache / "Renders" / ".staging").empty());   // its staging directory is gone
    // Before the fix the key stayed in flight and this call waited for ever. It runs on another thread;
    // if it has not returned in 20 seconds the executable stops with this message instead of hanging
    // (the waiting thread cannot be cancelled, so the test cannot end normally).
    auto second = std::async (std::launch::async, [&] { return rc->acquire (k, CacheArea::cache, job1, writer (k, 100)); });
    if (second.wait_for (std::chrono::seconds (20)) != std::future_status::ready)
    {
        std::fputs ("render cache: the key stayed in flight after a render function threw (acquire waits for ever)\n", stderr);
        std::abort();
    }
    const auto again = second.get();
    REQUIRE_OK (again);
    CHECK (rc->stats().cacheEntries == 1);
    d.checkUntouched();
}

TEST_CASE ("render cache: least recently used eviction within the budget; pins protect", "[export][cache]")
{
    Dirs d;
    auto rc = d.open (d.config (3000));   // room for three 1,000-byte renders
    for (int i = 1; i <= 3; ++i)
    {
        REQUIRE_OK (rc->acquire (keyN (i), CacheArea::cache, job1, writer (keyN (i), 1000)));
        REQUIRE_OK (rc->release (keyN (i), job1));
    }
    CHECK (rc->stats().cacheBytes == 3000);
    REQUIRE (rc->find (keyN (1)).has_value());   // 1 is now more recent than 2 and 3
    REQUIRE_OK (rc->acquire (keyN (4), CacheArea::cache, job1, writer (keyN (4), 1000)));
    REQUIRE_OK (rc->release (keyN (4), job1));
    CHECK_FALSE (rc->find (keyN (2)).has_value());   // the least recently used went first
    CHECK (rc->find (keyN (1)).has_value());
    CHECK (rc->stats().cacheBytes == 3000);

    // Pinned entries are never evicted, even when they are the oldest; the report says why it is over.
    REQUIRE_OK (rc->acquire (keyN (3), CacheArea::cache, pack, writer (keyN (3), 1000)));
    REQUIRE_OK (rc->acquire (keyN (1), CacheArea::cache, pack, writer (keyN (1), 1000)));
    REQUIRE_OK (rc->acquire (keyN (5), CacheArea::cache, job2, writer (keyN (5), 1000)));   // 4 (unpinned) goes
    CHECK_FALSE (rc->find (keyN (4)).has_value());
    REQUIRE_OK (rc->acquire (keyN (6), CacheArea::cache, job2, writer (keyN (6), 1000)));
    const auto r = rc->enforceBudget();
    CHECK (r.overBudget);
    CHECK (r.pinnedBytes == 4000);
    CHECK (rc->find (keyN (3)).has_value());
    CHECK (rc->find (keyN (6)).has_value());
    rc->releaseOwner (job2);
    const auto after = rc->enforceBudget();
    CHECK_FALSE (after.overBudget);
    CHECK (after.evicted == 1);
    d.checkUntouched();
}

TEST_CASE ("render cache: the kept area (D-10) is never evicted and is cleaned only from a confirmed list", "[export][cache][kept]")
{
    Dirs d;
    auto rc = d.open (d.config (1500));
    std::atomic<int> calls { 0 };
    const auto k = keyN (1);
    REQUIRE_OK (rc->acquire (k, CacheArea::cache, job1, writer (k, 1000, &calls)));
    // Drag-out of the same render: copied from the cache, not rendered again.
    auto kept = rc->acquire (k, CacheArea::kept, job1, writer (k, 1000, &calls));
    INFO (resultText (kept));
    REQUIRE (kept.ok());
    CHECK (calls == 1);
    CHECK (kept->area == CacheArea::kept);
    CHECK (kept->file.parent_path() == fs::weakly_canonical (d.kept));
    CHECK (sv::pathToUtf8 (kept->file.filename()) == kept->id + ".wav");   // C6: digest names (B-04: content-addressed)
    CHECK (readBytes (kept->file) == contentFor (k, 1000));
    rc->releaseOwner (job1);

    for (int i = 2; i <= 6; ++i)
        REQUIRE_OK (rc->acquire (keyN (i), CacheArea::kept, pack, writer (keyN (i), 1000)));
    CHECK (rc->stats().keptEntries == 6);
    rc->releaseOwner (pack);
    rc->clearCacheArea();
    rc->enforceBudget();
    CHECK (rc->stats().keptEntries == 6);
    CHECK (rc->stats().cacheEntries == 0);
    CHECK (listNames (d.kept).size() == 6);

    auto plan = rc->planKeptCleanup ({ kept->id, sv::contracts::renderKeyDigest (keyN (2)), "not-an-id" });
    CHECK (plan.items.size() == 2);
    CHECK (plan.bytes == 2000);
    // A file that changed after the user saw the list is not removed.
    std::ofstream (rc->find (keyN (2))->file, std::ios::app) << "edited";
    auto removed = rc->removeKept (plan);
    INFO (resultText (removed));
    REQUIRE (removed.ok());
    CHECK (*removed == 1);
    CHECK_FALSE (fs::exists (kept->file));
    CHECK (listNames (d.kept).size() == 5);
    d.checkUntouched();
}

TEST_CASE ("render cache: clearing never touches sources, exports or link targets", "[export][cache][safety]")
{
    Dirs d;
    {
        auto rc = d.open (d.config());
        for (int i = 1; i <= 3; ++i) REQUIRE_OK (rc->acquire (keyN (i), CacheArea::cache, job1, writer (keyN (i), 500)));
        rc->releaseOwner (job1);
    }
    const auto renders = d.cache / "Renders";
#ifndef _WIN32
    // Links planted inside the cache folder point at the library and at an export, with names the cache
    // uses itself: the cache may skip or remove a link, never touch what it points at.
    std::vector<std::string> free;
    for (const char* hex : { "0a", "1b", "2c", "3d", "4e", "5f", "6a", "7b" })
        if (! fs::exists (renders / hex)) free.push_back (hex);
    REQUIRE (free.size() >= 2);
    fs::create_directory_symlink (d.sources, renders / free[0]);
    fs::create_directories (renders / free[1]);
    fs::create_symlink (d.exports / "Pack" / "kick.wav", renders / free[1] / (std::string (64, '0') + ".wav"));
#endif
    fs::create_directories (renders / "ef");
    std::ofstream (renders / "ef" / "notes.txt") << "not ours";
    OpenReport rep;
    auto rc = d.open (d.config(), &rep);
    CHECK (rep.ignored.size() >= 1);
    rc->clearCacheArea();
    CHECK (rc->stats().cacheEntries == 0);
    CHECK (fs::exists (renders / "ef" / "notes.txt"));
    d.checkUntouched();
}

TEST_CASE ("render cache: the index survives restarts and crashes", "[export][cache][crash]")
{
    Dirs d;
    auto cfg = d.config();
    cfg.compactOnClose = false;   // closing without compaction is what a crash leaves behind
    std::string idA, idB;
    {
        auto rc = d.open (cfg);
        auto a = rc->acquire (keyN (1), CacheArea::cache, pack, writer (keyN (1), 700));
        auto b = rc->acquire (keyN (2), CacheArea::cache, job1, writer (keyN (2), 800));
        auto k = rc->acquire (keyN (3), CacheArea::kept, job1, writer (keyN (3), 900));
        INFO ("a: " << resultText (a) << "; b: " << resultText (b) << "; k: " << resultText (k));
        REQUIRE ((a.ok() && b.ok() && k.ok()));
        idA = a->id;
        idB = b->id;
    }
    SECTION ("journal replay restores entries; stale export-job pins are dropped")
    {
        OpenReport rep;
        auto rc = d.open (cfg, &rep);
        CHECK (rep.journalOpsReplayed >= 6);
        CHECK_FALSE (rep.journalDamaged);
        CHECK (rep.staleJobPinsDropped == 2);
        const auto s = rc->stats();
        CHECK (s.cacheEntries == 2);
        CHECK (s.keptEntries == 1);
        CHECK (s.pinnedEntries == 1);   // the pack project's pin survives
        const auto pins = rc->find (keyN (1))->pins;
        CHECK (std::find (pins.begin(), pins.end(), pack) != pins.end());
    }
    SECTION ("a torn last journal line is ignored")
    {
        std::ofstream (d.index / "render-cache.journal", std::ios::app | std::ios::binary) << "1234abcd {\"seq\":99,\"op\":\"dr";
        OpenReport rep;
        auto rc = d.open (cfg, &rep);
        CHECK (rep.journalDamaged);
        CHECK (rc->stats().cacheEntries == 2);
    }
    SECTION ("a corrupt journal line stops the replay; the index stays consistent with the disk")
    {
        auto text = readBytes (d.index / "render-cache.journal");
        const auto pos = text.find ("\"op\":\"put\"", text.find ('\n'));   // the second put
        REQUIRE (pos != std::string::npos);
        text[pos + 7] = 'x';
        std::ofstream (d.index / "render-cache.journal", std::ios::binary | std::ios::trunc) << text;
        OpenReport rep;
        auto rc = d.open (cfg, &rep);
        CHECK (rep.journalDamaged);
        CHECK (rep.orphanFilesRemoved + rep.unindexedKeptFiles.size() >= 1);   // files of the lost operations
        for (int i = 1; i <= 3; ++i)
            if (auto e = rc->find (keyN (i))) CHECK (fs::exists (e->file));
        CHECK (fs::exists (d.kept));
    }
    SECTION ("orphans from a crash after a file was moved into place are removed; foreign files are left")
    {
        const std::string orphan = std::string (64, 'b');
        fs::create_directories (d.cache / "Renders" / "bb");
        std::ofstream (d.cache / "Renders" / "bb" / (orphan + ".wav")) << "orphan";
        std::ofstream (d.cache / "Renders" / "bb" / "README") << "foreign";
        std::ofstream (d.cache / "Renders" / ".staging" / "x.part") << "half a render";
        fs::create_directories (d.cache / "Renders" / ".staging" / "abc-interrupted");          // a request's staging directory
        std::ofstream (d.cache / "Renders" / ".staging" / "abc-interrupted" / "half.wav") << "half a render";
        std::ofstream (d.kept / "My own file.wav") << "user's";
        OpenReport rep;
        auto rc = d.open (cfg, &rep);
        CHECK (rep.orphanFilesRemoved == 1);
        CHECK (rep.stagingFilesRemoved == 2);
        CHECK_FALSE (fs::exists (d.cache / "Renders" / ".staging" / "abc-interrupted"));
        CHECK_FALSE (fs::exists (d.cache / "Renders" / "bb" / (orphan + ".wav")));
        CHECK (fs::exists (d.cache / "Renders" / "bb" / "README"));
        REQUIRE (rep.unindexedKeptFiles.size() == 1);
        CHECK (fs::exists (d.kept / "My own file.wav"));   // reported, never deleted
    }
    SECTION ("an entry whose file disappeared is dropped")
    {
        fs::remove (d.cache / "Renders" / idB.substr (0, 2) / (idB + ".wav"));
        OpenReport rep;
        auto rc = d.open (cfg, &rep);
        CHECK (rep.missingFilesDropped == 1);
        CHECK_FALSE (rc->find (keyN (2)).has_value());
        CHECK (rc->find (keyN (1)).has_value());
    }
    SECTION ("a journal left over after compaction is not applied twice")
    {
        const auto before = readBytes (d.index / "render-cache.journal");
        {
            auto rc = d.open (cfg);   // open compacts: the snapshot now holds every operation
        }
        std::ofstream (d.index / "render-cache.journal", std::ios::binary | std::ios::trunc) << before;   // crash before truncation
        OpenReport rep;
        auto rc = d.open (cfg, &rep);
        CHECK (rep.journalOpsReplayed == 0);
        CHECK (rc->stats().cacheEntries == 2);
    }
    d.checkUntouched();
}

TEST_CASE ("render cache: what each render is for (its subject) is journaled, kept across restarts, and listed", "[export][cache][subject]")
{
    Dirs d;
    auto cfg = d.config();
    cfg.compactOnClose = false;   // the first reopen replays the journal
    const ItemRef virt { ItemRef::Kind::virtualSample, 11 }, original { ItemRef::Kind::sample, 7 };
    {
        auto rc = d.open (cfg);
        REQUIRE (rc->acquire (keyN (1), CacheArea::cache, pack, writer (keyN (1), 300)).ok());
        REQUIRE (rc->acquire (keyN (2), CacheArea::kept, pack, writer (keyN (2), 300)).ok());
        REQUIRE (rc->acquire (keyN (3), CacheArea::cache, job1, writer (keyN (3), 300)).ok());
        CHECK (rc->setSubject (keyN (1), virt).ok());
        CHECK (rc->setSubject (keyN (1), original).ok());                 // the first subject recorded is kept
        CHECK (rc->setSubject (keyN (2), original).ok());
        CHECK (rc->setSubject (keyN (9), original).error().code == errc::notFound);
        CHECK (rc->setSubject (keyN (3), ItemRef { ItemRef::Kind::sample, 0 }).error().code == errc::invalidArgument);
    }
    auto check = [&] (RenderCache& rc)
    {
        const auto all = rc.indexed();
        REQUIRE (all.size() == 3);
        for (const auto& e : all)
        {
            INFO (e.entry.id);
            CHECK_FALSE (e.createdAt.empty());
            CHECK_FALSE (e.lastUsedAt.empty());
            if (e.entry.id == sv::contracts::renderKeyDigest (keyN (1))) CHECK (e.subject == virt);
            else if (e.entry.id == sv::contracts::renderKeyDigest (keyN (2))) { CHECK (e.subject == original); CHECK (e.entry.area == CacheArea::kept); }
            else CHECK_FALSE (e.subject.has_value());
        }
    };
    {
        OpenReport rep;
        auto rc = d.open (cfg, &rep);                                     // journal replay
        CHECK_FALSE (rep.journalDamaged);
        check (*rc);
        REQUIRE (rc->compact().ok());
    }
    auto rc = d.open (cfg);                                               // from the snapshot
    check (*rc);
    d.checkUntouched();
}

TEST_CASE ("render cache: concurrent requests for one key render once", "[export][cache][concurrency]")
{
    Dirs d;
    auto rc = d.open (d.config());
    std::atomic<int> calls { 0 };
    const auto k = keyN (7);
    std::vector<std::thread> threads;
    std::vector<std::string> files (8);
    std::atomic<int> failures { 0 };
    FirstFailure first;
    for (int t = 0; t < 8; ++t)
        threads.emplace_back ([&, t]
        {
            auto e = rc->acquire (k, CacheArea::cache, { PinOwner::Kind::exportJob, "job-" + std::to_string (t) }, writer (k, 4096, &calls, 30));
            if (! e.ok()) { first.note ("acquire: " + resultText (e)); ++failures; }
            else if (readBytes (e->file) != contentFor (k, 4096)) { first.note ("content differs: " + sv::pathToUtf8 (e->file)); ++failures; }
            else files[(std::size_t) t] = sv::pathToUtf8 (e->file);
        });
    for (auto& th : threads) th.join();
    INFO (first.text);
    CHECK (failures == 0);
    CHECK (calls == 1);
    CHECK (std::all_of (files.begin(), files.end(), [&] (const std::string& f) { return f == files[0]; }));
    CHECK (rc->find (k)->pins.size() == 8);
}

TEST_CASE ("render cache: concurrent use never evicts a pinned render", "[export][cache][concurrency]")
{
    Dirs d;
    auto rc = d.open (d.config (4 * 2048));   // far fewer slots than keys: constant eviction
    std::atomic<bool> stop { false };
    std::atomic<int> failures { 0 }, acquired { 0 };
    FirstFailure first;
    std::thread janitor ([&]
    {
        int n = 0;
        while (! stop)
        {
            if (++n % 3 == 0) rc->clearCacheArea(); else rc->enforceBudget();
            (void) rc->stats();
        }
    });
    std::vector<std::thread> workers;
    for (int t = 0; t < 6; ++t)
        workers.emplace_back ([&, t]
        {
            std::mt19937 rng ((unsigned) t + 1);
            for (int i = 0; i < 40; ++i)
            {
                const auto k = keyN ((int) (rng() % 12));
                const PinOwner owner { PinOwner::Kind::exportJob, "job-" + std::to_string (t) + "-" + std::to_string (i) };
                auto e = rc->acquire (k, CacheArea::cache, owner, writer (k, 2048));
                if (! e.ok()) { first.note ("acquire: " + resultText (e)); ++failures; continue; }
                ++acquired;
                // While pinned the file must stay and stay intact, whatever the janitor does.
                if (readBytes (e->file) != contentFor (k, 2048)) { first.note ("content differs: " + sv::pathToUtf8 (e->file)); ++failures; }
                if (auto r = rc->release (k, owner); ! r.ok()) { first.note ("release: " + resultText (r)); ++failures; }
            }
        });
    for (auto& w : workers) w.join();
    stop = true;
    janitor.join();
    INFO (first.text);
    CHECK (failures == 0);
    CHECK (acquired == 240);
    CHECK (rc->stats().pinnedEntries == 0);
    rc->enforceBudget();
    CHECK (rc->stats().cacheBytes <= 4 * 2048);
    rc.reset();
    OpenReport rep;   // the index written under contention agrees with the disk
    auto again = d.open (d.config (4 * 2048), &rep);
    CHECK (rep.missingFilesDropped == 0);
    CHECK (rep.orphanFilesRemoved == 0);
    CHECK_FALSE (rep.journalDamaged);
    d.checkUntouched();
}

TEST_CASE ("render cache: folders must be separate and outside libraries", "[export][cache][safety]")
{
    Dirs d;
    auto c = d.config();
    c.keptRoot = d.cache / "Renders" / "kept";
    CHECK (RenderCache::open (c).error().code == errc::invalidConfiguration);
    c = d.config();
    c.cacheRoot = d.sources / "cache";
    CHECK (RenderCache::open (c).error().code == errc::insideLibrary);
    c = d.config();
    c.keptRoot = d.sources;
    CHECK (RenderCache::open (c).error().code == errc::insideLibrary);
    d.checkUntouched();
}

TEST_CASE ("render cache: a file taken away while the app runs is made again by its own key; a pack project keeps its pin (Review 13, ruling 2)", "[export][cache][eviction]")
{
    Dirs d;
    auto cache = d.open (d.config());
    std::atomic<int> calls { 0 };
    for (const auto area : { CacheArea::cache, CacheArea::kept })
    {
        const auto key = keyN (area == CacheArea::cache ? 1 : 2);
        const auto was = cache->acquire (key, area, pack, writer (key, 500, &calls));
        REQUIRE (was.ok());
        fs::remove (was->file);
        CHECK_FALSE (cache->find (key).has_value());                              // never a name without a file
        const int before = calls;
        const auto now = cache->acquire (key, area, job1, writer (key, 500, &calls));
        REQUIRE (now.ok());
        CHECK (calls == before + 1);
        CHECK (now->area == area);
        CHECK (fs::file_size (now->file) == 500);
        CHECK (now->outputSha256 == was->outputSha256);
        CHECK (sv::sha256Hex (contentFor (key, 500)) == was->outputSha256);
        CHECK (now->pins == std::vector<PinOwner> { job1, pack });
    }
    // Gone, and it cannot be made again: the reason, no entry, and a second try may succeed.
    const auto key = keyN (3);
    const auto was = cache->acquire (key, CacheArea::cache, job1, writer (key, 500));
    REQUIRE (was.ok());
    fs::remove (was->file);
    const auto no = cache->acquire (key, CacheArea::cache, job1, [] (const fs::path&) -> Result<RenderResult> { return sv::Error { "source_missing", "the source is gone" }; });
    REQUIRE_FALSE (no.ok());
    CHECK (no.error().code == "source_missing");
    CHECK_FALSE (cache->find (key).has_value());
    CHECK (cache->acquire (key, CacheArea::cache, job1, writer (key, 500)).ok());
    // A kept copy asked for when the disposable file is gone: made, not copied from nothing.
    const auto k4 = keyN (4);
    fs::remove (cache->acquire (k4, CacheArea::cache, job1, writer (k4, 500))->file);
    CHECK (cache->acquire (k4, CacheArea::kept, job1, writer (k4, 500)).ok());
    // The whole cache folder emptied by hand.
    fs::remove_all (d.cache);
    CHECK (cache->acquire (key, CacheArea::cache, job1, writer (key, 500)).ok());
    CHECK (cache->acquire (keyN (5), CacheArea::cache, job1, writer (keyN (5), 500)).ok());
    d.checkUntouched();
}
