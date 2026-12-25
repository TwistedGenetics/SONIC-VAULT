#pragma once
// Stored query definitions for smart folders and saved searches (Stream B). A SmartQuery is what the
// user typed plus the structured rules of the smart folder editor; compile() turns it into the same
// search::Query the search bar runs, so a smart folder always returns exactly the results of the
// equivalent search. Rules refer to taxonomy slugs and library UUIDs, not row ids, so a definition
// stays valid in a backup restored into another database.
//
// JSON form (stored in saved_queries.query_json), version 1:
//   {"version":1,"text":"breaks 165-180","categories":["bass.reese"],"genres":["jungle"],
//    "bpmMin":170,"bpmMax":176,"pitchClass":6,"durationMinMs":0,"durationMaxMs":300,"minRating":3,
//    "favouritesOnly":true,"library":"<uuid>","folder":"Bass/Reese","duplicatesOnly":true,
//    "needsReview":true,"music":"automatic|include|only","contentTypes":["loop"],
//    "sort":"name|duration|bpm|recent|rating","descending":true}
// Every member except "version" is optional; defaults are omitted when written. Phase 1 stored
// {"text":"..."} without a version, which reads as version 1. Unknown members are refused rather than
// ignored, so a rule is never silently dropped.
//
// Version 2 adds "match":"any" (owner decision D-38: All or Any of the rules). A definition with
// match = all is still written as version 1, byte for byte as before; one with match = any is written as
// version 2, so a build that reads only version 1 reports it as written by a newer version.
// Any: the scope (library and folder, "music", "sort", "descending") applies to every result; each other
// rule is one alternative: the words (with what the text itself implies), the categories (any of them),
// the genres (any of them), the tempo range, the note, the length range, the minimum rating, favourites,
// content types, duplicates, needs review. A sample matches when it matches any alternative. With no
// alternative the result is the whole scope, as with all.
//
// Version 3 adds "textMode":"exact" (SV-BETA-013): the text is plain words. Written only when the text would
// otherwise be read differently ("Test123" as a tempo); every other definition is written as before.
#include "sv/search/Search.h"
#include "sv/core/Json.h"
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sv::db { class Database; }
namespace sv::library { class Vocabulary; }

namespace sv::search {

inline constexpr int smartQueryVersion = 3;

struct SmartQuery
{
    std::string text;
    std::vector<std::string> categories;    // category slugs, each with its subtree ("bass.reese")
    std::vector<std::string> genres;        // genre slugs ("jungle", "drum-bass")
    std::optional<double> bpmMin, bpmMax;
    std::optional<int> pitchClass;          // 0 = C
    std::optional<double> durationMinMs, durationMaxMs;
    std::optional<int> minRating;
    bool favouritesOnly = false;
    std::optional<std::string> libraryUuid;
    std::optional<std::string> folderRelPath;   // with libraryUuid: that folder and its sub-folders
    bool duplicatesOnly = false;
    bool needsReview = false;
    Query::Music music = Query::Music::automatic;
    std::vector<std::string> contentTypes;
    Query::Sort sort = Query::Sort::name;
    bool descending = false;
    enum class Match { all, any } match = Match::all;   // D-38
    bool textExact = false;                 // the text is plain words: none of it becomes a filter (SV-BETA-013)
    bool operator== (const SmartQuery&) const = default;
};

json::Value toJson (const SmartQuery& q);

struct SmartParse
{
    std::optional<SmartQuery> query;
    std::string error;            // set when query is empty
    bool newerVersion = false;    // the definition was written by a newer format version
};
SmartParse smartQueryFromJson (const json::Value& v);
SmartParse parseSmartQuery (std::string_view jsonText);

struct CompiledSmartQuery
{
    /** match = all: the query itself. match = any: the scope alone, which orders the results. */
    Query query;
    SmartQuery::Match match = SmartQuery::Match::all;
    /** match = any: one query per alternative (scope included); the union of their results. */
    std::vector<Query> anyOf;
    /** Rules that cannot be applied in this database (a category, genre or library that does not
        exist). When not empty the query must not be run: its results would be wider than the rules. */
    std::vector<std::string> problems;
    bool ok() const { return problems.empty(); }
};
/** The search::Query for q: the parsed text, then each structured rule added (categories, genres) or
    set (every other rule replaces what the text implied). limit/offset are the Query defaults. */
CompiledSmartQuery compile (const SmartQuery& q, db::Database& db, const library::Vocabulary& vocab);

/** All results of a compiled query in its order (no paging). */
std::vector<std::int64_t> allResultIds (Engine& engine, Query q);

/** Every result of a compiled smart query, in order. all: the query's results. any: the samples that
    match at least one alternative, in the order the scope query gives them (the search engine's own
    order), each once. */
std::vector<std::int64_t> resultIds (Engine& engine, const CompiledSmartQuery& c);
/** How many results resultIds gives (all: the engine's count, without fetching the rows). */
std::int64_t resultCount (Engine& engine, const CompiledSmartQuery& c);
/** The rows of resultIds, in the same order: what the browser lists for a smart folder that matches Any
    (the search engine pages All queries itself). */
std::vector<Row> resultRows (Engine& engine, const CompiledSmartQuery& c);

} // namespace sv::search
