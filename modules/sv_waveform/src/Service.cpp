#include "sv/waveform/Service.h"
#include "sv/audio_io/AudioReader.h"
#include "sv/db/Database.h"
#include "sv/core/Util.h"
#include <algorithm>
#include <cstdio>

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
    if (! opts.diskCache.empty())
    {
        try
        {
            fs::create_directories (opts.diskCache.parent_path());
            disk = db::Database::open (opts.diskCache);
            disk->exec ("CREATE TABLE IF NOT EXISTS waveforms (key TEXT PRIMARY KEY, algorithm TEXT NOT NULL, data BLOB NOT NULL,"
                        " size INTEGER NOT NULL, last_used INTEGER NOT NULL) WITHOUT ROWID");
            disk->exec ("CREATE INDEX IF NOT EXISTS idx_waveforms_used ON waveforms(last_used)");
            // A different algorithm's levels are never shown: removed when the service starts.
            auto old = disk->prepare ("DELETE FROM waveforms WHERE algorithm <> ?1");
            old.bind (1, algorithmVersion).exec();
            c.outdatedRemoved = disk->changes();
            c.diskBytes = disk->scalarInt ("SELECT COALESCE(SUM(size), 0) FROM waveforms");
        }
        catch (const std::exception&) { disk.reset(); }   // a damaged cache is not fatal: memory only
    }
    for (int i = 0; i < std::max (1, opts.workers); ++i) threads.emplace_back ([this] { worker(); });
}

Service::~Service()
{
    { std::lock_guard<std::mutex> g (m); stopping = true; queue.clear(); }
    wake.notify_all();
    for (auto& t : threads) t.join();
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
        if (stopping || memory.count (r.key) || running.count (r.key) || failures.count (r.key)) return;
        ++c.requests;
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

std::string Service::failure (const std::string& key)
{
    std::lock_guard<std::mutex> g (m);
    auto it = failures.find (key);
    return it == failures.end() ? std::string() : it->second;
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
    return idle.wait_for (g, timeout, [this] { return queue.empty() && running.empty(); });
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
    if (! disk) return nullptr;
    const auto t0 = std::chrono::steady_clock::now();
    std::lock_guard<std::mutex> g (diskMutex);
    std::shared_ptr<const Levels> out;
    {
        auto st = disk->prepare ("SELECT data FROM waveforms WHERE key = ?1 AND algorithm = ?2");
        st.bind (1, key).bind (2, algorithmVersion);
        if (st.step())
        {
            const auto bytes = st.blob (0);
            if (auto l = Levels::decode (bytes.data(), bytes.size())) out = std::make_shared<const Levels> (std::move (*l));
        }
    }
    if (out) disk->prepare ("UPDATE waveforms SET last_used = ?2 WHERE key = ?1").bind (1, key).bind (2, nowSeconds()).exec();
    const double ms = msSince (t0);
    std::lock_guard<std::mutex> g2 (m);
    ++c.diskReads;
    if (out) ++c.diskHits;
    c.diskReadMsMax = std::max (c.diskReadMsMax, ms);
    if (onInterfaceThread()) ++c.interfaceThreadDiskOrDecode;
    return out;
}

void Service::writeDisk (const std::string& key, const Levels& l)
{
    if (! disk) return;
    const auto bytes = l.encode();
    std::int64_t evicted = 0, total = 0;
    {
        std::lock_guard<std::mutex> g (diskMutex);
        try
        {
            db::Transaction t (*disk);
            disk->prepare ("INSERT INTO waveforms (key, algorithm, data, size, last_used) VALUES (?1, ?2, ?3, ?4, ?5)"
                           " ON CONFLICT (key) DO UPDATE SET algorithm = excluded.algorithm, data = excluded.data, size = excluded.size, last_used = excluded.last_used")
                .bind (1, key).bind (2, algorithmVersion).bindBlob (3, bytes.data(), bytes.size()).bind (4, (std::int64_t) bytes.size()).bind (5, nowSeconds()).exec();
            total = disk->scalarInt ("SELECT COALESCE(SUM(size), 0) FROM waveforms");
            // Bounded by bytes: the least recently used go first, down to 90 % of the cap.
            if ((std::uint64_t) total > opts.diskCapBytes)
            {
                const std::int64_t target = (std::int64_t) (opts.diskCapBytes / 10 * 9);
                auto st = disk->prepare ("SELECT key, size FROM waveforms WHERE key <> ?1 ORDER BY last_used, key");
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
        catch (const std::exception&) { return; }   // full disk or damaged cache: the levels stay in memory
    }
    std::lock_guard<std::mutex> g (m);
    ++c.diskWrites;
    c.diskEvictions += evicted;
    c.diskBytes = total;
}

std::shared_ptr<const Levels> Service::generate (const Request& r, bool& stale, std::string& error)
{
    if (opts.beforeDecodeForTests) opts.beforeDecodeForTests (r);
    const auto t0 = std::chrono::steady_clock::now();
    std::int64_t size = -1, mtime = -1;
    if (! statFile (r.file, size, mtime)) { error = "the file is not available"; return nullptr; }
    stale = (r.expectedSize >= 0 && size != r.expectedSize) || (r.expectedMtimeNs >= 0 && mtime != r.expectedMtimeNs);
    // Never start a download of a cloud placeholder (online-only file) to draw a waveform.
    if (audio::isCloudPlaceholder (r.file)) { error = "the file is in the cloud and not on this Mac"; return nullptr; }
    std::string why;
    auto reader = audio::openFile (r.file, &why);
    if (! reader) { error = why.empty() ? std::string ("the file could not be opened") : why; return nullptr; }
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
    const double ms = msSince (t0);
    std::lock_guard<std::mutex> g (m);
    ++c.generations;
    c.generationMsTotal += ms;
    c.generationMsMax = std::max (c.generationMsMax, ms);
    if (stale) ++c.staleSources;
    if (onInterfaceThread()) ++c.interfaceThreadDiskOrDecode;
    return levels;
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
        bool stale = false;
        std::string error;
        if (! l)
        {
            l = generate (r, stale, error);
            if (l && ! stale) writeDisk (r.key, *l);
        }
        {
            std::lock_guard<std::mutex> g (m);
            running.erase (r.key);
            if (l) insert (r.key, l);
            else if (error != "stopped") { failures[r.key] = error; ++c.generationFailures; }
            if (queue.empty() && running.empty()) idle.notify_all();
        }
        if (l && onReady) onReady (r.key);
    }
}

} // namespace sv::waveform
