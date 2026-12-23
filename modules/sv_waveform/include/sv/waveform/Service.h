#pragma once
// Waveform service (SV-R32, SV-R37). Levels are made on demand, off the interface and audio threads,
// and kept in two bounded caches: memory (least recently used, by bytes) and disk (a rebuildable
// SQLite file, least recently used, by bytes). The interface only ever asks memory: find() takes a
// short lock and never reads the disk or decodes; request() only queues. Workers read the disk cache
// or decode the source (read-only), then report the key as ready. Nothing here runs on the audio
// thread. Entries are keyed by the file's fingerprint and the algorithm version: a changed file or a
// new algorithm is a different key, so nothing outdated is shown, and no library-wide re-analysis
// is ever required.
//
// Rendered sounds (edited samples, D-61): a request can bring a function that makes the levels instead of a file. Those run on
// one thread of their own, one at a time, at the lowest priority, after whatever `holdRenders` names; keepRenders() drops the
// ones nobody looks at any more. Same memory and disk caches and limits; the key names the render, so it never goes out of date.
#include "sv/waveform/Levels.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace sv::db { class Database; }

namespace sv::waveform {

struct Request
{
    std::string key;                       // fingerprint (see makeKey)
    std::filesystem::path file;            // the source, opened read-only
    std::int64_t expectedSize = -1;        // the fingerprint's size and modification time: a file that
    std::int64_t expectedMtimeNs = -1;     // no longer matches is drawn but not cached (stale)
    int priority = 0;                      // higher first; equal priorities newest first
    /** Makes the levels itself (a rendered sound); `file` is not used. On the render thread. It asks `unwanted` between its
        steps and returns nothing when it answers true; that call also waits while something more urgent runs. Null with the reason in
        `error` when it cannot be made. Equal priorities: oldest first (the rows from the top). */
    using Unwanted = std::function<bool()>;
    std::function<std::shared_ptr<const Levels> (const Unwanted& unwanted, std::string& error)> make;
};

/** "<audio hash hex>:<size>:<mtime ns>": changes whenever the file's content or identity does. */
std::string makeKey (const std::vector<std::uint8_t>& audioHash, std::int64_t size, std::int64_t mtimeNs);

struct Options
{
    std::filesystem::path diskCache;                  // empty: memory only
    std::uint64_t diskCapBytes = 1024ull << 20;       // 1 GiB
    std::size_t memoryCapBytes = 96u << 20;           // 96 MiB
    int workers = 2;
    /** True while something more urgent is being made (a sound to be heard, an edit): renders wait. Called on the render thread. */
    std::function<bool()> holdRenders;
    std::thread::id interfaceThread;                  // disk and decoding there are counted as violations
    /** Failure reasons that may pass (the file not reachable, a read error) are tried again when
        asked for after this long; the others (the file does not decode) are not, while the service
        runs. */
    std::chrono::milliseconds retryTransientAfter { 20000 };
    /** Test hook: called on a worker once the source is open, before decoding (to slow generation
        down, or to change the file under the reader as a failing drive would). */
    std::function<void (const Request&)> beforeDecodeForTests;
    /** Test hook: true makes the next cache read fail as a damaged file would (SV-R40). */
    std::function<bool()> diskFaultForTests;
};

/** Every counter since the service started (SV-R37: what the interface asked and what it cost). */
struct Counters
{
    std::int64_t lookups = 0, memoryHits = 0, memoryMisses = 0;
    std::int64_t requests = 0, requestsMerged = 0;          // queued, and duplicates of queued keys
    std::int64_t diskReads = 0, diskHits = 0, diskWrites = 0;
    std::int64_t generations = 0, generationFailures = 0, staleSources = 0;
    std::int64_t generationsIncomplete = 0;                 // decoded fewer frames than the file declares (not cached on disk)
    std::int64_t retriesAfterFailure = 0;                   // transient failures asked for again after the wait
    std::map<std::string, std::int64_t> failuresByReason;   // reason code -> count (no file names)
    std::int64_t renders = 0, renderFailures = 0, rendersDropped = 0;   // rendered sounds: made, impossible, no longer wanted
    std::int64_t memoryEvictions = 0, diskEvictions = 0, outdatedRemoved = 0;
    std::int64_t diskRejected = 0;                          // SV-R40: entries that failed validation (removed, made again)
    std::int64_t diskErrors = 0;                            // SV-R40: cache file errors while reading or writing
    std::int64_t diskRebuilt = 0;                           // SV-R40: a damaged cache file set aside and started again
    bool diskDisabled = false;                              // SV-R40: the cache file failed in this session; memory only
    std::int64_t interfaceThreadDiskOrDecode = 0;           // must stay 0
    double generationMsTotal = 0, generationMsMax = 0, diskReadMsMax = 0;
    std::int64_t memoryBytes = 0, memoryEntries = 0, diskBytes = 0;
};

class Service
{
public:
    Service (Options options, std::function<void (const std::string& key)> ready);
    ~Service();
    Service (const Service&) = delete;
    Service& operator= (const Service&) = delete;

