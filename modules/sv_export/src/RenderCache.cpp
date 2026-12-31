#include "sv/export/RenderCache.h"
#include "sv/export/Exporter.h"     // pathWithin
#include "sv/export/NameRules.h"
#include "sv/export/ZipWriter.h"    // crc32

#include "sv/core/Hash.h"
#include "sv/core/Json.h"
#include "sv/core/Util.h"

#include <algorithm>
#include <condition_variable>
#include <map>
#include <mutex>
#include <set>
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

Result<void> syncPath (const fs::path& p)
{
#if defined(_WIN32)
    (void) p;
    return {};
#else
    const int fd = ::open (p.c_str(), O_RDONLY);
    if (fd < 0) return fail (errcFromErrno (errno), "open " + pathToUtf8 (p));
    const int r = ::fsync (fd);
    const int e = errno;
    ::close (fd);
    if (r != 0 && e != EINVAL) return fail (errcFromErrno (e), "sync " + pathToUtf8 (p));
    return {};
#endif
}

Result<std::pair<std::uint64_t, std::string>> hashFile (const fs::path& p)
{
    std::ifstream in (p, std::ios::binary);
    if (! in) return Error { errc::renderFailed, "render produced no file: " + pathToUtf8 (p) };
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
    if (in.bad()) return Error { errc::ioError, "read " + pathToUtf8 (p) };
    const auto d = sha.digest();
    return std::pair<std::uint64_t, std::string> { n, toHex (d.data(), d.size()) };
}

json::Value keyJson (const RenderKey& k)
{
    json::Value v = json::Value::object();
    v.set ("sourcePcmHash", k.sourcePcmHash);
    v.set ("recipeHash", k.recipeHash);
    v.set ("settingsHash", k.settingsHash);
    v.set ("rendererVersion", k.rendererVersion);
    return v;
}

