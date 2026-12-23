#pragma once
// Search (§9, R-9): full-text over names, folders, labels, tags and notes, combined with structured
// filters. Phase 1 understands a deterministic query language (taxonomy words, tempo ranges, notes);
// natural-language search arrives in Phase 5.
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sv::db { class Database; }
namespace sv::library { class Vocabulary; struct Term; }

namespace sv::search {

struct Query
{
    std::string text;
    std::vector<std::int64_t> categories;     // OR; each expands to its subtree
    std::vector<std::int64_t> genres;         // OR
    std::optional<double> bpmMin, bpmMax;
    std::optional<int> pitchClass;
    std::optional<double> durationMinMs, durationMaxMs;
    std::optional<int> minRating;
    bool favouritesOnly = false;
    bool recentlyAddedFirst = false;
    std::optional<std::int64_t> libraryId;
    std::optional<std::string> folderRelPath;  // with libraryId: folder subtree
    std::vector<std::string> statuses;         // empty = everything except trashed
    std::optional<std::int64_t> collectionNodeId;   // originals in a collection node and its sub-nodes
    bool duplicatesOnly = false;                    // byte-identical files (same content hash)
    bool needsReview = false;                       // conflicting evidence, or no confident category
    /** Complete tracks, DJ mixes and long recordings are left out of ordinary sample searches
        (SV-R13); browsing a library or folder shows everything. */
    enum class Music { automatic, include, only } music = Music::automatic;
    std::vector<std::string> contentTypes;          // when set, only these effective content types
    enum class Sort { name, duration, bpm, recent, rating } sort = Sort::name;
    bool descending = false;
    int limit = 200, offset = 0;
    /** The match count when already known (from count()); -1 = unknown. With many matches the name
        index is walked and stops after one page; with none, run() returns immediately. */
    std::int64_t expectedMatches = -1;
    // ---- what was typed in the search field (SV-BETA-013, TypedQuery.h); empty for stored queries ----
    std::string match;                       // full-text expression for the words; empty = made from `text`
    std::string exactText;                   // the whole text: a file with this name is never hidden by its filters
    std::vector<std::int64_t> exactIds;      // those files (Engine::withExactNames); listed first
    bool hideOffline = false;                // leave out files whose library is not connected
    /** Typed inside a smart folder: each narrows the results with its own words and filters. */
    std::vector<Query> also;
};

struct Chip { std::string kind, label, id = {}; };   // id: names the filter, for removing it (TypedQuery.h)
struct ParsedQuery { Query query; std::vector<Chip> chips; };
ParsedQuery parseQueryText (const library::Vocabulary& vocab, std::string_view text);
/** SV-ENG-009: what the bare word "fx" means in a query. Beside a word for a voice (library::saysVoice): Vocal effect. Alone:
    Sound effects. Up to build 36039673 it always meant Vocal effect, so in stored rules (`stored`) the word alone keeps that
    category as well: what a stored search listed because of it stays listed. */
std::vector<library::Term> fxMeaning (const library::Vocabulary& vocab, bool besideVoice, bool stored);

struct Row
{
    std::int64_t id = 0, libraryId = 0;
    std::string filename, extension, folder, libraryName, status;
    std::int64_t durationMs = -1;                   // -1 = not established (pending, unreadable) (SV-R20)
    bool categoryCleared = false;                   // "no category, set by you" (SV-R24)
    bool isMusic = false;                           // a complete track or mix, as searches treat it (SV-R28)
    int sampleRate = 0, bitDepth = 0, channels = 0;
    std::string categoryName, categorySlug, categorySource;
    std::string contentType;                        // effective: the user's choice, else the analysed one
    double categoryConfidence = 0;
    std::optional<double> bpm;
    std::optional<int> rootMidi;
    std::optional<int> pitchClassOnly;     // SV-R34: a pitch class with no established octave (no root note row)
    double contentTypeConfidence = 0;      // 1 when set by you (SV-R33: automatic types below 0.55 are uncertain)
    std::int64_t sizeBytes = -1, mtimeNs = -1;   // the file as last scanned (waveform fingerprint, SV-R32)
    std::optional<std::string> key;
    int rating = 0;
    bool favourite = false;
    std::vector<std::uint8_t> audioHash;
    bool libraryOnline = true;
    /** SV-R44: false when the file was found through a Finder alias or folder link whose target is not
        available now (its drive is not connected, or it was not found): shown as not available, never
        as missing. The reason comes from library::SamplePaths. */
    bool linkAvailable = true;

