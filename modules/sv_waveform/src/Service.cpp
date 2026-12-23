#include "sv/waveform/Service.h"
#include "sv/audio_io/AudioReader.h"
#include "sv/db/Database.h"
#include "sv/core/Util.h"
#include <algorithm>
#include <cstdio>
#include <set>
#include <stdexcept>
#if defined(__APPLE__)
 #include <pthread/qos.h>
#elif defined(__linux__)
 #include <sys/resource.h>
 #include <sys/syscall.h>
 #include <unistd.h>
#endif

namespace sv::waveform {
namespace fs = std::filesystem;

std::string makeKey (const std::vector<std::uint8_t>& audioHash, std::int64_t size, std::int64_t mtimeNs)
{
    std::string k;
    k.reserve (audioHash.size() * 2 + 48);
    static const char* hex = "0123456789abcdef";
    for (auto b : audioHash) { k += hex[b >> 4]; k += hex[b & 15]; }
    if (k.empty()) k = "nohash";
    return k + ":" + std::to_string (size) + ":" + std::to_string (mtimeNs);
}

namespace {
double msSince (std::chrono::steady_clock::time_point t0)
{ return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count(); }
std::int64_t nowSeconds() { return (std::int64_t) std::chrono::duration_cast<std::chrono::seconds> (std::chrono::system_clock::now().time_since_epoch()).count(); }

/** Size and modification time as the scanner records them (sample_files.size_bytes, mtime_ns: the
    file clock's ticks, as library::fileModificationTicks). */
bool statFile (const fs::path& p, std::int64_t& size, std::int64_t& mtimeNs)
{
    std::error_code ec;
    const auto sz = fs::file_size (p, ec);
    if (ec) return false;
    const auto t = fs::last_write_time (p, ec);
    if (ec) return false;
    size = (std::int64_t) sz;
    mtimeNs = (std::int64_t) t.time_since_epoch().count();
    return true;
}
} // namespace

Service::Service (Options o, std::function<void (const std::string&)> ready) : opts (std::move (o)), onReady (std::move (ready))
{
    if (! opts.diskCache.empty() && ! openDisk())
    {
        // SV-R40: the cache is rebuildable, never user data. A file that cannot be used (not a
        // database, damaged, another layout) is set aside once and a new one started; if that fails
        // too, the service runs on memory only.
        disk.reset();
        std::error_code ec;
        const auto aside = fs::path (opts.diskCache.string() + ".damaged");
        for (const char* sfx : { "", "-wal", "-shm" })
        {
            fs::remove (fs::path (aside.string() + sfx), ec);
            if (fs::exists (fs::path (opts.diskCache.string() + sfx), ec)) fs::rename (fs::path (opts.diskCache.string() + sfx), fs::path (aside.string() + sfx), ec);
        }
        ++c.diskRebuilt;
        if (! openDisk()) { disk.reset(); c.diskDisabled = true; }
    }
    for (int i = 0; i < std::max (1, opts.workers); ++i) threads.emplace_back ([this] { worker(); });
}

bool Service::openDisk()
{
    try
    {
        fs::create_directories (opts.diskCache.parent_path());
        disk = db::Database::open (opts.diskCache);
        // A table with any other layout (an older or foreign file) is replaced: it is only a cache.
        bool layout = true;
        {
            std::set<std::string> cols;
            auto st = disk->prepare ("SELECT name FROM pragma_table_info('waveforms')");
            while (st.step()) cols.insert (st.text (0));
            layout = cols.empty() || cols == std::set<std::string> { "key", "algorithm", "data", "size", "last_used" };
        }
        if (! layout) disk->exec ("DROP TABLE waveforms");
        disk->exec ("CREATE TABLE IF NOT EXISTS waveforms (key TEXT PRIMARY KEY, algorithm TEXT NOT NULL, data BLOB NOT NULL,"
                    " size INTEGER NOT NULL, last_used INTEGER NOT NULL) WITHOUT ROWID");
        disk->exec ("CREATE INDEX IF NOT EXISTS idx_waveforms_used ON waveforms(last_used)");
        // A different algorithm's levels are never shown: removed when the service starts.
        auto old = disk->prepare ("DELETE FROM waveforms WHERE algorithm <> ?1");
        old.bind (1, algorithmVersion).exec();
        c.outdatedRemoved += disk->changes();
        // Sizes are the stored bytes themselves, not a column that could disagree with them.
        c.diskBytes = disk->scalarInt ("SELECT COALESCE(SUM(length(data)), 0) FROM waveforms");
        return true;
    }
    catch (const std::exception&) { return false; }
}

void Service::diskFailed (const char*)
{
    // The cache file failed while in use (damaged pages, a full or vanished disk): the session goes
    // on from memory, and the next start checks the file again (and sets it aside if it fails).
    disk.reset();
    std::lock_guard<std::mutex> g (m);
    ++c.diskErrors;
    c.diskDisabled = true;
}

std::string Service::reasonCode (const std::string& failure)
{
    if (failure.rfind ("the file is not available", 0) == 0) return "not_available";
    if (failure.rfind ("the file is in the cloud", 0) == 0) return "cloud_placeholder";
    if (failure.rfind ("the file holds no audio", 0) == 0) return "no_audio";
    if (failure.rfind ("the file could not be opened", 0) == 0) return "open_failed";
    const auto colon = failure.find (':');
    if (colon != std::string::npos && colon > 0 && colon < 24 && failure.find (' ') > colon) return failure.substr (0, colon);   // "decode_error: ..."
    return "other";
}

Service::~Service()
{
    { std::lock_guard<std::mutex> g (m); stopping = true; queue.clear(); renderQueue.clear(); renderUnwanted = true; }
    wake.notify_all();
    renderWake.notify_all();
    for (auto& t : threads) t.join();
    if (renderThread.joinable()) renderThread.join();
}

std::shared_ptr<const Levels> Service::find (const std::string& key)
{
    std::lock_guard<std::mutex> g (m);
    ++c.lookups;
    auto it = memory.find (key);
    if (it == memory.end()) { ++c.memoryMisses; return nullptr; }
    ++c.memoryHits;
    lru.splice (lru.begin(), lru, it->second.lru);
    return it->second.levels;
}

void Service::request (Request r)
{
    {
        std::lock_guard<std::mutex> g (m);
        if (stopping || memory.count (r.key)) return;
        if (running.count (r.key))
        {
            if (r.make && r.key == rendering) renderUnwanted = false;      // wanted again before it had stopped
            return;
        }
        if (auto f = failures.find (r.key); f != failures.end())
        {
            // A failure that may pass (the drive was asleep or away, a read error) is tried again
            // after a while; one that will not (the file does not decode) is not, this session.
            const bool transient = f->second.code == "not_available" || f->second.code == "read_error" || f->second.code == "open_failed";
            if (! transient || std::chrono::steady_clock::now() - f->second.at < opts.retryTransientAfter) return;
            failures.erase (f);
            ++c.retriesAfterFailure;
        }
        ++c.requests;
        if (r.make)
        {
            const auto same = std::find_if (renderQueue.begin(), renderQueue.end(), [&] (const Request& x) { return x.key == r.key; });
            if (same != renderQueue.end()) { ++c.requestsMerged; same->priority = std::max (same->priority, r.priority); return; }
            renderQueue.push_back (std::move (r));
            if (! renderThread.joinable()) renderThread = std::thread ([this] { renderer(); });
            renderWake.notify_one();
            return;
        }
        auto q = std::find_if (queue.begin(), queue.end(), [&] (const Request& x) { return x.key == r.key; });
        if (q != queue.end())
        {
            ++c.requestsMerged;
            const int p = std::max (q->priority, r.priority);
            queue.erase (q);
            r.priority = p;
        }
        queue.push_back (std::move (r));
        // Bounded: the oldest lowest-priority requests go first (they are asked for again if still shown).
        while (queue.size() > 1024)
        {
            auto worst = std::min_element (queue.begin(), queue.end(), [] (const Request& a, const Request& b) { return a.priority < b.priority; });
            queue.erase (worst);
        }
    }
    wake.notify_one();
}

void Service::keepRenders (const std::set<std::string>& keys)
{
    std::lock_guard<std::mutex> g (m);
    const auto before = renderQueue.size();
    renderQueue.erase (std::remove_if (renderQueue.begin(), renderQueue.end(), [&] (const Request& x) { return keys.count (x.key) == 0; }), renderQueue.end());
    c.rendersDropped += (std::int64_t) (before - renderQueue.size());
    if (! rendering.empty()) renderUnwanted = keys.count (rendering) == 0;
    if (nothingLeft()) idle.notify_all();
}

std::string Service::failure (const std::string& key)
{
    std::lock_guard<std::mutex> g (m);
    auto it = failures.find (key);
    return it == failures.end() ? std::string() : it->second.message;
}

Counters Service::counters() const
{
    std::lock_guard<std::mutex> g (m);
    Counters r = c;
    r.memoryBytes = (std::int64_t) memBytes;
    r.memoryEntries = (std::int64_t) memory.size();
    return r;
}

bool Service::waitIdle (std::chrono::milliseconds timeout)
{
    std::unique_lock<std::mutex> g (m);
    return idle.wait_for (g, timeout, [this] { return nothingLeft(); });
}

void Service::insert (const std::string& key, std::shared_ptr<const Levels> l)
{
    if (auto it = memory.find (key); it != memory.end()) { memBytes -= it->second.bytes; lru.erase (it->second.lru); memory.erase (it); }
    lru.push_front (key);
    const std::size_t b = l->bytes();
    memory[key] = { std::move (l), lru.begin(), b };
    memBytes += b;
    while (memBytes > opts.memoryCapBytes && lru.size() > 1)
    {
        const std::string victim = lru.back();
        lru.pop_back();
        auto it = memory.find (victim);
        memBytes -= it->second.bytes;
        memory.erase (it);
        ++c.memoryEvictions;
    }
}

std::shared_ptr<const Levels> Service::readDisk (const std::string& key)
{
    const auto t0 = std::chrono::steady_clock::now();
    std::shared_ptr<const Levels> out;
    bool rejected = false, attempted = false;
    {
        std::lock_guard<std::mutex> g (diskMutex);
        if (! disk) return nullptr;
        attempted = true;
        try
        {
            if (opts.diskFaultForTests && opts.diskFaultForTests()) throw std::runtime_error ("database disk image is malformed (test)");
            {
                auto st = disk->prepare ("SELECT data FROM waveforms WHERE key = ?1 AND algorithm = ?2");
                st.bind (1, key).bind (2, algorithmVersion);
                if (st.step())
                {
                    const auto bytes = st.blob (0);
                    if (auto l = Levels::decode (bytes.data(), bytes.size())) out = std::make_shared<const Levels> (std::move (*l));
                    else rejected = true;
                }
            }
            // SV-R40: an entry that fails validation is removed (and made again from the source);
            // one that passes is marked as used.
            if (rejected) disk->prepare ("DELETE FROM waveforms WHERE key = ?1").bind (1, key).exec();
            else if (out) disk->prepare ("UPDATE waveforms SET last_used = ?2 WHERE key = ?1").bind (1, key).bind (2, nowSeconds()).exec();
        }
        catch (const std::exception&) { out.reset(); diskFailed ("read"); }
    }
    if (! attempted) return nullptr;
    const double ms = msSince (t0);
    std::lock_guard<std::mutex> g2 (m);
    ++c.diskReads;
    if (out) ++c.diskHits;
    if (rejected) ++c.diskRejected;
    c.diskReadMsMax = std::max (c.diskReadMsMax, ms);
    if (onInterfaceThread()) ++c.interfaceThreadDiskOrDecode;
    return out;
}

void Service::writeDisk (const std::string& key, const Levels& l)
{
    const auto bytes = l.encode();
    std::int64_t evicted = 0, total = 0;
    {
        std::lock_guard<std::mutex> g (diskMutex);
        if (! disk) return;
        try
        {
            db::Transaction t (*disk);
            disk->prepare ("INSERT INTO waveforms (key, algorithm, data, size, last_used) VALUES (?1, ?2, ?3, ?4, ?5)"
                           " ON CONFLICT (key) DO UPDATE SET algorithm = excluded.algorithm, data = excluded.data, size = excluded.size, last_used = excluded.last_used")
                .bind (1, key).bind (2, algorithmVersion).bindBlob (3, bytes.data(), bytes.size()).bind (4, (std::int64_t) bytes.size()).bind (5, nowSeconds()).exec();
            total = disk->scalarInt ("SELECT COALESCE(SUM(length(data)), 0) FROM waveforms");
            // Bounded by bytes: the least recently used go first, down to 90 % of the cap.
            if ((std::uint64_t) total > opts.diskCapBytes)
            {
                const std::int64_t target = (std::int64_t) (opts.diskCapBytes / 10 * 9);
                auto st = disk->prepare ("SELECT key, length(data) FROM waveforms WHERE key <> ?1 ORDER BY last_used, key");
                st.bind (1, key);
                std::vector<std::string> victims;
                std::int64_t left = total;
                while (left > target && st.step()) { victims.push_back (st.text (0)); left -= st.int64 (1); }
                for (auto& v : victims) disk->prepare ("DELETE FROM waveforms WHERE key = ?1").bind (1, v).exec();
                evicted = (std::int64_t) victims.size();
                total = left;
            }
            t.commit();
        }
        catch (const std::exception&) { diskFailed ("write"); return; }   // full disk or damaged cache: the levels stay in memory
    }
    std::lock_guard<std::mutex> g (m);
    ++c.diskWrites;
    c.diskEvictions += evicted;
    c.diskBytes = total;
}

std::shared_ptr<const Levels> Service::generate (const Request& r, bool& stale, bool& incomplete, std::string& error)
{
    const auto t0 = std::chrono::steady_clock::now();
    std::int64_t size = -1, mtime = -1;
    if (! statFile (r.file, size, mtime)) { error = "the file is not available"; return nullptr; }
    stale = (r.expectedSize >= 0 && size != r.expectedSize) || (r.expectedMtimeNs >= 0 && mtime != r.expectedMtimeNs);
    // Never start a download of a cloud placeholder (online-only file) to draw a waveform.
    if (audio::isCloudPlaceholder (r.file)) { error = "the file is in the cloud and not on this Mac"; return nullptr; }
    std::string why;
    auto reader = audio::openFile (r.file, &why);
    if (! reader) { error = why.empty() ? std::string ("the file could not be opened") : why; return nullptr; }
    const std::int64_t declared = reader->info().frames;   // what the header declares, before reading
    if (opts.beforeDecodeForTests) opts.beforeDecodeForTests (r);
    const int ch = std::max (1, reader->info().channels);
    LevelBuilder b (ch, reader->info().sampleRate);
    std::vector<float> buf ((std::size_t) 8192 * (std::size_t) ch);
    for (;;)
    {
        { std::lock_guard<std::mutex> g (m); if (stopping) { error = "stopped"; return nullptr; } }
        const auto n = reader->read (buf.data(), 8192);
        if (n <= 0) break;
        b.add (buf.data(), n);
    }
    auto levels = std::make_shared<const Levels> (b.finish());
    if (levels->frames == 0) { error = "the file holds no audio"; return nullptr; }
    // Fewer frames than the file declares: a damaged file, or a read that failed part-way (a drive
    // going away). Drawn, but not kept on disk, so a passing read error is never cached.
    // (The scanner's tolerance: 1 % or 64 frames, for encoder padding.)
    incomplete = declared > 0 && levels->frames < declared - std::max<std::int64_t> (declared / 100, 64);
    const double ms = msSince (t0);
    std::lock_guard<std::mutex> g (m);
    ++c.generations;
    if (incomplete) ++c.generationsIncomplete;
    c.generationMsTotal += ms;
    c.generationMsMax = std::max (c.generationMsMax, ms);
    if (stale) ++c.staleSources;
    if (onInterfaceThread()) ++c.interfaceThreadDiskOrDecode;
    return levels;
}

// One rendered sound at a time. The disk copy comes first and waits for nothing; a render waits while holdRenders says so, also in the
// middle, at its own checks.
void Service::renderer()
{
#if defined(__APPLE__)
    pthread_set_qos_class_self_np (QOS_CLASS_UTILITY, 0);
#elif defined(__linux__)
    setpriority (PRIO_PROCESS, (id_t) syscall (SYS_gettid), 15);   // this thread only
#endif
    const Request::Unwanted unwanted = [this]
    {
        while (! renderUnwanted && opts.holdRenders && opts.holdRenders()) std::this_thread::sleep_for (std::chrono::milliseconds (5));
        return renderUnwanted.load();
    };
    for (;;)
    {
        Request r;
        {
            std::unique_lock<std::mutex> g (m);
            renderWake.wait (g, [this] { return stopping || ! renderQueue.empty(); });
            if (stopping) return;
            const auto best = std::max_element (renderQueue.begin(), renderQueue.end(), [] (const Request& a, const Request& b) { return a.priority < b.priority; });
            r = std::move (*best);
            renderQueue.erase (best);
            running.insert (r.key);
            rendering = r.key;
            renderUnwanted = false;
        }
        auto l = readDisk (r.key);
        std::string error;
        bool made = false;
        if (! l && ! unwanted())
        {
            const auto t0 = std::chrono::steady_clock::now();
            try { l = r.make (unwanted, error); }
            catch (const std::exception& e) { l.reset(); error = std::string ("other: ") + e.what(); }
            made = l != nullptr;
            if (made)
            {
                writeDisk (r.key, *l);
                const double ms = msSince (t0);
                std::lock_guard<std::mutex> g (m);
                ++c.renders;
                c.generationMsTotal += ms;
                c.generationMsMax = std::max (c.generationMsMax, ms);
            }
        }
        bool tell = false;
        {
            std::lock_guard<std::mutex> g (m);
            running.erase (r.key);
            rendering.clear();
            if (l) insert (r.key, l);
            else if (! error.empty())
            {
                const auto code = reasonCode (error);
                failures[r.key] = { error, code, std::chrono::steady_clock::now() };
                ++c.renderFailures;
                ++c.failuresByReason[code];
            }
            else if (! stopping && ! renderUnwanted) renderQueue.push_back (r);       // stopped, but asked for again just then
            else ++c.rendersDropped;
            tell = (l || ! error.empty()) && onReady;                                 // a refusal is shown too
            if (tell) ++delivering;
            if (nothingLeft()) idle.notify_all();
        }
        if (! tell) continue;
        onReady (r.key);
        std::lock_guard<std::mutex> g (m);
        --delivering;
        if (nothingLeft()) idle.notify_all();
    }
}

void Service::worker()
{
    for (;;)
    {
        Request r;
        {
            std::unique_lock<std::mutex> g (m);
            wake.wait (g, [this] { return stopping || ! queue.empty(); });
            if (stopping) return;
            // Highest priority; among equals the newest (what is on screen now).
            auto best = queue.begin();
            for (auto it = queue.begin(); it != queue.end(); ++it) if (it->priority >= best->priority) best = it;
            r = std::move (*best);
            queue.erase (best);
            running.insert (r.key);
        }
        std::shared_ptr<const Levels> l = readDisk (r.key);
        bool stale = false, incomplete = false;
        std::string error;
        if (! l)
        {
            try { l = generate (r, stale, incomplete, error); }
            catch (const std::exception& e) { l.reset(); error = std::string ("other: ") + e.what(); }   // never ends the worker
            if (l && ! stale && ! incomplete) writeDisk (r.key, *l);
        }
        {
            std::lock_guard<std::mutex> g (m);
            running.erase (r.key);
            if (l) insert (r.key, l);
            else if (error != "stopped")
            {
                const auto code = reasonCode (error);
                failures[r.key] = { error, code, std::chrono::steady_clock::now() };
                ++c.generationFailures;
                ++c.failuresByReason[code];
            }
            if (l && onReady) ++delivering;
            if (nothingLeft()) idle.notify_all();
        }
        if (l && onReady)
        {
            // Idle means every ready callback has returned, not only that the work is done.
            onReady (r.key);
            std::lock_guard<std::mutex> g (m);
            --delivering;
            if (nothingLeft()) idle.notify_all();
        }
    }
}

} // namespace sv::waveform