    /** Memory only; never blocks on the disk or decoding. */
    std::shared_ptr<const Levels> find (const std::string& key);
    /** Queue a key (merged with a queued request for the same key, keeping the higher priority). */
    void request (Request r);
    /** The rendered sounds still wanted: waiting ones that are not named are forgotten, a running one is stopped. */
    void keepRenders (const std::set<std::string>& keys);
    /** Why a key could not be made (empty when it was not tried or succeeded). */
    std::string failure (const std::string& key);
    /** The reason code of a failure message ("decode_error", "not_available", ...). */
    static std::string reasonCode (const std::string& failure);
    Counters counters() const;
    /** Waits until no request is queued or running (tests, renderings). False on timeout. */
    bool waitIdle (std::chrono::milliseconds timeout);

private:
    struct Entry { std::shared_ptr<const Levels> levels; std::list<std::string>::iterator lru; std::size_t bytes; };
    Options opts;
    std::function<void (const std::string&)> onReady;
    mutable std::mutex m;
    std::condition_variable wake, idle;
    std::unordered_map<std::string, Entry> memory;
    std::list<std::string> lru;                // front = most recent
    std::size_t memBytes = 0;
    std::deque<Request> queue;
    std::set<std::string> running;
    std::deque<Request> renderQueue;           // requests with `make`
    std::condition_variable renderWake;
    std::string rendering;                     // the one being made
    std::atomic<bool> renderUnwanted { false };
    std::thread renderThread;                  // started by the first such request
    void renderer();
    bool nothingLeft() const { return queue.empty() && renderQueue.empty() && running.empty() && delivering == 0; }
    int delivering = 0;                        // ready callbacks not yet returned (waitIdle waits for them)
    struct Failure { std::string message, code; std::chrono::steady_clock::time_point at; };
    std::unordered_map<std::string, Failure> failures;
    std::int64_t sequence = 0;
    bool stopping = false;
    Counters c;
    std::vector<std::thread> threads;
    std::mutex diskMutex;                      // one writer at a time on the cache file
    std::unique_ptr<db::Database> disk;
    bool openDisk();                           // creates or checks the cache; false when it cannot be used
    void diskFailed (const char* where);       // diskMutex held: stop using the file for this session

    void worker();
    void insert (const std::string& key, std::shared_ptr<const Levels> l);   // lock held
    std::shared_ptr<const Levels> readDisk (const std::string& key);
    void writeDisk (const std::string& key, const Levels& l);
    std::shared_ptr<const Levels> generate (const Request& r, bool& stale, bool& incomplete, std::string& error);
    bool onInterfaceThread() const { return opts.interfaceThread != std::thread::id() && std::this_thread::get_id() == opts.interfaceThread; }
};

} // namespace sv::waveform