RenderKey keyFromJson (const json::Value& v)
{
    return { v["sourcePcmHash"].asString(), v["recipeHash"].asString(), v["settingsHash"].asString(), v["rendererVersion"].asString() };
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

/** The store's own record of an entry; CacheEntry (C6) is its public view. */
struct Record
{
    std::string id;                    // renderKeyDigest(key)
    RenderKey key;
    CacheArea area = CacheArea::cache;
    fs::path file;                     // absolute
    std::string relPath;               // relative to the area's folder ('/'-separated)
    std::uint64_t bytes = 0;
    std::string outputSha256;
    std::string createdAt;
    std::string lastUsedAt;            // wall-clock time of the last use the index knows (persisted in the snapshot)
    std::uint64_t lastUse = 0;         // logical clock (LRU order)
    std::set<PinOwner> pins;
    std::optional<contracts::ItemRef> subject;   // what it was rendered for (setSubject); journaled
};

const char* subjectKindName (contracts::ItemRef::Kind k) { return k == contracts::ItemRef::Kind::virtualSample ? "virtual" : "original"; }

std::optional<contracts::ItemRef> subjectFromJson (const json::Value& v)
{
    const auto& kind = v["kind"].asString();
    if (kind != "original" && kind != "virtual") return std::nullopt;
    const auto id = (std::int64_t) v["id"].asNumber (-1);
    if (id <= 0) return std::nullopt;
    return contracts::ItemRef { kind == "virtual" ? contracts::ItemRef::Kind::virtualSample : contracts::ItemRef::Kind::sample, id };
}

json::Value subjectJson (const contracts::ItemRef& s)
{
    json::Value v = json::Value::object();
    v.set ("kind", std::string (subjectKindName (s.kind)));
    v.set ("id", s.id);
    return v;
}

CacheEntry toEntry (const Record& r)
{
    return { r.id, r.key, r.area, r.file, r.bytes, r.outputSha256, std::vector<PinOwner> (r.pins.begin(), r.pins.end()) };
}

struct RenderCache::Impl
{
    RenderCacheConfig cfg;
    fs::path rendersDir, stagingDir, snapshotPath, journalPath;
    mutable std::mutex m;
    std::condition_variable cv;
    std::map<std::pair<int, std::string>, Record> entries;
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
            Record e;
            if (it != entries.end()) { e.pins = it->second.pins; e.subject = it->second.subject; }
            e.id = id;
            e.key = keyFromJson (op["key"]);
            e.area = area;
            e.relPath = op["rel"].asString();
            e.file = areaRoot (area) / utf8ToPath (e.relPath);
            e.bytes = (std::uint64_t) op["bytes"].asNumber();
            e.outputSha256 = op["sha256"].asString();
            e.createdAt = op["created"].asString();
            e.lastUsedAt = e.createdAt;
            e.lastUse = ++clock;
            entries[k (area, id)] = std::move (e);
        }
        else if (kind == "subject")
        {
            if (it != entries.end() && ! it->second.subject) it->second.subject = subjectFromJson (op["subject"]);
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

    Result<void> append (json::Value op, bool sync)
    {
        op.set ("seq", (std::int64_t) ++opSeq);
        apply (op);
        const std::string text = json::write (op);
        char crc[16];
        std::snprintf (crc, sizeof crc, "%08x", crc32 (text.data(), text.size()));
        const std::string line = std::string (crc) + ' ' + text + '\n';
        if (! journal) return fail (errc::ioError, "render cache journal is not open");
        if (std::fwrite (line.data(), 1, line.size(), journal) != line.size() || std::fflush (journal) != 0)
            return fail (errcFromErrno (errno), "write render cache journal");
#if !defined(_WIN32)
        if (sync && ::fsync (fileno (journal)) != 0) return fail (errcFromErrno (errno), "sync render cache journal");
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

    Result<void> putEntry (const Record& e)
    {
        auto v = op ("put", e.area, e.id);
        v.set ("key", keyJson (e.key));
        v.set ("rel", e.relPath);
        v.set ("bytes", (std::int64_t) e.bytes);
        v.set ("sha256", e.outputSha256);
        v.set ("created", e.createdAt);
        return append (std::move (v), true);
    }

    Result<void> pinOp (const char* kind, const Record& e, const PinOwner& o)
    {
        auto v = op (kind, e.area, e.id);
        v.set ("owner_kind", ownerKindName (o.kind));
        v.set ("owner_ref", o.ref);
        return append (std::move (v), false);   // pins are rebuilt by their owners; no fsync per pin
    }

    Result<void> dropEntry (const Record& e) { return append (op ("drop", e.area, e.id), false); }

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

    /** Removes a staging directory: its regular files and links one by one (never a link's target),
     *  then the directory if it is empty. Anything else is left and listed. Returns the files removed. */
    std::size_t removeStagingDir (const fs::path& dir, std::vector<fs::path>* ignored)
    {
        std::error_code ec;
        std::size_t n = 0;
        if (fs::is_symlink (fs::symlink_status (dir, ec)) || ! fs::is_directory (dir, ec)) { if (ignored) ignored->push_back (dir); return 0; }
        std::vector<fs::path> children;
        for (auto& f : fs::directory_iterator (dir, ec)) children.push_back (f.path());
        for (const auto& f : children)
        {
            const auto st = fs::symlink_status (f, ec);
            if ((fs::is_regular_file (st) || fs::is_symlink (st)) && removeInside (f, stagingDir)) ++n;
            else if (ignored) ignored->push_back (f);
        }
        fs::remove (dir, ec);   // only succeeds if it is empty
        return n;
    }

    Result<void> compact()
    {
        json::Value snap = json::Value::object();
        snap.set ("format", renderCacheIndexFormat);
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
            v.set ("created", e.createdAt);
            v.set ("last_use", (std::int64_t) e.lastUse);
            v.set ("last_used_at", e.lastUsedAt);
            if (e.subject) v.set ("subject", subjectJson (*e.subject));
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
            if (! out) return fail (errc::ioError, "write render cache snapshot");
        }
        if (auto s = syncPath (tmp); ! s.ok()) return s;
        std::error_code ec;
        fs::rename (tmp, snapshotPath, ec);   // replaces atomically
        if (ec) return fail (errc::ioError, "replace render cache snapshot: " + ec.message());
        (void) syncPath (snapshotPath.parent_path());
        // The snapshot now holds every operation up to opSeq; a journal replayed later skips them by seq.
        if (journal) std::fclose (journal);
        journal = openC (journalPath, "wb");
        if (journal) { std::fclose (journal); (void) syncPath (journalPath); }
        journal = openC (journalPath, "ab");
        opsSinceCompact = 0;
        return journal ? Result<void> {} : fail (errc::ioError, "reopen render cache journal");
    }

    /** Known to be gone; a question the system cannot answer (no permission, a drive that does not respond) is no answer. */
    static bool fileGone (const Record& e) { std::error_code ec; return fs::symlink_status (e.file, ec).type() == fs::file_type::not_found; }

    void touch (Record& e) { e.lastUse = ++clock; e.lastUsedAt = nowIso(); }

    EvictionReport enforce (bool everything)
    {
        EvictionReport r;
        std::uint64_t cacheBytes = 0;
        for (const auto& [key, e] : entries)
            if (e.area == CacheArea::cache) cacheBytes += e.bytes;
        std::vector<Record*> candidates;
        for (auto& [key, e] : entries)
        {
            if (e.area != CacheArea::cache) continue;
            if (! e.pins.empty() || busy.count (key)) { r.pinnedBytes += e.bytes; continue; }
            candidates.push_back (&e);
        }
        std::sort (candidates.begin(), candidates.end(), [] (const Record* a, const Record* b)
                   { return a->lastUse != b->lastUse ? a->lastUse < b->lastUse : a->id < b->id; });
        for (auto* e : candidates)
        {
            if (! everything && cacheBytes <= cfg.budgetBytes) break;
            const Record copy = *e;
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

    Result<void> load (OpenReport& rep)
    {
        if (fs::exists (snapshotPath))
        {
            std::ifstream in (snapshotPath, std::ios::binary);
            std::stringstream ss;
            ss << in.rdbuf();
            auto snap = json::parse (ss.str());
            if (! snap || (*snap)["format"].asString() != renderCacheIndexFormat)
                rep.journalDamaged = true;   // treated like damage: start from the disk
            else
            {
                opSeq = (std::uint64_t) (*snap)["seq"].asNumber();
                for (const auto& v : (*snap)["entries"].items())
                {
                    CacheArea area;
                    if (! parseArea (v["area"].asString(), area)) continue;
                    Record e;
                    e.id = v["id"].asString();
                    e.key = keyFromJson (v["key"]);
                    e.area = area;
                    e.relPath = v["rel"].asString();
                    e.file = areaRoot (area) / utf8ToPath (e.relPath);
                    e.bytes = (std::uint64_t) v["bytes"].asNumber();
                    e.outputSha256 = v["sha256"].asString();
                    e.createdAt = v["created"].asString();
                    e.lastUse = (std::uint64_t) v["last_use"].asNumber();
                    e.lastUsedAt = v["last_used_at"].asString().empty() ? e.createdAt : v["last_used_at"].asString();
                    e.subject = subjectFromJson (v["subject"]);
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
        // Staging leftovers (renders interrupted before they were moved into place): one directory per
        // request; its files are removed one by one, then the empty directory.
        if (fs::is_symlink (fs::symlink_status (stagingDir, ec))) rep.ignored.push_back (stagingDir);
        else if (fs::is_directory (stagingDir, ec))
            for (auto& f : fs::directory_iterator (stagingDir, ec))
            {
                const auto st = f.symlink_status (ec);
                if (fs::is_regular_file (st)) { if (removeInside (f.path(), stagingDir)) ++rep.stagingFilesRemoved; }
                else if (fs::is_directory (st)) rep.stagingFilesRemoved += removeStagingDir (f.path(), &rep.ignored);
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
    if (cfg.cacheRoot.empty() || cfg.keptRoot.empty()) return fail (errc::invalidConfiguration, "render cache: cache and kept folders are required");
    if (cfg.indexDir.empty()) cfg.indexDir = cfg.cacheRoot / "index";
    std::error_code ec;
    // Checked before anything is created, so a refused configuration writes nothing.
    auto renders = fs::weakly_canonical (cfg.cacheRoot / "Renders", ec);
    auto kept = fs::weakly_canonical (cfg.keptRoot, ec);
    const auto rules = guardRules();
    if (pathWithin (kept, renders, rules) || pathWithin (renders, kept, rules))
        return fail (errc::invalidConfiguration, "render cache: the kept folder and the cache's Renders folder must be separate");
    for (const auto& lib : cfg.libraryRoots)
    {
        const auto l = fs::weakly_canonical (lib, ec);
        for (const auto& p : { renders, kept, fs::weakly_canonical (cfg.indexDir, ec) })
            if (pathWithin (p, l, rules) || pathWithin (l, p, rules))
                return Error { errc::insideLibrary, "render cache folder " + pathToUtf8 (p) + " overlaps the library " + pathToUtf8 (l) };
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
    if (auto s = d.load (rep); ! s.ok()) return s.error();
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
        if (auto s = d.compact(); ! s.ok()) return s.error();
        (void) d.enforce (false);
    }
    return rc;
}

Result<CacheEntry> RenderCache::acquire (const RenderKey& key, CacheArea area, const PinOwner& owner, const RenderInto& render)
{
    auto& d = *d_;
    const std::string id = contracts::renderKeyDigest (key);
    const auto slot = Impl::k (area, id);
    std::unique_lock lk (d.m);
    std::optional<Record> copyFrom;
    std::set<PinOwner> projects;             // of an entry whose file is gone: they still want the render
    while (true)
    {
        // Review 13, ruling 2: a file somebody took away while the app runs is not there, whatever the index says (the next start would drop
        // its entry). It is made again, by this key's own render function.
        if (auto gone = d.entries.find (slot); gone != d.entries.end() && ! d.busy.count (slot) && d.fileGone (gone->second)
            && (area == CacheArea::cache || fs::exists (d.cfg.keptRoot)))       // a Rendered folder on a drive that is away keeps its entries
        {
            const Record copy = gone->second;
            for (const auto& p : copy.pins) if (p.kind == PinOwner::Kind::packProject) projects.insert (p);
            if (auto s = d.dropEntry (copy); ! s.ok()) return s.error();
        }
        auto hit = d.entries.find (slot);
        if (hit == d.entries.end() && area == CacheArea::cache)
            if (hit = d.entries.find (Impl::k (CacheArea::kept, id)); hit != d.entries.end() && d.fileGone (hit->second)) hit = d.entries.end();
        if (hit != d.entries.end())
        {
            if (! hit->second.pins.count (owner))
                if (auto s = d.pinOp ("pin", hit->second, owner); ! s.ok()) return s.error();
            d.touch (hit->second);
            return toEntry (hit->second);
        }
        if (d.inflight.count (slot)) { d.cv.wait (lk); continue; }
        d.inflight.insert (slot);
        if (area == CacheArea::kept)
            if (auto c = d.entries.find (Impl::k (CacheArea::cache, id)); c != d.entries.end() && ! d.fileGone (c->second))
            {
                copyFrom = c->second;
                ++d.busy[c->first];   // not evicted while it is copied
            }
        break;
    }
    lk.unlock();

    // A fresh, empty staging directory for this request (C6), inside the store's own area. Its name is
    // short on purpose: the renderer writes "<key digest>.<format>" (68 characters) inside it, and
    // Windows programs without a long-path manifest cannot open a path over 260 characters (MAX_PATH).
    // "<first 8 of the digest>-<last 12 of a UUID>" keeps the deepest path the cache asks a renderer to
    // write at about 107 characters below the cache folder (the full digest and UUID made it 187).
    // create_directory reports false without an error when the name exists; that name is not reused.
    fs::path stagingDir;
    fs::path staged;   // the file to move into place
    std::string ext;
    Result<void> st;
    std::error_code ec;
    fs::create_directories (d.stagingDir, ec);        // it goes too when somebody empties the cache folder
    for (int attempt = 0; attempt < 4; ++attempt)
    {
        const auto uuid = newUuid();
        stagingDir = d.stagingDir / (id.substr (0, 8) + "-" + uuid.substr (uuid.size() - 12));
        if (fs::create_directory (stagingDir, ec) || ec) break;
        stagingDir.clear();   // it existed: not ours
    }
    if (ec) st = fail (errc::ioError, "create staging directory: " + ec.message());
    else if (stagingDir.empty()) st = fail (errc::ioError, "create staging directory: every name tried already exists");
    else if (copyFrom)
    {
        ext = pathToUtf8 (copyFrom->file.extension());
        staged = stagingDir / utf8ToPath (id + ext);
        fs::copy_file (copyFrom->file, staged, ec);
        if (ec) st = fail (errc::ioError, "copy into the kept area: " + ec.message());
    }
    else if (! render)
        st = fail (errc::renderUnavailable, "no render function for a render that is not stored");
    else
    {
        // A render function that throws must not leave this key marked in flight (later requests for it
        // would wait for ever) or its staging directory behind: the exception becomes this request's error.
        Result<RenderResult> r = fail (errc::renderFailed, "the render function returned nothing");
        try { r = render (stagingDir); }
        catch (const std::exception& x) { r = fail (errc::renderFailed, std::string ("the render function threw: ") + x.what()); }
        catch (...) { r = fail (errc::renderFailed, "the render function threw a non-standard exception"); }
        if (! r) st = r.error();   // the render function's own error, unchanged
        else if (r->key != key)
            st = fail (errc::renderMismatch, "the render's key differs from the requested key");
        else if (fs::weakly_canonical (r->file.parent_path(), ec) != fs::weakly_canonical (stagingDir, ec)   // resolved on both sides
                 || ! fs::is_regular_file (fs::symlink_status (r->file, ec)))
            st = fail (errc::renderMismatch, "the render's file is not a regular file in the staging directory: " + pathToUtf8 (r->file));
        else
        {
            staged = r->file;
            ext = pathToUtf8 (staged.extension());
            for (auto& ch : ext) if (ch >= 'A' && ch <= 'Z') ch = (char) (ch - 'A' + 'a');
            if (ext.size() < 2 || ext.size() > 9 || ! std::all_of (ext.begin() + 1, ext.end(), [] (char ch) { return (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9'); }))
                st = fail (errc::renderMismatch, "the render's file has no usable extension: " + pathToUtf8 (r->file));
            else
            {
                auto h = hashFile (staged);
                if (! h) st = h.error();
                else if (h->second != r->outputSha256)
                    st = fail (errc::renderMismatch, "the render's file does not match its outputSha256");
            }
        }
    }

    Record e;
    e.id = id;
    e.key = key;
    e.area = area;
    e.createdAt = nowIso();
    if (st.ok())
    {
        auto h = hashFile (staged);
        if (! h) st = h.error();
        else if (copyFrom && h->second != copyFrom->outputSha256)
            st = fail (errc::ioError, "the cached render changed on disk (its SHA-256 differs)");
        else
        {
            e.bytes = h->first;
            e.outputSha256 = h->second;
            st = syncPath (staged);
        }
    }
    if (st.ok())
    {
        e.relPath = area == CacheArea::cache ? id.substr (0, 2) + "/" + id + ext : id + ext;
        e.file = d.areaRoot (area) / utf8ToPath (e.relPath);
        fs::create_directories (e.file.parent_path(), ec);
        if (fs::exists (fs::symlink_status (e.file, ec))) st = fail (errc::ioError, "already exists: " + pathToUtf8 (e.file));
        else
        {
            fs::rename (staged, e.file, ec);
            if (ec) st = fail (errc::ioError, "move render into place: " + ec.message());
            else (void) syncPath (e.file.parent_path());
        }
    }
    (void) d.removeStagingDir (stagingDir, nullptr);

    lk.lock();
    d.inflight.erase (slot);
    if (copyFrom) if (--d.busy[Impl::k (CacheArea::cache, id)] <= 0) d.busy.erase (Impl::k (CacheArea::cache, id));
    d.cv.notify_all();
    if (! st.ok()) return st.error();
    if (auto s = d.putEntry (e); ! s.ok()) return s.error();
    auto& stored = d.entries[slot];
    if (auto s = d.pinOp ("pin", stored, owner); ! s.ok()) return s.error();
    for (const auto& p : projects) if (! stored.pins.count (p)) (void) d.pinOp ("pin", stored, p);
    d.touch (stored);
    const CacheEntry result = toEntry (stored);
    if (area == CacheArea::cache) (void) d.enforce (false);
    return result;
}

std::optional<CacheEntry> RenderCache::find (const RenderKey& key)
{
    std::lock_guard lk (d_->m);
    const auto id = contracts::renderKeyDigest (key);
    for (auto a : { CacheArea::cache, CacheArea::kept })
        if (auto it = d_->entries.find (Impl::k (a, id)); it != d_->entries.end() && ! d_->fileGone (it->second))
        {
            d_->touch (it->second);
            return toEntry (it->second);
        }
    return std::nullopt;
}

std::vector<CacheEntry> RenderCache::otherVersions (const RenderKey& key) const
{
    std::lock_guard lk (d_->m);
    std::vector<CacheEntry> out;
    for (const auto& [slot, e] : d_->entries)
        if (e.key.sourcePcmHash == key.sourcePcmHash && e.key.recipeHash == key.recipeHash && e.key.settingsHash == key.settingsHash
            && e.key.rendererVersion != key.rendererVersion)
            out.push_back (toEntry (e));
    std::sort (out.begin(), out.end(), [] (const CacheEntry& a, const CacheEntry& b)
               { return a.key.rendererVersion != b.key.rendererVersion ? a.key.rendererVersion < b.key.rendererVersion : a.area < b.area; });
    return out;
}

Result<void> RenderCache::release (const RenderKey& key, const PinOwner& owner)
{
    std::lock_guard lk (d_->m);
    const auto id = contracts::renderKeyDigest (key);
    for (auto a : { CacheArea::cache, CacheArea::kept })
        if (auto it = d_->entries.find (Impl::k (a, id)); it != d_->entries.end() && it->second.pins.count (owner))
            return d_->pinOp ("unpin", it->second, owner);
    return fail (errc::notFound, "no pin of '" + owner.ref + "' on render " + id);
}

std::size_t RenderCache::releaseOwner (const PinOwner& owner)
{
    std::lock_guard lk (d_->m);
    std::vector<Record> pinned;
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
            plan.items.push_back ({ id, it->second.file, it->second.bytes });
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
        const Record copy = it->second;
        if (auto s = d_->dropEntry (copy); ! s.ok()) return s.error();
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

Result<void> RenderCache::setSubject (const RenderKey& key, const contracts::ItemRef& subject)
{
    if (subject.id <= 0) return fail (errc::invalidArgument, "a subject needs a positive id");
    std::lock_guard lk (d_->m);
    const std::string id = contracts::renderKeyDigest (key);
    bool found = false;
    for (auto area : { CacheArea::cache, CacheArea::kept })
    {
        auto it = d_->entries.find (Impl::k (area, id));
        if (it == d_->entries.end()) continue;
        found = true;
        if (it->second.subject) continue;   // the first subject recorded is kept
        auto v = Impl::op ("subject", area, id);
        v.set ("subject", subjectJson (subject));
        if (auto s = d_->append (std::move (v), false); ! s.ok()) return s;
    }
    return found ? Result<void> {} : fail (errc::notFound, "no render cache entry for this key");
}

std::vector<IndexedEntry> RenderCache::indexed() const
{
    std::lock_guard lk (d_->m);
    std::vector<IndexedEntry> out;
    out.reserve (d_->entries.size());
    for (const auto& [key, e] : d_->entries) out.push_back ({ toEntry (e), e.subject, e.createdAt, e.lastUsedAt });
    return out;
}

Result<void> RenderCache::compact()
{
    std::lock_guard lk (d_->m);
    return d_->compact();
}

} // namespace sv::exp
