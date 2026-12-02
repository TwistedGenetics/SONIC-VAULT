#include "sv/export/RenderCache.h"
#include "sv/export/Exporter.h"     // pathWithin
#include "sv/export/NameRules.h"
#include "sv/export/ZipWriter.h"    // crc32

#include "sv/core/Hash.h"
#include "sv/core/Json.h"
#include "sv/core/Util.h"

#include <algorithm>
#include <string_view>
#include <cerrno>
#include <cstdio>
#include <fstream>
#include <cstring>
#include <sstream>

#if defined(_WIN32)
  #include <io.h>
#else
  #include <fcntl.h>
  #include <unistd.h>
#endif

namespace sv::exp {

namespace fs = std::filesystem;

std::string renderKeyId (const RenderKey& k)
{
    json::Value v = json::Value::object();
    v.set ("sourceContentHash", k.sourceContentHash);
    v.set ("recipeHash", k.recipeHash);
    v.set ("settingsHash", k.settingsHash);
    v.set ("rendererVersion", k.rendererVersion);
    return sha256Hex (json::write (v, true));
}

const char* cacheAreaName (CacheArea a) { return a == CacheArea::kept ? "kept" : "cache"; }

namespace {

bool parseArea (const std::string& s, CacheArea& a)
{
    if (s == "cache") { a = CacheArea::cache; return true; }
    if (s == "kept") { a = CacheArea::kept; return true; }
    return false;
}

const char* ownerKindName (PinOwner::Kind k) { return k == PinOwner::Kind::packProject ? "pack_project" : "export_job"; }

bool parseOwnerKind (const std::string& s, PinOwner::Kind& k)
{
    if (s == "export_job") { k = PinOwner::Kind::exportJob; return true; }
    if (s == "pack_project") { k = PinOwner::Kind::packProject; return true; }
    return false;
}

Status syncPath (const fs::path& p)
{
#if defined(_WIN32)
    (void) p;
    return {};
#else
    const int fd = ::open (p.c_str(), O_RDONLY);
    if (fd < 0) return Status::failure (errcFromErrno (errno), "open " + pathToUtf8 (p));
    const int r = ::fsync (fd);
    const int e = errno;
    ::close (fd);
    if (r != 0 && e != EINVAL) return Status::failure (errcFromErrno (e), "sync " + pathToUtf8 (p));
    return {};
#endif
}

Result<std::pair<std::uint64_t, std::string>> hashFile (const fs::path& p)
{
    std::ifstream in (p, std::ios::binary);
    if (! in) return Error { Errc::renderFailed, "render produced no file: " + pathToUtf8 (p) };
    Sha256 sha;
    std::vector<char> buf (1 << 16);
    std::uint64_t n = 0;
    while (in)
    {
        in.read (buf.data(), (std::streamsize) buf.size());
        const auto got = (std::size_t) in.gcount();
        if (got == 0) break;
        sha.update (buf.data(), got);
        n += got;
    }
    if (in.bad()) return Error { Errc::ioError, "read " + pathToUtf8 (p) };
    const auto d = sha.digest();
    return std::pair<std::uint64_t, std::string> { n, toHex (d.data(), d.size()) };
}

json::Value keyJson (const RenderKey& k)
{
    json::Value v = json::Value::object();
    v.set ("sourceContentHash", k.sourceContentHash);
    v.set ("recipeHash", k.recipeHash);
    v.set ("settingsHash", k.settingsHash);
    v.set ("rendererVersion", k.rendererVersion);
    return v;
}

RenderKey keyFromJson (const json::Value& v)
{
    return { v["sourceContentHash"].asString(), v["recipeHash"].asString(), v["settingsHash"].asString(), v["rendererVersion"].asString() };
}

NameRules guardRules()
{
    auto r = NameRules::forFs (TargetFs::apfs);
    r.caseInsensitive = true;
    return r;
}

std::FILE* openC (const fs::path& p, const char* mode)
{
#if defined(_WIN32)
    std::wstring m (mode, mode + std::strlen (mode));
    return _wfopen (p.c_str(), m.c_str());
#else
    return std::fopen (p.c_str(), mode);
#endif
}

bool lowerHex (std::string_view s)
{
    return ! s.empty() && std::all_of (s.begin(), s.end(), [] (char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}
/** "<64 lower-case hex>.<1-8 lower-case letters or digits>": a file name the cache gives its renders. */
bool isCacheFileName (std::string_view n)
{
    if (n.size() < 66 || n[64] != '.' || ! lowerHex (n.substr (0, 64))) return false;
    const auto ext = n.substr (65);
    return ext.size() <= 8 && std::all_of (ext.begin(), ext.end(), [] (char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z'); });
}
bool isShardName (std::string_view n) { return n.size() == 2 && lowerHex (n); }

} // namespace

struct RenderCache::Impl
{
    RenderCacheConfig cfg;
    fs::path rendersDir, stagingDir, snapshotPath, journalPath;
    mutable std::mutex m;
    std::condition_variable cv;
    std::map<std::pair<int, std::string>, CacheEntry> entries;
    std::set<std::pair<int, std::string>> inflight;
    std::map<std::pair<int, std::string>, int> busy;   // transient, not persisted: entries being copied
    std::uint64_t clock = 0, opSeq = 0;
    std::size_t opsSinceCompact = 0;
    std::FILE* journal = nullptr;

    static std::pair<int, std::string> k (CacheArea a, const std::string& id) { return { (int) a, id }; }
    fs::path areaRoot (CacheArea a) const { return a == CacheArea::kept ? cfg.keptRoot : rendersDir; }

    // ---- operations: one function applies them, live and on replay ----
    void apply (const json::Value& op)
    {
        CacheArea area;
        if (! parseArea (op["area"].asString(), area)) return;
        const std::string id = op["id"].asString();
        const std::string kind = op["op"].asString();
        auto it = entries.find (k (area, id));
        if (kind == "put")
        {
            CacheEntry e;
            if (it != entries.end()) e.pins = it->second.pins;
            e.id = id;
            e.key = keyFromJson (op["key"]);
            e.area = area;
            e.relPath = op["rel"].asString();
            e.file = areaRoot (area) / utf8ToPath (e.relPath);
            e.bytes = (std::uint64_t) op["bytes"].asNumber();
            e.outputSha256 = op["sha256"].asString();
            e.displayName = op["name"].asString();
            e.createdAt = op["created"].asString();
            e.lastUse = ++clock;
            entries[k (area, id)] = std::move (e);
        }
        else if (kind == "drop")
        {
            if (it != entries.end()) entries.erase (it);
        }
        else if (kind == "pin" || kind == "unpin")
        {
            if (it == entries.end()) return;
            PinOwner o;
            if (! parseOwnerKind (op["owner_kind"].asString(), o.kind)) return;
            o.ref = op["owner_ref"].asString();
            if (kind == "pin") it->second.pins.insert (o);
            else it->second.pins.erase (o);
        }
    }

    Status append (json::Value op, bool sync)
    {
        op.set ("seq", (std::int64_t) ++opSeq);
        apply (op);
        const std::string text = json::write (op);
        char crc[16];
        std::snprintf (crc, sizeof crc, "%08x", crc32 (text.data(), text.size()));
        const std::string line = std::string (crc) + ' ' + text + '\n';
        if (! journal) return Status::failure (Errc::ioError, "render cache journal is not open");
        if (std::fwrite (line.data(), 1, line.size(), journal) != line.size() || std::fflush (journal) != 0)
            return Status::failure (errcFromErrno (errno), "write render cache journal");
#if !defined(_WIN32)
        if (sync && ::fsync (fileno (journal)) != 0) return Status::failure (errcFromErrno (errno), "sync render cache journal");
#endif
        if (++opsSinceCompact >= cfg.compactAfterOps) return compact();
        return {};
    }

    static json::Value op (const char* kind, CacheArea a, const std::string& id)
    {
        json::Value v = json::Value::object();
        v.set ("op", kind);
        v.set ("area", cacheAreaName (a));
        v.set ("id", id);
        return v;
    }

    Status putEntry (const CacheEntry& e)
    {
        auto v = op ("put", e.area, e.id);
        v.set ("key", keyJson (e.key));
        v.set ("rel", e.relPath);
        v.set ("bytes", (std::int64_t) e.bytes);
        v.set ("sha256", e.outputSha256);
        v.set ("name", e.displayName);
        v.set ("created", e.createdAt);
        return append (std::move (v), true);
    }

    Status pinOp (const char* kind, const CacheEntry& e, const PinOwner& o)
    {
        auto v = op (kind, e.area, e.id);
        v.set ("owner_kind", ownerKindName (o.kind));
        v.set ("owner_ref", o.ref);
        return append (std::move (v), false);   // pins are rebuilt by their owners; no fsync per pin
    }

    Status dropEntry (const CacheEntry& e) { return append (op ("drop", e.area, e.id), false); }

    /** Removes a file only if it is a regular file (or a link, never its target) inside `root`. */
    bool removeInside (const fs::path& file, const fs::path& root)
    {
        std::error_code ec;
        const auto canonRoot = fs::weakly_canonical (root, ec);
        if (ec) return false;
        const auto canonFile = fs::weakly_canonical (file.parent_path(), ec) / file.filename();
        if (ec || canonFile == canonRoot || ! pathWithin (canonFile, canonRoot, guardRules())) return false;
        const auto st = fs::symlink_status (file, ec);
        if (ec) return ! fs::exists (st);
        if (! fs::is_regular_file (st) && ! fs::is_symlink (st)) return false;
        return fs::remove (file, ec) && ! ec;
    }

    Status compact()
    {
        json::Value snap = json::Value::object();
        snap.set ("format", "render-cache-index/1");
        snap.set ("seq", (std::int64_t) opSeq);
        snap.set ("clock", (std::int64_t) clock);
        json::Value arr = json::Value::array();
        for (const auto& [key, e] : entries)
        {
            json::Value v = json::Value::object();
            v.set ("area", cacheAreaName (e.area));
            v.set ("id", e.id);
            v.set ("key", keyJson (e.key));
            v.set ("rel", e.relPath);
            v.set ("bytes", (std::int64_t) e.bytes);
            v.set ("sha256", e.outputSha256);
            v.set ("name", e.displayName);
            v.set ("created", e.createdAt);
            v.set ("last_use", (std::int64_t) e.lastUse);
            json::Value pins = json::Value::array();
            for (const auto& p : e.pins)
            {
                json::Value pv = json::Value::object();
                pv.set ("owner_kind", ownerKindName (p.kind));
                pv.set ("owner_ref", p.ref);
                pins.push (std::move (pv));
            }
            v.set ("pins", std::move (pins));
            arr.push (std::move (v));
        }
        snap.set ("entries", std::move (arr));
        const std::string text = json::write (snap) + "\n";
        fs::path tmp = snapshotPath;
        tmp += ".tmp";
        {
            std::ofstream out (tmp, std::ios::binary | std::ios::trunc);
            out.write (text.data(), (std::streamsize) text.size());
            if (! out) return Status::failure (Errc::ioError, "write render cache snapshot");
        }
        if (auto s = syncPath (tmp); ! s.ok()) return s;
        std::error_code ec;
        fs::rename (tmp, snapshotPath, ec);   // replaces atomically
        if (ec) return Status::failure (Errc::ioError, "replace render cache snapshot: " + ec.message());
        (void) syncPath (snapshotPath.parent_path());
        // The snapshot now holds every operation up to opSeq; a journal replayed later skips them by seq.
        if (journal) std::fclose (journal);
        journal = openC (journalPath, "wb");
        if (journal) { std::fclose (journal); (void) syncPath (journalPath); }
        journal = openC (journalPath, "ab");
        opsSinceCompact = 0;
        return journal ? Status {} : Status::failure (Errc::ioError, "reopen render cache journal");
    }

    void touch (CacheEntry& e) { e.lastUse = ++clock; }

    EvictionReport enforce (bool everything)
    {
        EvictionReport r;
        std::uint64_t cacheBytes = 0;
        for (const auto& [key, e] : entries)
            if (e.area == CacheArea::cache) cacheBytes += e.bytes;
        std::vector<CacheEntry*> candidates;
        for (auto& [key, e] : entries)
        {
            if (e.area != CacheArea::cache) continue;
            if (! e.pins.empty() || busy.count (key)) { r.pinnedBytes += e.bytes; continue; }
            candidates.push_back (&e);
        }
        std::sort (candidates.begin(), candidates.end(), [] (const CacheEntry* a, const CacheEntry* b)
                   { return a->lastUse != b->lastUse ? a->lastUse < b->lastUse : a->id < b->id; });
        for (auto* e : candidates)
        {
            if (! everything && cacheBytes <= cfg.budgetBytes) break;
            const CacheEntry copy = *e;
            (void) dropEntry (copy);   // index first: a crash now leaves an orphan file, removed at open
            if (! removeInside (copy.file, rendersDir) && fs::exists (copy.file)) continue;
            cacheBytes -= copy.bytes;
            r.bytesFreed += copy.bytes;
            ++r.evicted;
        }
        r.cacheBytesAfter = cacheBytes;
        r.overBudget = cacheBytes > cfg.budgetBytes;
        return r;
    }

    Status load (OpenReport& rep)
    {
        if (fs::exists (snapshotPath))
        {
            std::ifstream in (snapshotPath, std::ios::binary);
            std::stringstream ss;
            ss << in.rdbuf();
            auto snap = json::parse (ss.str());
            if (! snap || (*snap)["format"].asString() != "render-cache-index/1")
                rep.journalDamaged = true;   // treated like damage: start from the disk
            else
            {
                opSeq = (std::uint64_t) (*snap)["seq"].asNumber();
                for (const auto& v : (*snap)["entries"].items())
                {
                    CacheArea area;
                    if (! parseArea (v["area"].asString(), area)) continue;
                    CacheEntry e;
                    e.id = v["id"].asString();
                    e.key = keyFromJson (v["key"]);
                    e.area = area;
                    e.relPath = v["rel"].asString();
                    e.file = areaRoot (area) / utf8ToPath (e.relPath);
                    e.bytes = (std::uint64_t) v["bytes"].asNumber();
                    e.outputSha256 = v["sha256"].asString();
                    e.displayName = v["name"].asString();
                    e.createdAt = v["created"].asString();
                    e.lastUse = (std::uint64_t) v["last_use"].asNumber();
                    for (const auto& p : v["pins"].items())
                    {
                        PinOwner o;
                        if (parseOwnerKind (p["owner_kind"].asString(), o.kind)) { o.ref = p["owner_ref"].asString(); e.pins.insert (o); }
                    }
                    entries[k (area, e.id)] = std::move (e);
                }
                clock = std::max<std::uint64_t> ((std::uint64_t) (*snap)["clock"].asNumber(), clock);
                for (const auto& [key, e] : entries) clock = std::max (clock, e.lastUse);
            }
        }
        rep.entriesLoaded = entries.size();
        if (fs::exists (journalPath))
        {
            std::ifstream in (journalPath, std::ios::binary);
            std::string line;
            const std::uint64_t base = opSeq;
            while (std::getline (in, line))
            {
                const bool complete = ! in.eof();   // the last line of a torn append has no newline
                if (! complete || line.size() < 10 || line[8] != ' ') { if (! line.empty()) rep.journalDamaged = true; break; }
                const std::string text = line.substr (9);
                char crc[16];
                std::snprintf (crc, sizeof crc, "%08x", crc32 (text.data(), text.size()));
                if (line.compare (0, 8, crc) != 0) { rep.journalDamaged = true; break; }
                auto v = json::parse (text);
                if (! v) { rep.journalDamaged = true; break; }
                const auto seq = (std::uint64_t) (*v)["seq"].asNumber();
                if (seq <= base) continue;   // already in the snapshot
                apply (*v);
                opSeq = std::max (opSeq, seq);
                ++rep.journalOpsReplayed;
            }
        }
        return {};
    }

    void reconcile (OpenReport& rep)
    {
        std::error_code ec;
        // Index entries whose file is gone or changed size.
        for (auto it = entries.begin(); it != entries.end();)
        {
            const auto& e = it->second;
            const auto st = fs::symlink_status (e.file, ec);
            const bool ok = fs::is_regular_file (st) && fs::file_size (e.file, ec) == e.bytes && ! ec;
            if (ok) { ++it; continue; }
            if (fs::exists (st) && e.area == CacheArea::cache) (void) removeInside (e.file, rendersDir);
            if (fs::exists (st) && e.area == CacheArea::kept) rep.unindexedKeptFiles.push_back (e.file);
            ++rep.missingFilesDropped;
            it = entries.erase (it);
        }
        // Staging leftovers (renders interrupted before they were moved into place).
        if (fs::is_symlink (fs::symlink_status (stagingDir, ec))) rep.ignored.push_back (stagingDir);
        else if (fs::is_directory (stagingDir, ec))
            for (auto& f : fs::directory_iterator (stagingDir, ec))
            {
                if (fs::is_regular_file (f.symlink_status (ec)) && removeInside (f.path(), stagingDir)) ++rep.stagingFilesRemoved;
                else rep.ignored.push_back (f.path());
            }
        // Cache-area files with no entry (moved into place, then a crash before indexing).
        std::set<fs::path> indexed;
        for (const auto& [key, e] : entries) indexed.insert (e.file.lexically_normal());
        for (auto& shard : fs::directory_iterator (rendersDir, ec))
        {
            const auto name = pathToUtf8 (shard.path().filename());
            if (name == ".staging") continue;
            if (! isShardName (name) || ! fs::is_directory (shard.symlink_status (ec))) { rep.ignored.push_back (shard.path()); continue; }
            for (auto& f : fs::directory_iterator (shard.path(), ec))
            {
                const auto fname = pathToUtf8 (f.path().filename());
                if (! fs::is_regular_file (f.symlink_status (ec)) || ! isCacheFileName (fname)) { rep.ignored.push_back (f.path()); continue; }
                if (indexed.count (f.path().lexically_normal())) continue;
                if (removeInside (f.path(), rendersDir)) ++rep.orphanFilesRemoved;
            }
        }
        // Kept files without an entry are reported, never deleted (D-10).
        for (auto& f : fs::directory_iterator (cfg.keptRoot, ec))
            if (fs::is_regular_file (f.symlink_status (ec)) && ! indexed.count (f.path().lexically_normal()))
                rep.unindexedKeptFiles.push_back (f.path());
    }
};

RenderCache::RenderCache (RenderCacheConfig c) : cfg_ (std::move (c)), d_ (std::make_unique<Impl>()) {}

RenderCache::~RenderCache()
{
    std::lock_guard lk (d_->m);
    if (d_->cfg.compactOnClose) (void) d_->compact();
    if (d_->journal) std::fclose (d_->journal);
}

Result<std::unique_ptr<RenderCache>> RenderCache::open (RenderCacheConfig cfg, OpenReport* report)
{
    OpenReport local;
    OpenReport& rep = report ? *report : local;
    rep = {};
    if (cfg.cacheRoot.empty() || cfg.keptRoot.empty()) return Error { Errc::invalidPlan, "render cache: cache and kept folders are required" };
    if (cfg.indexDir.empty()) cfg.indexDir = cfg.cacheRoot / "index";
    std::error_code ec;
    // Checked before anything is created, so a refused configuration writes nothing.
    auto renders = fs::weakly_canonical (cfg.cacheRoot / "Renders", ec);
    auto kept = fs::weakly_canonical (cfg.keptRoot, ec);
    const auto rules = guardRules();
    if (pathWithin (kept, renders, rules) || pathWithin (renders, kept, rules))
        return Error { Errc::invalidPlan, "render cache: the kept folder and the cache's Renders folder must be separate" };
    for (const auto& lib : cfg.libraryRoots)
    {
        const auto l = fs::weakly_canonical (lib, ec);
        for (const auto& p : { renders, kept, fs::weakly_canonical (cfg.indexDir, ec) })
            if (pathWithin (p, l, rules) || pathWithin (l, p, rules))
                return Error { Errc::destinationInsideLibrary, "render cache folder " + pathToUtf8 (p) + " overlaps the library " + pathToUtf8 (l) };
    }
    for (const auto& dir : { cfg.cacheRoot / "Renders" / ".staging", cfg.keptRoot, cfg.indexDir })
    {
        fs::create_directories (dir, ec);
        if (ec) return Error { errcFromErrno (ec.value()), "create " + pathToUtf8 (dir) + ": " + ec.message() };
    }
    renders = fs::weakly_canonical (cfg.cacheRoot / "Renders");
    kept = fs::weakly_canonical (cfg.keptRoot);

    std::unique_ptr<RenderCache> rc (new RenderCache (cfg));
    auto& d = *rc->d_;
    d.cfg = cfg;
    d.rendersDir = renders;
    d.cfg.keptRoot = kept;
    rc->cfg_.keptRoot = kept;
    d.stagingDir = renders / ".staging";
    d.snapshotPath = cfg.indexDir / "render-cache.snapshot.json";
    d.journalPath = cfg.indexDir / "render-cache.journal";
    if (auto s = d.load (rep); ! s.ok()) return s;
    d.reconcile (rep);
    if (cfg.dropExportJobPinsOnOpen)
        for (auto& [key, e] : d.entries)
            for (auto it = e.pins.begin(); it != e.pins.end();)
            {
                if (it->kind == PinOwner::Kind::exportJob) { it = e.pins.erase (it); ++rep.staleJobPinsDropped; }
                else ++it;
            }
    // A clean base: the reconciled state as the snapshot, an empty journal.
    {
        std::lock_guard lk (d.m);
        if (auto s = d.compact(); ! s.ok()) return s;
        (void) d.enforce (false);
    }
    return rc;
}

Result<CacheEntry> RenderCache::acquire (const RenderKey& key, CacheArea area, const PinOwner& owner, const RenderFn& render,
                                         const std::string& container, const std::string& displayName)
{
    auto& d = *d_;
    const std::string id = renderKeyId (key);
    const auto slot = Impl::k (area, id);
    std::unique_lock lk (d.m);
    std::optional<CacheEntry> copyFrom;
    while (true)
    {
        auto hit = d.entries.find (slot);
        if (hit == d.entries.end() && area == CacheArea::cache) hit = d.entries.find (Impl::k (CacheArea::kept, id));
        if (hit != d.entries.end())
        {
            if (! hit->second.pins.count (owner))
                if (auto s = d.pinOp ("pin", hit->second, owner); ! s.ok()) return s;
            d.touch (hit->second);
            return hit->second;
        }
        if (d.inflight.count (slot)) { d.cv.wait (lk); continue; }
        d.inflight.insert (slot);
        if (area == CacheArea::kept)
            if (auto c = d.entries.find (Impl::k (CacheArea::cache, id)); c != d.entries.end())
            {
                copyFrom = c->second;
                ++d.busy[c->first];   // not evicted while it is copied
            }
        break;
    }
    lk.unlock();

    const fs::path staging = d.stagingDir / (id + "-" + newUuid() + ".part");
    Status st;
    if (copyFrom)
    {
        std::error_code ec;
        fs::copy_file (copyFrom->file, staging, ec);
        if (ec) st = Status::failure (Errc::ioError, "copy into the kept area: " + ec.message());
    }
    else if (! render)
        st = Status::failure (Errc::renderUnavailable, "no renderer for a missing render");
    else
        st = render (staging);
    Result<std::pair<std::uint64_t, std::string>> h = st.ok() ? hashFile (staging) : Result<std::pair<std::uint64_t, std::string>> (st);
    if (h && copyFrom && h->second != copyFrom->outputSha256)
        h = Error { Errc::renderFailed, "cached render changed on disk (hash differs)" };
    if (h) st = syncPath (staging);

    CacheEntry e;
    e.id = id;
    e.key = key;
    e.area = area;
    e.createdAt = nowIso();
    e.displayName = displayName;
    if (h && st.ok())
    {
        e.bytes = h->first;
        e.outputSha256 = h->second;
        std::string ext = container.empty() ? "wav" : container;
        if (area == CacheArea::cache)
            e.relPath = id.substr (0, 2) + "/" + id + "." + ext;
        else
        {
            auto rules = NameRules::forFs (TargetFs::apfs);
            const auto clean = sanitiseComponent (displayName.empty() ? std::string ("render") : displayName, rules).text;
            std::size_t hexLen = 8;
            do
            {
                e.relPath = fitComponent (clean, "_" + id.substr (0, hexLen), "." + ext, rules);
                hexLen += 8;
            } while (fs::exists (d.areaRoot (area) / utf8ToPath (e.relPath)) && hexLen <= id.size());
        }
        e.file = d.areaRoot (area) / utf8ToPath (e.relPath);
        std::error_code ec;
        fs::create_directories (e.file.parent_path(), ec);
        if (fs::exists (e.file)) st = Status::failure (Errc::destinationExists, "exists: " + pathToUtf8 (e.file));
        else
        {
            fs::rename (staging, e.file, ec);
            if (ec) st = Status::failure (Errc::ioError, "move render into place: " + ec.message());
            else (void) syncPath (e.file.parent_path());
        }
    }
    else if (! h)
        st = h.status();

    lk.lock();
    d.inflight.erase (slot);
    if (copyFrom) if (--d.busy[Impl::k (CacheArea::cache, id)] <= 0) d.busy.erase (Impl::k (CacheArea::cache, id));
    d.cv.notify_all();
    if (! st.ok())
    {
        std::error_code ec;
        fs::remove (staging, ec);
        return st;
    }
    if (auto s = d.putEntry (e); ! s.ok()) return s;
    auto& stored = d.entries[slot];
    if (auto s = d.pinOp ("pin", stored, owner); ! s.ok()) return s;
    d.touch (stored);
    const CacheEntry result = stored;
    if (area == CacheArea::cache) (void) d.enforce (false);
    return result;
}

std::optional<CacheEntry> RenderCache::find (const RenderKey& key)
{
    std::lock_guard lk (d_->m);
    const auto id = renderKeyId (key);
    for (auto a : { CacheArea::cache, CacheArea::kept })
        if (auto it = d_->entries.find (Impl::k (a, id)); it != d_->entries.end())
        {
            d_->touch (it->second);
            return it->second;
        }
    return std::nullopt;
}

Status RenderCache::release (const RenderKey& key, const PinOwner& owner)
{
    std::lock_guard lk (d_->m);
    const auto id = renderKeyId (key);
    for (auto a : { CacheArea::cache, CacheArea::kept })
        if (auto it = d_->entries.find (Impl::k (a, id)); it != d_->entries.end() && it->second.pins.count (owner))
            return d_->pinOp ("unpin", it->second, owner);
    return {};
}

std::size_t RenderCache::releaseOwner (const PinOwner& owner)
{
    std::lock_guard lk (d_->m);
    std::vector<CacheEntry> pinned;
    for (const auto& [key, e] : d_->entries) if (e.pins.count (owner)) pinned.push_back (e);
    for (const auto& e : pinned) (void) d_->pinOp ("unpin", e, owner);
    return pinned.size();
}

EvictionReport RenderCache::enforceBudget()
{
    std::lock_guard lk (d_->m);
    return d_->enforce (false);
}

EvictionReport RenderCache::clearCacheArea()
{
    std::lock_guard lk (d_->m);
    return d_->enforce (true);
}

KeptCleanupPlan RenderCache::planKeptCleanup (const std::vector<std::string>& ids) const
{
    std::lock_guard lk (d_->m);
    KeptCleanupPlan plan;
    for (const auto& id : ids)
        if (auto it = d_->entries.find (Impl::k (CacheArea::kept, id)); it != d_->entries.end())
        {
            plan.items.push_back ({ id, it->second.file, it->second.bytes, it->second.displayName, it->second.createdAt });
            plan.bytes += it->second.bytes;
        }
    return plan;
}

Result<std::size_t> RenderCache::removeKept (const KeptCleanupPlan& plan)
{
    std::lock_guard lk (d_->m);
    std::size_t removed = 0;
    for (const auto& item : plan.items)
    {
        auto it = d_->entries.find (Impl::k (CacheArea::kept, item.id));
        if (it == d_->entries.end() || it->second.file != item.file || it->second.bytes != item.bytes) continue;
        std::error_code ec;
        if (fs::file_size (item.file, ec) != item.bytes || ec) continue;   // changed since it was listed
        const CacheEntry copy = it->second;
        if (auto s = d_->dropEntry (copy); ! s.ok()) return s;
        if (d_->removeInside (copy.file, d_->cfg.keptRoot)) ++removed;
    }
    return removed;
}

CacheStats RenderCache::stats() const
{
    std::lock_guard lk (d_->m);
    CacheStats s;
    for (const auto& [key, e] : d_->entries)
    {
        if (e.area == CacheArea::cache) { ++s.cacheEntries; s.cacheBytes += e.bytes; }
        else { ++s.keptEntries; s.keptBytes += e.bytes; }
        if (! e.pins.empty()) { ++s.pinnedEntries; s.pinnedBytes += e.bytes; }
    }
    return s;
}

Status RenderCache::compact()
{
    std::lock_guard lk (d_->m);
    return d_->compact();
}

} // namespace sv::exp
