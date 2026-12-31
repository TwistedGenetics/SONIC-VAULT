// Similarity in the integrated application (Stream E). See LibrarySimilarity.h for what it does and claims.
#include "sv/similarity_service/LibrarySimilarity.h"

#include "sv/audio_io/PcmReader.h"
#include "sv/contracts/PcmAccess.h"
#include "sv/core/Log.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include "sv/library/SamplePaths.h"
#include "sv/similarity/PitchInvariant.h"
#include "sv/similarity/PitchVariant.h"
#include "sv/similarity/SimilarityFeatures.h"
#include "sv/similarity/SpectralSummary.h"
#include "sv/similarity/VectorIndex.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <list>
#include <map>
#include <mutex>
#include <shared_mutex>
#include <thread>
#include <unordered_map>
#include <unordered_set>

#if defined(__APPLE__)
#include <pthread.h>
#include <sys/qos.h>
#elif defined(__linux__)
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace sv::similarity::service {

namespace {

constexpr ModeInfo modes[] = {
    { CompareBy::spectral, "spectral", SpectralSummary::method, SpectralSummary::dimension, "Spectral",
      "Spectral shape: the average level and movement of 33 frequency bands. A DSP measurement, not an AI model." },
    { CompareBy::pitchIndependent, "pitch_invariant", PitchInvariantSummary::method, PitchInvariantSummary::dimension, "Pitch-independent",
      "The pattern of the spectrum whatever the pitch, and the loudness shape over time. A DSP measurement, not an AI model." },
};
constexpr int modeCount = 2;

struct HashKey
{
    std::size_t operator() (const Hash128& h) const noexcept
    {
        std::uint64_t v = 0;
        std::memcpy (&v, h.bytes.data(), sizeof v);
        return (std::size_t) v;
    }
};

Hash128 hashOf (const std::vector<std::uint8_t>& b)
{
    Hash128 h;
    if (b.size() == 16)
        std::memcpy (h.bytes.data(), b.data(), 16);
    return h;
}

bool before (const Hash128& a, const Hash128& b) { return std::memcmp (a.bytes.data(), b.bytes.data(), 16) < 0; }

/** Float16 rows as stored (little-endian halves; every platform the app runs on is little-endian). */
std::vector<std::uint8_t> halfBlob (const std::vector<float>& v)
{
    std::vector<std::uint16_t> h (v.size());
    floatToHalf (v.data(), h.data(), v.size());
    std::vector<std::uint8_t> out (h.size() * 2);
    std::memcpy (out.data(), h.data(), out.size());
    return out;
}

std::vector<float> fromHalfBlob (const std::vector<std::uint8_t>& b, int dimension)
{
    if ((int) b.size() != dimension * 2)
        return {};
    std::vector<std::uint16_t> h ((std::size_t) dimension);
    std::memcpy (h.data(), b.data(), b.size());
    std::vector<float> v ((std::size_t) dimension);
    halfToFloat (h.data(), v.data(), v.size());
    return v;
}

void lowerThisThreadsPriority()
{
#if defined(__APPLE__)
    pthread_set_qos_class_self_np (QOS_CLASS_UTILITY, 0);
#elif defined(__linux__)
    setpriority (PRIO_PROCESS, (id_t) syscall (SYS_gettid), 10);
#endif
}

/** A decoded audio's first sample (in an enabled library), as results and groups show it. */
struct Representative
{
    std::int64_t id = 0;
    std::string filename, folder, library;
    std::int64_t durationMs = -1;
    int copies = 0;
    int sampleRate = 0, bitDepth = 0;
    bool lossless = true;
    std::optional<double> lufs, rms;   // integrated loudness and RMS level (sample_features), for the "gain" relation
};

/** The level difference of two samples in dB (integrated loudness when both have it, else RMS), or 0 unknown. */
double levelDifference (const Representative& a, const Representative& b)
{
    if (a.lufs && b.lufs) return *a.lufs - *b.lufs;
    if (a.rms && b.rms) return *a.rms - *b.rms;
    return 0.0;
}

constexpr const char* representativeSql =
    "SELECT s.id, s.filename, COALESCE(fo.rel_path, ''), l.name, COALESCE(s.duration_ms, -1), COALESCE(s.sample_rate, 0),"
    " s.bit_depth, sf.loudness_lufs, sf.rms_dbfs FROM sample_files s JOIN libraries l ON l.id = s.library_id"
    " LEFT JOIN folders fo ON fo.id = s.folder_id LEFT JOIN sample_features sf ON sf.sample_id = s.id"
    " WHERE s.audio_hash = ? AND s.status = 'analysed' AND l.enabled = 1 ORDER BY s.id";

std::optional<Representative> representative (db::Database& conn, const Hash128& audio)
{
    auto st = conn.prepare (representativeSql);
    st.bindBlob (1, audio.bytes.data(), 16);
    std::optional<Representative> r;
    int n = 0;
    while (st.step())
    {
        if (n++ == 0)
        {
            r = Representative {};
            r->id = st.int64 (0);
            r->filename = st.text (1);
            r->folder = st.text (2);
            r->library = st.text (3);
            r->durationMs = st.int64 (4);
            r->sampleRate = (int) st.int64 (5);
            r->lossless = ! st.isNull (6);
            r->bitDepth = st.isNull (6) ? 0 : (int) st.int64 (6);
            r->lufs = st.optReal (7);
            r->rms = st.optReal (8);
        }
    }
    if (r)
        r->copies = n - 1;
    return r;
}

NearSample nearSampleOf (const Representative& r, const Hash128& audio)
{
    NearSample s;
    s.id = r.id;
    s.audioHash = audio;
    s.lossless = r.lossless;
    s.sampleRate = r.sampleRate;
    s.bitDepth = r.bitDepth;
    s.firstSeen = r.id;
    return s;
}

std::string relationOf (const Representative& a, const Representative& b, const Hash128& ha, const Hash128& hb, int offset)
{
    const auto rel = inferRelation (nearSampleOf (a, ha), nearSampleOf (b, hb), offset, (double) a.durationMs / 1000.0, (double) b.durationMs / 1000.0,
                                    levelDifference (a, b));
    const char* name = relationName (rel);
    return name ? name : "";
}

/** A C1 reader for one decoded audio: the first of its samples (analysed, in an enabled library) that is available,
    opens, and still decodes to that audio. Read-only. `why` says why not. */
std::unique_ptr<audio::PcmReader> openReader (db::Database& conn, const Hash128& audio, double maxSeconds, std::string& why)
{
    library::SamplePaths paths (conn);
    auto q = conn.prepare ("SELECT s.id FROM sample_files s JOIN libraries l ON l.id = s.library_id"
                           " WHERE s.audio_hash = ? AND s.status = 'analysed' AND l.enabled = 1 ORDER BY s.id");
    q.bindBlob (1, audio.bytes.data(), 16);
    std::vector<std::int64_t> ids;
    while (q.step())
        ids.push_back (q.int64 (0));
    why = "no sample with this audio could be opened";
    const auto expected = audio.hex();
    for (const auto id : ids)
    {
        const auto where = paths.sample (id);
        if (! where.available())
        {
            why = where.reason.empty() ? "the file is not available" : where.reason;
            continue;
        }
        audio::PcmReaderOptions ro;
        ro.maxDurationSeconds = maxSeconds + 1.0;
        auto reader = audio::PcmReader::open (where.path, ro);
        if (! reader)
        {
            why = "the file could not be read (" + reader.error().code + ")";
            continue;
        }
        if (std::string (contracts::hashHexOf ((*reader)->info().pcmHash)) != expected)
        {
            why = "the file has changed since it was scanned";   // the next scan records its new audio
            continue;
        }
        return std::move (*reader);
    }
    return nullptr;
}

/** D-45: a sample's root note as evidence. Only your own root note is reliable here: Stream D's root-note results
    are not in the app, and a note from a name, a folder or the Phase 1 pitch measurement is not one of them. */
RootNoteEvidence rootNoteOf (db::Database& conn, std::int64_t sampleId)
{
    RootNoteEvidence n;
    auto q = conn.prepare ("SELECT value_num, source FROM sample_attributes WHERE sample_id = ? AND attr_key = 'root_note' AND value_state = 'known'");
    q.bind (1, sampleId);
    if (q.step() && ! q.isNull (0))
    {
        n.rootMidi = (int) std::lround (q.real (0));
        const auto src = q.text (1);
        n.userConfirmed = src == "user_confirmed" || src == "user_override";
    }
    return n;
}

struct PairInfo
{
    Hash128 other;
    double score = 0.0;
    int offset = 0;
};

/** One decoded audio's cache entry at this build's features version (entries of other versions are not kept in
    memory: they count as absent and are computed again). Two bytes per item at a million items. */
struct CacheItem
{
    bool ok = false;                   // outcome 'ok' (else silent or too long: not indexable)
    bool candidatesChecked = false;
};

const char* const cacheSchema =
    "CREATE TABLE IF NOT EXISTS meta (key TEXT PRIMARY KEY, value TEXT NOT NULL);"
    "CREATE TABLE IF NOT EXISTS items (audio_hash BLOB PRIMARY KEY, features_version TEXT NOT NULL,"
    " outcome TEXT NOT NULL, reason TEXT, fingerprint BLOB, candidates_checked INTEGER NOT NULL DEFAULT 0,"
    " decoder TEXT, computed_at TEXT NOT NULL);"
    "CREATE TABLE IF NOT EXISTS pairs (audio_lo BLOB NOT NULL, audio_hi BLOB NOT NULL, method TEXT NOT NULL,"
    " score REAL NOT NULL, offset_frames INTEGER NOT NULL, PRIMARY KEY (audio_lo, audio_hi, method));";
constexpr const char* cacheFormat = "similarity-cache/1";

} // namespace

namespace {
/** Threads an interface query's exact search may use on large libraries (the same answers with any number). */
int queryThreads() { return (int) std::clamp<unsigned> (std::thread::hardware_concurrency(), 1u, 4u); }
} // namespace

const ModeInfo& modeInfo (CompareBy m) { return modes[m == CompareBy::spectral ? 0 : 1]; }

std::string featuresVersion()
{
    return std::string (FpParams::method) + "+" + SpectralSummary::method + "+" + PitchInvariantSummary::method;
}

const char* Status::stateText() const
{
    switch (state)
    {
        case State::starting: return "starting";
        case State::idle: return "up to date";
        case State::indexing: return "indexing";
        case State::grouping: return "grouping near duplicates";
        case State::paused: return "paused";
        case State::stopped: return "stopped";
        case State::failed: return "failed";
    }
    return "";
}

struct LibrarySimilarity::Impl
{
    explicit Impl (Options o) : opt (std::move (o)), version (featuresVersion())
    {
        nearOn = opt.experimentalNearDuplicates;
        for (int i = 0; i < modeCount; ++i)
            idx[i].index = std::make_unique<BruteForceIndex> (modes[i].dimension);
    }

    Options opt;
    const std::string version;
    std::atomic<bool> nearOn { true };   // the experimental near-duplicate suggestions switch

    // ---- control (m) ----------------------------------------------------------------------------------
    mutable std::mutex m;
    mutable std::condition_variable cv;
    bool stopFlag = false, wanted = false, retry = false, paused = false, running = false, regroupWanted = false, loaded = false;
    bool groupedOnce = false;   // the indexing thread's own
    Status st;
    std::chrono::steady_clock::duration working {};

    // ---- what queries read (lock: shared for queries, unique for the indexing thread's changes) ---------
    mutable std::shared_mutex lock;
    struct ModeIndex
    {
        std::unique_ptr<BruteForceIndex> index;
        std::unordered_map<Hash128, ItemId, HashKey> byAudio;
        std::unordered_map<ItemId, Hash128> audioOf;
    };
    ModeIndex idx[modeCount];
    std::unordered_map<Hash128, std::vector<PairInfo>, HashKey> pairs;   // at or above the medium threshold, both ways
    std::unordered_map<Hash128, std::string, HashKey> notIndexable;      // silent, too long: the reason
    std::unordered_set<Hash128, HashKey> checked;                       // its candidates were verified

    // ---- the indexing thread's own ------------------------------------------------------------------------
    std::unique_ptr<db::Database> lib, cache;
    std::unordered_map<Hash128, CacheItem, HashKey> cacheItems;
    std::unordered_map<Hash128, std::string, HashKey> unreadable;       // this session: why
    std::thread thread;

    void setState (Status::State s)
    {
        std::lock_guard<std::mutex> g (m);
        st.state = s;
        cv.notify_all();
    }
    void bumpGeneration()
    {
        std::lock_guard<std::mutex> g (m);
        ++st.generation;
    }

    // ---- start-up --------------------------------------------------------------------------------------
    void openCache()
    {
        try
        {
            std::filesystem::create_directories (opt.cache.parent_path());
            cache = db::Database::open (opt.cache);
        }
        catch (const std::exception& e)
        {
            log::warning (std::string ("similarity cache could not be opened, using memory for this session: ") + e.what());
            cache = db::Database::openInMemory();
        }
        cache->exec (cacheSchema);
        const auto format = cache->scalarText ("SELECT COALESCE((SELECT value FROM meta WHERE key = 'format'), '')");
        if (format != cacheFormat)
        {
            // another format: the cache is derived data, rebuilt from the audio
            db::Transaction t (*cache);
            cache->exec ("DROP TABLE IF EXISTS items; DROP TABLE IF EXISTS pairs;");
            cache->exec (cacheSchema);
            cache->prepare ("INSERT OR REPLACE INTO meta (key, value) VALUES ('format', ?)").bind (1, cacheFormat).exec();
            t.commit();
        }
    }

    void load()
    {
        lib = db::Database::open (opt.database);
        openCache();
        std::unique_lock<std::shared_mutex> g (lock);
        for (int i = 0; i < modeCount; ++i)
        {
            auto q = lib->prepare ("SELECT id, audio_hash, vector FROM feature_vectors WHERE sample_id IS NULL AND segment = -1"
                                   " AND mode = ? AND algo_version = ? ORDER BY id");
            q.bind (1, modes[i].storedMode).bind (2, modes[i].algoVersion);
            while (q.step())
            {
                const auto v = fromHalfBlob (q.blob (2), modes[i].dimension);
                if (v.empty())
                    continue;
                const auto id = q.int64 (0);
                const auto h = hashOf (q.blob (1));
                idx[i].index->add (id, v.data());
                idx[i].byAudio[h] = id;
                idx[i].audioOf[id] = h;
            }
        }
        {
            auto q = cache->prepare ("SELECT audio_hash, features_version, outcome, COALESCE(reason, ''), candidates_checked FROM items");
            while (q.step())
            {
                const auto h = hashOf (q.blob (0));
                if (q.text (1) != version)
                    continue;
                const CacheItem c { q.text (2) == "ok", q.int64 (4) != 0 };
                if (! c.ok)
                    notIndexable[h] = q.text (3);
                else if (c.candidatesChecked)
                    checked.insert (h);
                cacheItems[h] = c;
            }
        }
        {
            auto q = cache->prepare ("SELECT audio_lo, audio_hi, score, offset_frames FROM pairs WHERE method = ? AND score >= ?");
            q.bind (1, nearMethod).bind (2, opt.thresholds.nearMedium);
            while (q.step())
            {
                const auto lo = hashOf (q.blob (0)), hi = hashOf (q.blob (1));
                const auto score = q.real (2);
                const int offset = (int) q.int64 (3);
                pairs[lo].push_back ({ hi, score, offset });
                pairs[hi].push_back ({ lo, score, -offset });
            }
        }
    }

    // ---- one pass --------------------------------------------------------------------------------------
    struct Computed
    {
        Hash128 audio;
        SimilarityFeatures features;
        std::string decoder;
    };

    /** Reads one decoded audio through C1 from the first of its samples that opens and still has that audio. */
    std::optional<Computed> compute (const Hash128& audio, std::string& why)
    {
        auto reader = openReader (*lib, audio, opt.maxDurationSeconds, why);
        if (! reader)
            return std::nullopt;
        auto f = computeSimilarityFeatures (*reader);
        if (! f)
        {
            why = "the audio could not be analysed (" + f.error().code + ")";
            return std::nullopt;
        }
        return Computed { audio, std::move (*f), reader->info().decoder };
    }

    // ---- pitch relationships (queries; any worker thread) --------------------------------------------------
    mutable std::mutex preparedLock;
    mutable std::list<std::pair<Hash128, std::shared_ptr<const PitchVariantItem>>> prepared;   // most recent first
    static constexpr std::size_t preparedCapacity = 16;

    std::shared_ptr<const PitchVariantItem> preparedItem (db::Database& conn, const Hash128& audio, std::string& why) const
    {
        {
            std::lock_guard<std::mutex> g (preparedLock);
            for (auto it = prepared.begin(); it != prepared.end(); ++it)
                if (it->first == audio)
                {
                    prepared.splice (prepared.begin(), prepared, it);
                    return prepared.front().second;
                }
        }
        auto reader = openReader (conn, audio, opt.maxDurationSeconds, why);
        if (! reader)
            return nullptr;
        auto item = preparePitchVariantItem (*reader, Restorer::r8brain);
        if (! item)
        {
            why = "the audio could not be analysed (" + item.error().code + ")";
            return nullptr;
        }
        auto shared = std::make_shared<const PitchVariantItem> (std::move (*item));
        std::lock_guard<std::mutex> g (preparedLock);
        prepared.emplace_front (audio, shared);
        while (prepared.size() > preparedCapacity)
            prepared.pop_back();
        return shared;
    }

    std::optional<Fingerprint> cachedFingerprint (const Hash128& audio)
    {
        auto q = cache->prepare ("SELECT fingerprint FROM items WHERE audio_hash = ? AND features_version = ? AND outcome = 'ok'");
        q.bindBlob (1, audio.bytes.data(), 16).bind (2, version);
        if (! q.step() || q.isNull (0))
            return std::nullopt;
        const auto b = q.blob (0);
        auto f = decodeFingerprint (b.data(), b.size());
        if (! f)
            return std::nullopt;
        return std::move (*f);
    }

    bool waitWhilePaused()
    {
        std::unique_lock<std::mutex> g (m);
        if (paused && ! stopFlag)
        {
            st.state = Status::State::paused;
            cv.notify_all();
            cv.wait (g, [this] { return ! paused || stopFlag; });
            st.state = Status::State::indexing;
        }
        return ! stopFlag;
    }

    bool stopping()
    {
        std::lock_guard<std::mutex> g (m);
        return stopFlag;
    }

    /** Returns whether anything that grouping reads changed (items removed, pairs added). */
    bool pass()
    {
        // Every decoded audio of an analysed sample in an enabled library, with its shortest duration.
        std::unordered_map<Hash128, std::int64_t, HashKey> current;
        std::vector<Hash128> order;
        {
            auto q = lib->prepare ("SELECT s.audio_hash, MIN(COALESCE(s.duration_ms, -1)) FROM sample_files s JOIN libraries l ON l.id = s.library_id"
                                   " WHERE s.audio_hash IS NOT NULL AND s.status = 'analysed' AND l.enabled = 1 GROUP BY s.audio_hash");
            while (q.step())
            {
                const auto h = hashOf (q.blob (0));
                current[h] = q.int64 (1);
                order.push_back (h);
            }
        }
        bool changed = false;
        {
            // Audio no sample has any more (changed files, removed libraries) leaves the indexes; its stored
            // vectors are derived data and stay (removing them is a later maintenance step, migration 0011).
            std::unique_lock<std::shared_mutex> g (lock);
            for (auto& mi : idx)
                for (auto it = mi.byAudio.begin(); it != mi.byAudio.end();)
                {
                    if (current.count (it->first) == 0)
                    {
                        mi.index->remove (it->second);
                        mi.audioOf.erase (it->second);
                        it = mi.byAudio.erase (it);
                        changed = true;
                    }
                    else
                        ++it;
                }
        }
        std::vector<Hash128> pending;
        std::int64_t terminal = 0;
        for (const auto& h : order)
        {
            if (unreadable.count (h))
                continue;
            const auto ci = cacheItems.find (h);
            const bool cachedNow = ci != cacheItems.end();
            if (cachedNow && ! ci->second.ok)
            {
                ++terminal;
                continue;
            }
            const bool vectors = idx[0].byAudio.count (h) && idx[1].byAudio.count (h);
            if (cachedNow && vectors && ci->second.candidatesChecked)
                continue;
            const auto ms = current[h];
            if (ms > 0 && (double) ms / 1000.0 > opt.maxDurationSeconds)
            {
                recordTerminal (h, "too_long", "longer than " + std::to_string ((int) (opt.maxDurationSeconds / 60.0)) + " minutes: not indexed for similarity");
                ++terminal;
                continue;
            }
            pending.push_back (h);
        }
        {
            std::lock_guard<std::mutex> g (m);
            st.pending = (std::int64_t) pending.size();
            st.notIndexed = terminal;
        }
        for (std::size_t first = 0; first < pending.size(); first += (std::size_t) std::max (1, opt.batch))
        {
            if (! waitWhilePaused())
                return changed;
            const auto t0 = std::chrono::steady_clock::now();
            const auto last = std::min (pending.size(), first + (std::size_t) std::max (1, opt.batch));
            std::vector<Computed> ok;
            std::vector<std::pair<Hash128, std::string>> silent;
            for (std::size_t i = first; i < last; ++i)
            {
                if (stopping())
                    return changed;
                if (opt.beforeItemForTests)
                    opt.beforeItemForTests();
                std::string why;
                auto c = compute (pending[i], why);
                if (! c)
                {
                    unreadable[pending[i]] = why;
                    continue;
                }
                if (c->features.spectral.empty() || c->features.pitchInvariant.empty() || c->features.fingerprint.maskedCells() == 0)
                    silent.emplace_back (pending[i], "silent: there is nothing to compare");
                else
                    ok.push_back (std::move (*c));
            }
            changed = writeBatch (ok, silent) || changed;
            {
                std::lock_guard<std::mutex> g (m);
                st.done += (std::int64_t) (last - first);
                st.pending = (std::int64_t) (pending.size() - last);
                st.unreadable = (std::int64_t) unreadable.size();
                st.notIndexed += (std::int64_t) silent.size();
                working += std::chrono::steady_clock::now() - t0;
                st.secondsWorking = std::chrono::duration<double> (working).count();
                st.indexed = (std::int64_t) idx[0].byAudio.size();
                ++st.generation;
            }
        }
        return changed;
    }

    void recordTerminal (const Hash128& h, const std::string& outcome, const std::string& reason)
    {
        cache->prepare ("INSERT OR REPLACE INTO items (audio_hash, features_version, outcome, reason, fingerprint, candidates_checked, decoder, computed_at)"
                        " VALUES (?, ?, ?, ?, NULL, 0, NULL, ?)")
            .bindBlob (1, h.bytes.data(), 16).bind (2, version).bind (3, outcome).bind (4, reason).bind (5, nowIso()).exec();
        cacheItems[h] = CacheItem { false, false };
        std::unique_lock<std::shared_mutex> g (lock);
        notIndexable[h] = reason;
    }

    bool writeBatch (std::vector<Computed>& ok, const std::vector<std::pair<Hash128, std::string>>& silent)
    {
        for (const auto& [h, why] : silent)
            recordTerminal (h, "silent", why);
        if (ok.empty())
            return false;
        // 1. the vectors, in the library database (source of truth; one row per decoded audio, method and segment)
        std::vector<std::array<ItemId, modeCount>> ids (ok.size());
        {
            const auto now = nowIso();
            db::Transaction t (*lib);
            auto ins = lib->prepare ("INSERT OR IGNORE INTO feature_vectors (audio_hash, sample_id, mode, algo_version, segment, decoder, vector, created_at)"
                                     " VALUES (?, NULL, ?, ?, -1, ?, ?, ?)");
            auto sel = lib->prepare ("SELECT id FROM feature_vectors WHERE audio_hash = ? AND sample_id IS NULL AND mode = ? AND algo_version = ? AND segment = -1");
            for (std::size_t i = 0; i < ok.size(); ++i)
                for (int k = 0; k < modeCount; ++k)
                {
                    const auto& v = k == 0 ? ok[i].features.spectral : ok[i].features.pitchInvariant;
                    const auto blob = halfBlob (v);
                    ins.bindBlob (1, ok[i].audio.bytes.data(), 16).bind (2, modes[k].storedMode).bind (3, modes[k].algoVersion)
                        .bind (4, ok[i].decoder).bindBlob (5, blob.data(), blob.size()).bind (6, now);
                    ins.exec();
                    sel.bindBlob (1, ok[i].audio.bytes.data(), 16).bind (2, modes[k].storedMode).bind (3, modes[k].algoVersion);
                    ids[i][(std::size_t) k] = sel.step() ? sel.int64 (0) : 0;
                    sel.reset();
                }
            t.commit();
        }
        // 2. the indexes (the stored float16 values, so searches score exactly what is stored)
        {
            std::unique_lock<std::shared_mutex> g (lock);
            for (std::size_t i = 0; i < ok.size(); ++i)
                for (int k = 0; k < modeCount; ++k)
                {
                    const auto id = ids[i][(std::size_t) k];
                    auto& mi = idx[k];
                    if (id <= 0 || mi.audioOf.count (id))
                        continue;
                    if (auto old = mi.byAudio.find (ok[i].audio); old != mi.byAudio.end())
                    {
                        mi.index->remove (old->second);
                        mi.audioOf.erase (old->second);
                    }
                    const auto& v = k == 0 ? ok[i].features.spectral : ok[i].features.pitchInvariant;
                    std::vector<std::uint16_t> h (v.size());
                    floatToHalf (v.data(), h.data(), v.size());
                    std::vector<float> stored (v.size());
                    halfToFloat (h.data(), stored.data(), v.size());
                    mi.index->add (id, stored.data());
                    mi.byAudio[ok[i].audio] = id;
                    mi.audioOf[id] = ok[i].audio;
                }
        }
        // 3. near-duplicate candidates: each new item's nearest neighbours by the spectral summary, verified
        //    with the fingerprint (both items' fingerprints, never an embedding, decide)
        std::unordered_map<Hash128, const Fingerprint*, HashKey> batchPrints;
        for (const auto& c : ok)
            batchPrints[c.audio] = &c.features.fingerprint;
        struct NewPair { Hash128 lo, hi; double score; int offset; };
        std::vector<NewPair> found;
        std::int64_t comparisons = 0;
        for (std::size_t i = 0; i < ok.size(); ++i)
        {
            const auto selfId = ids[i][0];
            std::vector<float> q (ok[i].features.spectral.size());
            {
                std::vector<std::uint16_t> h (q.size());
                floatToHalf (ok[i].features.spectral.data(), h.data(), q.size());
                halfToFloat (h.data(), q.data(), q.size());
            }
            SearchParams sp;
            sp.k = std::max (1, opt.candidates);
            sp.exclude = selfId;
            const auto neighbours = idx[0].index->search (q.data(), sp);   // only this thread changes the index
            for (const auto& n : neighbours)
            {
                const auto other = idx[0].audioOf.find (n.id);
                if (other == idx[0].audioOf.end() || other->second == ok[i].audio)
                    continue;
                std::optional<Fingerprint> fromCache;
                const Fingerprint* fp = nullptr;
                if (auto b = batchPrints.find (other->second); b != batchPrints.end())
                    fp = b->second;
                else if ((fromCache = cachedFingerprint (other->second)))
                    fp = &*fromCache;
                if (fp == nullptr)
                    continue;   // not computed yet: its own turn verifies this pair from its side
                const auto& a = ok[i].features.fingerprint;
                if (! (a.params == fp->params) || a.rows != fp->rows)
                    continue;
                const auto match = compare (a, *fp);
                ++comparisons;
                if (! match.comparable || match.score < opt.thresholds.nearMedium)
                    continue;
                if (before (ok[i].audio, other->second))
                    found.push_back ({ ok[i].audio, other->second, match.score, match.offsetFrames });
                else
                    found.push_back ({ other->second, ok[i].audio, match.score, -match.offsetFrames });
            }
        }
        // 4. the cache: fingerprints, outcomes, verified pairs
        {
            const auto now = nowIso();
            db::Transaction t (*cache);
            auto item = cache->prepare ("INSERT OR REPLACE INTO items (audio_hash, features_version, outcome, reason, fingerprint, candidates_checked, decoder, computed_at)"
                                        " VALUES (?, ?, 'ok', NULL, ?, 1, ?, ?)");
            for (const auto& c : ok)
            {
                const auto bytes = encodeFingerprint (c.features.fingerprint);
                item.bindBlob (1, c.audio.bytes.data(), 16).bind (2, version).bindBlob (3, bytes.data(), bytes.size()).bind (4, c.decoder).bind (5, now);
                item.exec();
            }
            auto pair = cache->prepare ("INSERT OR REPLACE INTO pairs (audio_lo, audio_hi, method, score, offset_frames) VALUES (?, ?, ?, ?, ?)");
            for (const auto& p : found)
            {
                pair.bindBlob (1, p.lo.bytes.data(), 16).bindBlob (2, p.hi.bytes.data(), 16).bind (3, nearMethod).bind (4, p.score).bind (5, (std::int64_t) p.offset);
                pair.exec();
            }
            t.commit();
        }
        bool changed = false;
        {
            std::unique_lock<std::shared_mutex> g (lock);
            for (const auto& c : ok)
            {
                checked.insert (c.audio);
                notIndexable.erase (c.audio);
                cacheItems[c.audio] = CacheItem { true, true };
            }
            for (const auto& p : found)
            {
                auto& lo = pairs[p.lo];
                if (std::any_of (lo.begin(), lo.end(), [&] (const PairInfo& x) { return x.other == p.hi; }))
                    continue;
                lo.push_back ({ p.hi, p.score, p.offset });
                pairs[p.hi].push_back ({ p.lo, p.score, -p.offset });
                changed = true;
            }
        }
        {
            std::lock_guard<std::mutex> g (m);
            st.comparisons += comparisons;
        }
        return changed;
    }

    // ---- regrouping ----------------------------------------------------------------------------------------
    void regroup()
    {
        setState (Status::State::grouping);
        std::vector<DecisionRecord> decisions;
        std::unordered_set<Hash128, HashKey> involved;
        {
            auto q = lib->prepare ("SELECT audio_hash_lo, audio_hash_hi, decision FROM near_duplicate_decisions WHERE ended_at IS NULL");
            while (q.step())
            {
                DecisionRecord d;
                d.audioA = hashOf (q.blob (0));
                d.audioB = hashOf (q.blob (1));
                d.decision = q.text (2) == "confirmed_duplicate" ? PairDecision::confirmedDuplicate : PairDecision::notDuplicate;
                decisions.push_back (d);
                involved.insert (d.audioA);
                involved.insert (d.audioB);
            }
        }
        // The first sample of each decoded audio that a pair or a decision names, and only of those (at a million
        // sounds the whole catalogue is not read for a regrouping; the rows are the same ones, in the same order).
        std::unordered_map<Hash128, Representative, HashKey> reps;
        {
            std::vector<Hash128> needed (involved.begin(), involved.end());
            {
                std::shared_lock<std::shared_mutex> g (lock);
                for (const auto& [h, list] : pairs)
                    if (! list.empty() && ! involved.count (h))
                        needed.push_back (h);
            }
            involved.clear();
            for (const auto& h : needed)
                if (auto r = representative (*lib, h))
                    reps.emplace (h, std::move (*r));
            for (const auto& d : decisions)
            {
                involved.insert (d.audioA);
                involved.insert (d.audioB);
            }
        }
        std::vector<ScoredPair> scored;
        {
            std::shared_lock<std::shared_mutex> g (lock);
            for (const auto& [h, list] : pairs)
                for (const auto& p : list)
                {
                    if (! before (h, p.other))
                        continue;
                    const auto a = reps.find (h), b = reps.find (p.other);
                    if (a == reps.end() || b == reps.end())
                        continue;
                    involved.insert (h);
                    involved.insert (p.other);
                    ScoredPair sp;
                    sp.a = a->second.id;
                    sp.b = b->second.id;
                    sp.score = p.score;
                    sp.relation = inferRelation (nearSampleOf (a->second, h), nearSampleOf (b->second, p.other), p.offset,
                                                 (double) a->second.durationMs / 1000.0, (double) b->second.durationMs / 1000.0,
                                                 levelDifference (a->second, b->second));
                    scored.push_back (sp);
                }
        }
        std::vector<NearSample> samples;
        for (const auto& h : involved)
            if (auto r = reps.find (h); r != reps.end())
                samples.push_back (nearSampleOf (r->second, h));
        std::sort (samples.begin(), samples.end(), [] (const NearSample& a, const NearSample& b) { return a.id < b.id; });
        GroupingOptions go;
        go.threshold = opt.thresholds.nearMedium;
        go.methodVersion = nearMethod;
        const auto groups = groupNearDuplicates (samples, scored, decisions, go);
        {
            // Derived data only: the near groups are rebuilt as a whole; samples, files and your decisions are
            // never touched (the members' rows go with their group: ON DELETE CASCADE).
            const auto now = nowIso();
            db::Transaction t (*lib);
            lib->exec ("DELETE FROM duplicate_groups WHERE kind = 'near'");
            auto g = lib->prepare ("INSERT INTO duplicate_groups (kind, created_at, method_version, threshold, representative_id) VALUES ('near', ?, ?, ?, ?)");
            auto mem = lib->prepare ("INSERT INTO duplicate_members (group_id, sample_id, score, relation) VALUES (?, ?, ?, ?)");
            for (const auto& grp : groups)
            {
                g.bind (1, now).bind (2, nearMethod).bind (3, go.threshold).bind (4, grp.representative).exec();
                const auto gid = lib->lastInsertId();
                mem.bind (1, gid).bind (2, grp.representative).bindNull (3).bindNull (4).exec();
                for (const auto& mbr : grp.members)
                {
                    mem.bind (1, gid).bind (2, mbr.id).bindOpt (3, mbr.score);
                    if (const char* r = relationName (mbr.relation)) mem.bind (4, r); else mem.bindNull (4);
                    mem.exec();
                }
            }
            t.commit();
        }
        std::lock_guard<std::mutex> g (m);
        st.nearGroups = (std::int64_t) groups.size();
        st.nearPairs = (std::int64_t) scored.size();
    }

    // ---- the thread --------------------------------------------------------------------------------------
    void run()
    {
        if (opt.lowerPriority)
            lowerThisThreadsPriority();
        try
        {
            load();
        }
        catch (const std::exception& e)
        {
            std::lock_guard<std::mutex> g (m);
            st.state = Status::State::failed;
            st.lastError = e.what();
            log::warning (std::string ("similarity indexing could not start: ") + e.what());
            cv.notify_all();
            return;
        }
        {
            std::lock_guard<std::mutex> g (m);
            loaded = true;
            st.indexed = (std::int64_t) idx[0].byAudio.size();
            st.state = Status::State::idle;
            ++st.generation;
            cv.notify_all();
        }
        for (;;)
        {
            bool again = false, regroupToo = false;
            {
                std::unique_lock<std::mutex> g (m);
                cv.wait (g, [this] { return stopFlag || ((wanted || regroupWanted) && ! paused); });
                if (stopFlag)
                    break;
                again = wanted;
                regroupToo = regroupWanted;
                if (retry)
                    unreadable.clear();
                wanted = retry = regroupWanted = false;
                running = true;
                st.state = Status::State::indexing;
            }
            try
            {
                bool changed = false;
                if (again)
                    changed = pass();
                if ((changed || regroupToo || ! groupedOnce) && ! stopping())
                {
                    regroup();
                    groupedOnce = true;
                }
            }
            catch (const std::exception& e)
            {
                std::lock_guard<std::mutex> g (m);
                st.lastError = e.what();
                log::warning (std::string ("similarity indexing: ") + e.what());
            }
            std::lock_guard<std::mutex> g (m);
            running = false;
            st.state = paused ? Status::State::paused : Status::State::idle;
            ++st.generation;
            cv.notify_all();
        }
        std::lock_guard<std::mutex> g (m);
        st.state = Status::State::stopped;
        cv.notify_all();
    }
};

LibrarySimilarity::LibrarySimilarity (Options options) : impl (std::make_unique<Impl> (std::move (options)))
{
    impl->thread = std::thread ([this] { impl->run(); });
}

LibrarySimilarity::~LibrarySimilarity()
{
    {
        std::lock_guard<std::mutex> g (impl->m);
        impl->stopFlag = true;
        impl->cv.notify_all();
    }
    if (impl->thread.joinable())
        impl->thread.join();
}

void LibrarySimilarity::requestUpdate (bool retryUnreadable)
{
    std::lock_guard<std::mutex> g (impl->m);
    impl->wanted = true;
    impl->retry = impl->retry || retryUnreadable;
    impl->cv.notify_all();
}

void LibrarySimilarity::setPaused (bool p)
{
    std::lock_guard<std::mutex> g (impl->m);
    if (impl->paused == p)
        return;
    impl->paused = p;
    if (! p && impl->st.state == Status::State::paused)
        impl->st.state = impl->running ? Status::State::indexing : Status::State::idle;
    impl->cv.notify_all();
}

void LibrarySimilarity::setExperimentalNearDuplicates (bool on)
{
    if (impl->nearOn.exchange (on) == on)
        return;
    std::lock_guard<std::mutex> g (impl->m);
    ++impl->st.generation;   // what the interface shows may have changed
}

bool LibrarySimilarity::experimentalNearDuplicates() const { return impl->nearOn.load(); }

Status LibrarySimilarity::status() const
{
    std::lock_guard<std::mutex> g (impl->m);
    return impl->st;
}

bool LibrarySimilarity::waitIdle (std::chrono::milliseconds timeout) const
{
    std::unique_lock<std::mutex> g (impl->m);
    return impl->cv.wait_for (g, timeout, [this]
    {
        return impl->st.state == Status::State::failed || impl->st.state == Status::State::stopped
            || (impl->loaded && ! impl->running && ! impl->wanted && ! impl->regroupWanted);
    });
}

SimilarResult LibrarySimilarity::findSimilar (db::Database& conn, std::int64_t sampleId, CompareBy mode, int k) const
{
    const auto t0 = std::chrono::steady_clock::now();
    SimilarResult out;
    out.mode = mode;
    const auto& info = modeInfo (mode);
    const int mi = mode == CompareBy::spectral ? 0 : 1;
    Hash128 audio;
    {
        auto q = conn.prepare ("SELECT audio_hash FROM sample_files WHERE id = ?");
        q.bind (1, sampleId);
        if (! q.step())
        {
            out.reason = "This sample is not in the library.";
            return out;
        }
        if (q.isNull (0))
        {
            out.state = SimilarResult::State::notIndexable;
            out.reason = "This sample has not been decoded, so it cannot be compared.";
            return out;
        }
        audio = hashOf (q.blob (0));
    }
    ItemId self = -1;
    {
        std::shared_lock<std::shared_mutex> g (impl->lock);
        const auto& m = impl->idx[mi];
        if (auto it = m.byAudio.find (audio); it != m.byAudio.end())
            self = it->second;
        else
        {
            if (auto ni = impl->notIndexable.find (audio); ni != impl->notIndexable.end())
            {
                out.state = SimilarResult::State::notIndexable;
                out.reason = "Not compared: " + ni->second + ".";
            }
            else
            {
                out.state = SimilarResult::State::notIndexedYet;
                out.reason = "Not analysed for similarity yet.";
            }
            return out;
        }
    }
    std::vector<float> query;
    {
        auto q = conn.prepare ("SELECT vector FROM feature_vectors WHERE id = ?");
        q.bind (1, (std::int64_t) self);
        if (q.step())
            query = fromHalfBlob (q.blob (0), info.dimension);
    }
    if (query.empty())
    {
        out.state = SimilarResult::State::notIndexedYet;
        out.reason = "Not analysed for similarity yet.";
        return out;
    }
    std::vector<std::pair<Hash128, double>> found;
    std::unordered_map<Hash128, double, HashKey> near;
    {
        std::shared_lock<std::shared_mutex> g (impl->lock);
        const auto& m = impl->idx[mi];
        SearchParams sp;
        sp.k = std::max (1, k) * 2 + 8;   // room for audio no sample has any more
        sp.exclude = self;
        sp.threads = queryThreads();
        out.searched = (std::int64_t) m.index->size();
        for (const auto& n : m.index->search (query.data(), sp))
            if (auto h = m.audioOf.find (n.id); h != m.audioOf.end() && ! (h->second == audio))
                found.emplace_back (h->second, (double) n.score);
        if (auto p = impl->pairs.find (audio); p != impl->pairs.end())
            for (const auto& x : p->second)
                near[x.other] = x.score;
    }
    std::unordered_set<Hash128, HashKey> notDuplicate;
    {
        auto q = conn.prepare ("SELECT audio_hash_lo, audio_hash_hi FROM near_duplicate_decisions WHERE ended_at IS NULL AND decision = 'not_duplicate'"
                               " AND (audio_hash_lo = ?1 OR audio_hash_hi = ?1)");
        q.bindBlob (1, audio.bytes.data(), 16);
        while (q.step())
        {
            const auto lo = hashOf (q.blob (0)), hi = hashOf (q.blob (1));
            notDuplicate.insert (lo == audio ? hi : lo);
        }
    }
    for (const auto& [h, score] : found)
    {
        if ((int) out.matches.size() >= k)
            break;
        const auto r = representative (conn, h);
        if (! r)
            continue;
        Match mt;
        mt.sampleId = r->id;
        mt.filename = r->filename;
        mt.folder = r->folder;
        mt.library = r->library;
        mt.durationMs = r->durationMs;
        mt.copies = r->copies;
        mt.score = score;
        if (impl->nearOn.load() && near.count (h) && ! notDuplicate.count (h))
            mt.duplicate = Classification::nearDuplicate;
        out.matches.push_back (std::move (mt));
    }
    out.state = SimilarResult::State::ok;
    out.milliseconds = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
    return out;
}

DuplicateResult LibrarySimilarity::duplicatesOf (db::Database& conn, std::int64_t sampleId) const
{
    DuplicateResult out;
    std::optional<Hash128> content, audio;
    {
        auto q = conn.prepare ("SELECT content_hash, audio_hash FROM sample_files WHERE id = ?");
        q.bind (1, sampleId);
        if (! q.step())
        {
            out.reason = "This sample is not in the library.";
            return out;
        }
        if (! q.isNull (0)) content = hashOf (q.blob (0));
        if (! q.isNull (1)) audio = hashOf (q.blob (1));
    }
    auto list = [&] (const char* sql, Classification kind)
    {
        auto q = conn.prepare (sql);
        q.bind (1, sampleId);
        if (kind == Classification::identicalFile) q.bindBlob (2, content->bytes.data(), 16);
        else
        {
            q.bindBlob (2, audio->bytes.data(), 16);
            if (content) q.bindBlob (3, content->bytes.data(), 16); else q.bindNull (3);
        }
        while (q.step())
        {
            DuplicateEntry e;
            e.kind = kind;
            e.confidence = Confidence::exact;
            e.sampleId = q.int64 (0);
            e.filename = q.text (1);
            e.folder = q.text (2);
            e.library = q.text (3);
            out.entries.push_back (std::move (e));
        }
    };
    if (content)
        list ("SELECT s.id, s.filename, COALESCE(fo.rel_path, ''), l.name FROM sample_files s JOIN libraries l ON l.id = s.library_id"
              " LEFT JOIN folders fo ON fo.id = s.folder_id WHERE s.id <> ?1 AND s.content_hash = ?2 AND l.enabled = 1 ORDER BY s.id",
              Classification::identicalFile);
    if (! audio)
    {
        out.reason = "This sample has not been decoded, so near duplicates cannot be looked for.";
        return out;
    }
    list ("SELECT s.id, s.filename, COALESCE(fo.rel_path, ''), l.name FROM sample_files s JOIN libraries l ON l.id = s.library_id"
          " LEFT JOIN folders fo ON fo.id = s.folder_id WHERE s.id <> ?1 AND s.audio_hash = ?2 AND s.content_hash IS NOT ?3"
          " AND l.enabled = 1 ORDER BY s.id",
          Classification::sameAudio);

    if (! impl->nearOn.load())
    {
        out.nearSwitchedOff = true;
        out.reason = "Near-duplicate suggestions are switched off (experimental).";
        return out;
    }
    std::vector<PairInfo> mine;
    {
        std::shared_lock<std::shared_mutex> g (impl->lock);
        out.nearChecked = impl->checked.count (*audio) > 0;
        if (auto p = impl->pairs.find (*audio); p != impl->pairs.end())
            mine = p->second;
        if (! out.nearChecked)
        {
            if (auto ni = impl->notIndexable.find (*audio); ni != impl->notIndexable.end())
                out.reason = "Near duplicates not looked for: " + ni->second + ".";
            else
                out.reason = "Near duplicates not looked for yet.";
        }
    }
    std::map<std::string, std::pair<PairDecision, std::optional<double>>> yours;   // other audio (hex) -> decision
    std::map<std::string, Hash128> otherOf;
    {
        auto q = conn.prepare ("SELECT audio_hash_lo, audio_hash_hi, decision, score FROM near_duplicate_decisions WHERE ended_at IS NULL"
                               " AND (audio_hash_lo = ?1 OR audio_hash_hi = ?1)");
        q.bindBlob (1, audio->bytes.data(), 16);
        while (q.step())
        {
            const auto lo = hashOf (q.blob (0)), hi = hashOf (q.blob (1));
            const auto other = lo == *audio ? hi : lo;
            yours[other.hex()] = { q.text (2) == "confirmed_duplicate" ? PairDecision::confirmedDuplicate : PairDecision::notDuplicate, q.optReal (3) };
            otherOf[other.hex()] = other;
        }
    }
    const auto self = representative (conn, *audio);
    std::sort (mine.begin(), mine.end(), [] (const PairInfo& a, const PairInfo& b) { return a.score > b.score; });
    std::unordered_set<Hash128, HashKey> shown;
    for (const auto& p : mine)
    {
        const auto r = representative (conn, p.other);
        if (! r || ! shown.insert (p.other).second)
            continue;
        DuplicateEntry e;
        e.kind = Classification::nearDuplicate;
        e.score = p.score;
        e.scored = true;
        e.confidence = p.score >= impl->opt.thresholds.nearHigh ? Confidence::high : Confidence::medium;
        e.sampleId = r->id;
        e.filename = r->filename;
        e.folder = r->folder;
        e.library = r->library;
        if (self)
            e.relation = relationOf (*self, *r, *audio, p.other, p.offset);
        if (auto y = yours.find (p.other.hex()); y != yours.end())
            e.yours = y->second.first;
        out.entries.push_back (std::move (e));
    }
    // a pair you confirmed is a near duplicate even when the fingerprint did not find it
    for (const auto& [hex, d] : yours)
    {
        if (d.first != PairDecision::confirmedDuplicate)
            continue;
        const auto other = otherOf.at (hex);
        if (shown.count (other))
            continue;
        const auto r = representative (conn, other);
        if (! r)
            continue;
        DuplicateEntry e;
        e.kind = Classification::nearDuplicate;
        e.confidence = Confidence::medium;
        e.score = d.second;
        e.scored = false;
        e.sampleId = r->id;
        e.filename = r->filename;
        e.folder = r->folder;
        e.library = r->library;
        e.yours = PairDecision::confirmedDuplicate;
        out.entries.push_back (std::move (e));
    }
    return out;
}

PitchResult LibrarySimilarity::pitchRelationsOf (db::Database& conn, std::int64_t sampleId, int candidates) const
{
    const auto t0 = std::chrono::steady_clock::now();
    PitchResult out;
    out.method = PitchVariantParamsV02::method;
    out.resampling = r8brainArithmetic;
    Hash128 audio;
    {
        auto q = conn.prepare ("SELECT audio_hash FROM sample_files WHERE id = ?");
        q.bind (1, sampleId);
        if (! q.step())
        {
            out.reason = "This sample is not in the library.";
            return out;
        }
        if (q.isNull (0))
        {
            out.state = PitchResult::State::notIndexable;
            out.reason = "This sample has not been decoded, so it cannot be compared.";
            return out;
        }
        audio = hashOf (q.blob (0));
    }
    const auto& mi = impl->idx[1];   // the pitch-invariant summary: candidates whatever the pitch
    ItemId self = -1;
    {
        std::shared_lock<std::shared_mutex> g (impl->lock);
        if (auto it = mi.byAudio.find (audio); it != mi.byAudio.end())
            self = it->second;
        else
        {
            const auto ni = impl->notIndexable.find (audio);
            out.state = ni != impl->notIndexable.end() ? PitchResult::State::notIndexable : PitchResult::State::notIndexedYet;
            out.reason = ni != impl->notIndexable.end() ? "Not compared: " + ni->second + "." : "Not analysed for similarity yet.";
            return out;
        }
    }
    std::vector<float> query;
    {
        auto q = conn.prepare ("SELECT vector FROM feature_vectors WHERE id = ?");
        q.bind (1, (std::int64_t) self);
        if (q.step())
            query = fromHalfBlob (q.blob (0), PitchInvariantSummary::dimension);
    }
    if (query.empty())
    {
        out.state = PitchResult::State::notIndexedYet;
        out.reason = "Not analysed for similarity yet.";
        return out;
    }
    std::vector<Hash128> others;
    std::unordered_map<Hash128, double, HashKey> nearScore;
    {
        std::shared_lock<std::shared_mutex> g (impl->lock);
        SearchParams sp;
        sp.k = std::max (1, candidates);
        sp.exclude = self;
        sp.threads = queryThreads();
        for (const auto& n : mi.index->search (query.data(), sp))
            if (auto h = mi.audioOf.find (n.id); h != mi.audioOf.end() && ! (h->second == audio))
                others.push_back (h->second);
        if (auto p = impl->pairs.find (audio); p != impl->pairs.end())
            for (const auto& x : p->second)
                nearScore[x.other] = x.score;
    }
    out.candidates = (int) others.size();
    std::string why;
    const auto selfItem = impl->preparedItem (conn, audio, why);
    const auto selfRep = representative (conn, audio);
    if (! selfItem || ! selfRep)
    {
        out.state = PitchResult::State::notIndexable;
        out.reason = "Could not read this sample: " + why + ".";
        return out;
    }
    const auto selfRoot = rootNoteOf (conn, selfRep->id);
    for (const auto& h : others)
    {
        const auto rep = representative (conn, h);
        if (! rep)
            continue;
        const auto item = impl->preparedItem (conn, h, why);
        if (! item)
        {
            ++out.unreadable;
            continue;
        }
        const auto m = verifyPitchVariant (*selfItem, *item);
        ++out.verified;
        ClassificationEvidence e;
        e.pair.audioA = audio;
        e.pair.audioB = h;
        if (auto ns = nearScore.find (h); ns != nearScore.end())
            e.pair.fingerprintScore = ns->second;
        e.pitch = PitchEvidence { m.effectiveV02(), m.mode, PitchVariantParamsV02::method };
        const auto c = classify (e, impl->opt.thresholds);
        if (! c || (c->kind != Classification::repitchedCopy && c->kind != Classification::sameSoundOtherNote))
            continue;
        PitchEntry pe;
        pe.kind = c->kind;
        pe.confidence = c->confidence;
        pe.sampleId = rep->id;
        pe.filename = rep->filename;
        pe.folder = rep->folder;
        pe.library = rep->library;
        pe.durationMs = rep->durationMs;
        pe.score = c->score.value_or (m.effectiveV02());
        pe.semitones = m.semitones;
        pe.mode = m.mode;
        if (pe.kind == Classification::sameSoundOtherNote)
        {
            const auto notes = notesToShow (selfRoot, rootNoteOf (conn, rep->id), m.semitones);
            pe.noteSelf = notes.a;
            pe.noteOther = notes.b;
        }
        out.entries.push_back (std::move (pe));
    }
    std::sort (out.entries.begin(), out.entries.end(), [] (const PitchEntry& a, const PitchEntry& b) { return a.score > b.score; });
    out.state = PitchResult::State::ok;
    out.milliseconds = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
    return out;
}

namespace {

struct PairHashes
{
    Hash128 lo, hi;
};

sv::Result<PairHashes> pairOf (db::Database& conn, std::int64_t a, std::int64_t b)
{
    std::optional<Hash128> ha, hb;
    for (auto [id, out] : { std::pair<std::int64_t, std::optional<Hash128>*> { a, &ha }, { b, &hb } })
    {
        auto q = conn.prepare ("SELECT audio_hash FROM sample_files WHERE id = ?");
        q.bind (1, id);
        if (! q.step())
            return Error { "unknown_sample", "sample " + std::to_string (id) + " is not in the library" };
        if (q.isNull (0))
            return Error { "not_decoded", "sample " + std::to_string (id) + " has not been decoded" };
        *out = hashOf (q.blob (0));
    }
    if (*ha == *hb)
        return Error { "same_audio", "the two samples have the same decoded audio (\"Same audio\"), not a near-duplicate pair" };
    return before (*ha, *hb) ? PairHashes { *ha, *hb } : PairHashes { *hb, *ha };
}

} // namespace

sv::Result<void> LibrarySimilarity::decide (db::Database& conn, std::int64_t sampleId, std::int64_t otherId, PairDecision decision,
                                            std::optional<double> shownScore)
{
    auto p = pairOf (conn, sampleId, otherId);
    if (! p)
        return p.error();
    const char* word = decision == PairDecision::confirmedDuplicate ? "confirmed_duplicate" : "not_duplicate";
    auto decoderOf = [&] (const Hash128& h) -> std::optional<std::string>
    {
        auto q = conn.prepare ("SELECT decoder FROM feature_vectors WHERE audio_hash = ? AND sample_id IS NULL AND mode = 'spectral' AND algo_version = ?"
                               " AND segment = -1 AND decoder <> ''");
        q.bindBlob (1, h.bytes.data(), 16).bind (2, SpectralSummary::method);
        return q.step() ? std::optional<std::string> (q.text (0)) : std::nullopt;
    };
    try
    {
        db::Transaction t (conn);
        const auto now = nowIso();
        {
            auto q = conn.prepare ("SELECT id, decision FROM near_duplicate_decisions WHERE audio_hash_lo = ? AND audio_hash_hi = ? AND ended_at IS NULL");
            q.bindBlob (1, p->lo.bytes.data(), 16).bindBlob (2, p->hi.bytes.data(), 16);
            if (q.step())
            {
                if (q.text (1) == word)
                    return {};   // already your decision
                const auto id = q.int64 (0);
                q.reset();
                conn.prepare ("UPDATE near_duplicate_decisions SET ended_at = ?, end_reason = 'replaced' WHERE id = ?").bind (1, now).bind (2, id).exec();
            }
        }
        const auto dlo = decoderOf (p->lo), dhi = decoderOf (p->hi);
        conn.prepare ("INSERT INTO near_duplicate_decisions (audio_hash_lo, audio_hash_hi, decision, suggested_by, score, decided_at, decoder_lo, decoder_hi)"
                      " VALUES (?, ?, ?, ?, ?, ?, ?, ?)")
            .bindBlob (1, p->lo.bytes.data(), 16).bindBlob (2, p->hi.bytes.data(), 16).bind (3, word).bind (4, nearMethod)
            .bindOpt (5, shownScore).bind (6, now).bindOpt (7, dlo).bindOpt (8, dhi).exec();
        t.commit();
    }
    catch (const std::exception& e)
    {
        return Error { "write_failed", e.what() };
    }
    std::lock_guard<std::mutex> g (impl->m);
    impl->regroupWanted = true;
    impl->cv.notify_all();
    return {};
}

sv::Result<void> LibrarySimilarity::withdraw (db::Database& conn, std::int64_t sampleId, std::int64_t otherId)
{
    auto p = pairOf (conn, sampleId, otherId);
    if (! p)
        return p.error();
    try
    {
        conn.prepare ("UPDATE near_duplicate_decisions SET ended_at = ?, end_reason = 'withdrawn' WHERE audio_hash_lo = ? AND audio_hash_hi = ? AND ended_at IS NULL")
            .bind (1, nowIso()).bindBlob (2, p->lo.bytes.data(), 16).bindBlob (3, p->hi.bytes.data(), 16).exec();
    }
    catch (const std::exception& e)
    {
        return Error { "write_failed", e.what() };
    }
    std::lock_guard<std::mutex> g (impl->m);
    impl->regroupWanted = true;
    impl->cv.notify_all();
    return {};
}

} // namespace sv::similarity::service