    bool operator== (const Row&) const = default;   // every field: whether a list has to be made and drawn again (D-61)
};

class Engine
{
public:
    Engine (db::Database& database, const library::Vocabulary& vocabulary) : db (database), vocab (vocabulary) {}
    std::vector<Row> run (const Query& q);
    /** These samples as run() gives them, in this order; ids that are not in the catalogue are left out. */
    std::vector<Row> rows (const std::vector<std::int64_t>& ids);
    std::int64_t count (const Query& q);
    /** q with exactIds filled in: the files whose name (with or without its extension, separators and case
        aside) is q.exactText; also for the queries in q.also. One indexed look-up by the name's first word. */
    Query withExactNames (Query q);
    /** Position of a sample in q's ordered results (0-based), or nothing if q does not return it.
        One query, so keeping a selection across a refresh does not page through the results
        (SV-R26). q.limit and q.offset are ignored. */
    std::optional<std::int64_t> indexOf (const Query& q, std::int64_t sampleId);
    /** The SQL for q and the values it binds. Every string value of q (statuses, content types) is
        bound as a parameter, never written into the text: ?1 is the FTS expression, ?2 the folder,
        ?9 the sample in indexOf, and `params` are bound to ?10, ?11, ... in order (also the FTS expressions of
        q.also). */
    struct Sql { std::string text; std::vector<std::string> params; };
    Sql sqlWithParams (const Query& q, bool countOnly) const;
    /** The SQL text used for q (for tests and EXPLAIN QUERY PLAN; its parameters are in sqlWithParams). */
    std::string sql (const Query& q, bool countOnly) const { return sqlWithParams (q, countOnly).text; }
private:
    /** Rows an index filter selects, from its covering index; cached for this engine's lifetime (the
        app makes a new engine when a scan changes the data). */
    std::int64_t estimate (const std::string& countSql) const;
    std::string narrowing (const Query& q, std::vector<std::string>& params) const;
    db::Database& db;
    const library::Vocabulary& vocab;
    mutable std::map<std::string, std::int64_t> estimates;
};

/** The search-latency benchmark shared by `svault bench-search` and the app's performance check:
    for each case, count then fetch the first page (as the app does), one warm-up run, then timed runs. */
struct BenchmarkCase
{
    std::string name, text;
    std::optional<double> durationMaxMs;
    bool favouritesOnly = false;
    std::optional<std::int64_t> expectedMatches;   // SV-R21: from the data's own ground truth, when known
};
struct BenchmarkResult
{
    std::string name;
    std::int64_t matches = 0;
    std::optional<std::int64_t> expected;           // unset: correctness not checkable (a real library)
    bool correct = true;                            // false when matches != expected: the query failed, whatever its speed
    int runs = 0;
    double p50Ms = 0, p95Ms = 0, maxMs = 0;
};
std::vector<BenchmarkCase> standardBenchmarkCases();
std::vector<BenchmarkResult> runBenchmark (Engine& engine, const library::Vocabulary& vocab, const std::vector<BenchmarkCase>& cases,
                                           int runs, const std::function<bool()>& cancelled = {});
/** Percentile with linear interpolation between ranks (p in 0..1); 0 for an empty set. */
double percentile (std::vector<double> values, double p);

/** FTS5 query text for free words: each word as a quoted prefix term, AND-ed. */
std::string ftsExpression (std::string_view words);

} // namespace sv::search
