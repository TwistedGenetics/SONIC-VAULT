#include "sv/search/SmartQuery.h"
#include "sv/search/TypedQuery.h"
#include "sv/library/NameParser.h"
#include "sv/db/Database.h"
#include <functional>
#include <unordered_set>
#include <algorithm>
#include <cmath>
#include <set>

namespace sv::search {

namespace {
const char* musicName (Query::Music m)
{
    switch (m) { case Query::Music::include: return "include"; case Query::Music::only: return "only"; default: return "automatic"; }
}
const char* sortName (Query::Sort s)
{
    switch (s)
    {
        case Query::Sort::duration: return "duration"; case Query::Sort::bpm: return "bpm";
        case Query::Sort::recent: return "recent"; case Query::Sort::rating: return "rating"; default: return "name";
    }
}
json::Value strings (const std::vector<std::string>& v)
{
    auto a = json::Value::array();
    for (auto& s : v) a.push (s);
    return a;
}
} // namespace

json::Value toJson (const SmartQuery& q)
{
    auto o = json::Value::object();
    o.set ("version", q.textExact ? 3 : q.match == SmartQuery::Match::any ? 2 : 1);   // all: unchanged version 1 output
    if (! q.text.empty()) o.set ("text", q.text);
    if (! q.categories.empty()) o.set ("categories", strings (q.categories));
    if (! q.genres.empty()) o.set ("genres", strings (q.genres));
    if (q.bpmMin) o.set ("bpmMin", *q.bpmMin);
    if (q.bpmMax) o.set ("bpmMax", *q.bpmMax);
    if (q.pitchClass) o.set ("pitchClass", *q.pitchClass);
    if (q.durationMinMs) o.set ("durationMinMs", *q.durationMinMs);
    if (q.durationMaxMs) o.set ("durationMaxMs", *q.durationMaxMs);
    if (q.minRating) o.set ("minRating", *q.minRating);
    if (q.favouritesOnly) o.set ("favouritesOnly", true);
    if (q.libraryUuid) o.set ("library", *q.libraryUuid);
    if (q.folderRelPath) o.set ("folder", *q.folderRelPath);
    if (q.duplicatesOnly) o.set ("duplicatesOnly", true);
    if (q.needsReview) o.set ("needsReview", true);
    if (q.music != Query::Music::automatic) o.set ("music", musicName (q.music));
    if (! q.contentTypes.empty()) o.set ("contentTypes", strings (q.contentTypes));
    if (q.sort != Query::Sort::name) o.set ("sort", sortName (q.sort));
    if (q.descending) o.set ("descending", true);
    if (q.match == SmartQuery::Match::any) o.set ("match", "any");
    if (q.textExact) o.set ("textMode", "exact");
    return o;
}

SmartParse smartQueryFromJson (const json::Value& v)
{
    SmartParse r;
    auto bad = [&] (std::string m) { r.query.reset(); r.error = std::move (m); return r; };
    if (! v.isObject()) return bad ("a stored query must be a JSON object");
    std::set<std::string> seen;
    for (auto& [k, _] : v.members())
        if (! seen.insert (k).second) return bad ("the stored query names \"" + k + "\" twice");
    const auto& ver = v["version"];
    if (! ver.isNull())
    {
        if (! ver.isNumber() || ver.asNumber() != std::floor (ver.asNumber()) || ver.asNumber() < 1)
            return bad ("the stored query's version is not a whole number");
        if (ver.asNumber() > smartQueryVersion)
        {
            r.newerVersion = true;
            return bad ("the stored query was written by a newer version (query version " + json::write (ver)
                        + "; this version reads " + std::to_string (smartQueryVersion) + ")");
        }
    }
    SmartQuery q;
    auto number = [&] (const json::Value& x, const std::string& k, std::optional<double>& out) -> bool
    {
        if (! x.isNumber() || ! std::isfinite (x.asNumber())) { r.error = "\"" + k + "\" must be a number"; return false; }
        out = x.asNumber();
        return true;
    };
    auto integer = [&] (const json::Value& x, const std::string& k, std::optional<int>& out, int lo, int hi) -> bool
    {
        if (! x.isNumber() || x.asNumber() != std::floor (x.asNumber()) || x.asNumber() < lo || x.asNumber() > hi)
        { r.error = "\"" + k + "\" must be a whole number from " + std::to_string (lo) + " to " + std::to_string (hi); return false; }
        out = (int) x.asNumber();
        return true;
    };
    auto flag = [&] (const json::Value& x, const std::string& k, bool& out) -> bool
    {
        if (! x.isBool()) { r.error = "\"" + k + "\" must be true or false"; return false; }
        out = x.asBool();
        return true;
    };
    auto text = [&] (const json::Value& x, const std::string& k, std::string& out) -> bool
    {
        if (! x.isString()) { r.error = "\"" + k + "\" must be text"; return false; }
        out = x.asString();
        return true;
    };
    auto list = [&] (const json::Value& x, const std::string& k, std::vector<std::string>& out) -> bool
    {
        if (! x.isArray()) { r.error = "\"" + k + "\" must be a list of text"; return false; }
        for (auto& e : x.items())
        {
            if (! e.isString() || e.asString().empty()) { r.error = "\"" + k + "\" must be a list of text"; return false; }
            out.push_back (e.asString());
        }
        return true;
    };
    for (auto& [k, x] : v.members())
    {
        bool ok = true;
        if (k == "version") continue;
        else if (k == "text") ok = text (x, k, q.text);
        else if (k == "categories") ok = list (x, k, q.categories);
        else if (k == "genres") ok = list (x, k, q.genres);
        else if (k == "bpmMin") ok = number (x, k, q.bpmMin);
        else if (k == "bpmMax") ok = number (x, k, q.bpmMax);
        else if (k == "pitchClass") ok = integer (x, k, q.pitchClass, 0, 11);
        else if (k == "durationMinMs") ok = number (x, k, q.durationMinMs);
        else if (k == "durationMaxMs") ok = number (x, k, q.durationMaxMs);
        else if (k == "minRating") ok = integer (x, k, q.minRating, 0, 5);
        else if (k == "favouritesOnly") ok = flag (x, k, q.favouritesOnly);
        else if (k == "library") { std::string s; ok = text (x, k, s); q.libraryUuid = s; }
        else if (k == "folder") { std::string s; ok = text (x, k, s); q.folderRelPath = s; }
        else if (k == "duplicatesOnly") ok = flag (x, k, q.duplicatesOnly);
        else if (k == "needsReview") ok = flag (x, k, q.needsReview);
        else if (k == "contentTypes")
        {
            // Only the schema's content types (0003). Search builds this list into its SQL text, so
            // anything else from a stored query or a backup file is refused here.
            static const char* known[] = { "one_shot", "break", "loop", "multisample", "track", "dj_mix", "long_recording", "unknown" };
            ok = list (x, k, q.contentTypes);
            for (auto& t : q.contentTypes)
                if (ok && std::find_if (std::begin (known), std::end (known), [&] (const char* n) { return t == n; }) == std::end (known))
                { r.error = "\"contentTypes\" has an unknown content type: \"" + t + "\""; ok = false; }
        }
        else if (k == "descending") ok = flag (x, k, q.descending);
        else if (k == "match")
        {
            std::string s; ok = text (x, k, s);
            if (ok && s == "all") q.match = SmartQuery::Match::all;
            else if (ok && s == "any") q.match = SmartQuery::Match::any;
            else if (ok) { r.error = "\"match\" must be all or any"; ok = false; }
        }
        else if (k == "music")
        {
            std::string s; ok = text (x, k, s);
            if (ok && s == "automatic") q.music = Query::Music::automatic;
            else if (ok && s == "include") q.music = Query::Music::include;
            else if (ok && s == "only") q.music = Query::Music::only;
            else if (ok) { r.error = "\"music\" must be automatic, include or only"; ok = false; }
        }
        else if (k == "sort")
        {
            std::string s; ok = text (x, k, s);
            static const std::pair<const char*, Query::Sort> sorts[] = { { "name", Query::Sort::name }, { "duration", Query::Sort::duration },
                { "bpm", Query::Sort::bpm }, { "recent", Query::Sort::recent }, { "rating", Query::Sort::rating } };
            bool found = false;
            for (auto& [n, so] : sorts) if (ok && s == n) { q.sort = so; found = true; }
            if (ok && ! found) { r.error = "\"sort\" must be name, duration, bpm, recent or rating"; ok = false; }
        }
        else if (k == "textMode" && ver.isNumber() && ver.asNumber() >= 3)
        {
            std::string s; ok = text (x, k, s);
            if (ok && s != "exact") { r.error = "\"textMode\" must be exact"; ok = false; }
            q.textExact = ok;
        }
        else return bad ("the stored query has a rule this version does not know: \"" + k + "\"");
        if (! ok) { r.query.reset(); return r; }
    }
    if (q.bpmMin && q.bpmMax && *q.bpmMin > *q.bpmMax) return bad ("the tempo range is empty (bpmMin is above bpmMax)");
    if (q.durationMinMs && q.durationMaxMs && *q.durationMinMs > *q.durationMaxMs) return bad ("the length range is empty");
    if (q.folderRelPath && ! q.libraryUuid) return bad ("a folder rule needs a library");
    r.query = std::move (q);
    return r;
}

SmartParse parseSmartQuery (std::string_view jsonText)
{
    json::ParseError pe;
    const auto v = json::parse (jsonText, &pe);
    if (! v)
    {
        SmartParse r;
        r.error = "the stored query is not valid JSON (" + pe.message + " at character " + std::to_string (pe.offset) + ")";
        return r;
    }
    return smartQueryFromJson (*v);
}

namespace {
CompiledSmartQuery compileAny (const SmartQuery& sq, db::Database& db, const library::Vocabulary& vocab);
}

CompiledSmartQuery compile (const SmartQuery& sq, db::Database& db, const library::Vocabulary& vocab)
{
    if (sq.match == SmartQuery::Match::any) return compileAny (sq, db, vocab);
    CompiledSmartQuery c;
    if (sq.textExact)
    {
        TypedOptions plain;
        plain.mode = TypedMode::text;
        c.query = parseTyped (vocab, sq.text, plain).query;
        c.query.exactText.clear();          // rules, not a search for one file
    }
    else c.query = parseQueryText (vocab, sq.text).query;
    Query& q = c.query;
    for (auto& slug : sq.categories)
    {
        if (auto t = vocab.bySlug ("category", slug))
        { if (std::find (q.categories.begin(), q.categories.end(), t->taxonId) == q.categories.end()) q.categories.push_back (t->taxonId); }
        else c.problems.push_back ("category \"" + slug + "\" does not exist in this library database");
    }
    for (auto& slug : sq.genres)
    {
        if (auto t = vocab.bySlug ("genre", slug))
        { if (std::find (q.genres.begin(), q.genres.end(), t->taxonId) == q.genres.end()) q.genres.push_back (t->taxonId); }
        else c.problems.push_back ("genre \"" + slug + "\" does not exist in this library database");
    }
    if (sq.bpmMin || sq.bpmMax) { q.bpmMin = sq.bpmMin; q.bpmMax = sq.bpmMax; }
    if (sq.pitchClass) q.pitchClass = sq.pitchClass;
    if (sq.durationMinMs) q.durationMinMs = sq.durationMinMs;
    if (sq.durationMaxMs) q.durationMaxMs = sq.durationMaxMs;
    if (sq.minRating) q.minRating = sq.minRating;
    if (sq.favouritesOnly) q.favouritesOnly = true;
    if (sq.libraryUuid)
    {
        auto st = db.prepare ("SELECT id FROM libraries WHERE uuid = ?1");
        st.bind (1, *sq.libraryUuid);
        if (st.step()) { q.libraryId = st.int64 (0); q.folderRelPath = sq.folderRelPath; }
        else c.problems.push_back ("library " + *sq.libraryUuid + " is not registered in this library database");
    }
    if (sq.duplicatesOnly) q.duplicatesOnly = true;
    if (sq.needsReview) q.needsReview = true;
    if (sq.music != Query::Music::automatic) q.music = sq.music;
    for (auto& t : sq.contentTypes)
        if (std::find (q.contentTypes.begin(), q.contentTypes.end(), t) == q.contentTypes.end()) q.contentTypes.push_back (t);
    if (sq.sort != Query::Sort::name) q.sort = sq.sort;
    if (sq.descending) q.descending = true;
    return c;
}

namespace {
CompiledSmartQuery compileAny (const SmartQuery& sq, db::Database& db, const library::Vocabulary& vocab)
{
    CompiledSmartQuery c;
    c.match = SmartQuery::Match::any;
    // The scope: every result is inside it, and its order is the order of the results.
    SmartQuery scopeOnly;
    scopeOnly.libraryUuid = sq.libraryUuid;
    scopeOnly.folderRelPath = sq.folderRelPath;
    scopeOnly.music = sq.music;
    scopeOnly.sort = sq.sort;
    scopeOnly.descending = sq.descending;
    auto scope = compile (scopeOnly, db, vocab);
    c.query = scope.query;
    c.problems = scope.problems;
    // Each alternative is the scope with one rule, compiled exactly as an all-query with that rule.
    auto alternative = [&] (const std::function<void (SmartQuery&)>& rule)
    {
        SmartQuery one = scopeOnly;
        rule (one);
        auto compiled = compile (one, db, vocab);
        for (auto& p : compiled.problems)
            if (std::find (c.problems.begin(), c.problems.end(), p) == c.problems.end()) c.problems.push_back (p);
        c.anyOf.push_back (compiled.query);
    };
    if (! sq.text.empty()) alternative ([&] (SmartQuery& o) { o.text = sq.text; o.textExact = sq.textExact; });
    if (! sq.categories.empty()) alternative ([&] (SmartQuery& o) { o.categories = sq.categories; });
    if (! sq.genres.empty()) alternative ([&] (SmartQuery& o) { o.genres = sq.genres; });
    if (sq.bpmMin || sq.bpmMax) alternative ([&] (SmartQuery& o) { o.bpmMin = sq.bpmMin; o.bpmMax = sq.bpmMax; });
    if (sq.pitchClass) alternative ([&] (SmartQuery& o) { o.pitchClass = sq.pitchClass; });
    if (sq.durationMinMs || sq.durationMaxMs) alternative ([&] (SmartQuery& o) { o.durationMinMs = sq.durationMinMs; o.durationMaxMs = sq.durationMaxMs; });
    if (sq.minRating) alternative ([&] (SmartQuery& o) { o.minRating = sq.minRating; });
    if (sq.favouritesOnly) alternative ([&] (SmartQuery& o) { o.favouritesOnly = true; });
    if (! sq.contentTypes.empty()) alternative ([&] (SmartQuery& o) { o.contentTypes = sq.contentTypes; });
    if (sq.duplicatesOnly) alternative ([&] (SmartQuery& o) { o.duplicatesOnly = true; });
    if (sq.needsReview) alternative ([&] (SmartQuery& o) { o.needsReview = true; });
    return c;
}
} // namespace

std::vector<std::int64_t> resultIds (Engine& engine, const CompiledSmartQuery& c)
{
    if (c.match == SmartQuery::Match::all || c.anyOf.empty()) return allResultIds (engine, c.query);
    std::unordered_set<std::int64_t> matched;
    for (auto& alt : c.anyOf)
        for (auto id : allResultIds (engine, alt)) matched.insert (id);
    std::vector<std::int64_t> out;
    if (matched.empty()) return out;
    out.reserve (matched.size());
    for (auto id : allResultIds (engine, c.query))
        if (matched.count (id) != 0) out.push_back (id);
    return out;
}

std::int64_t resultCount (Engine& engine, const CompiledSmartQuery& c)
{
    if (c.match == SmartQuery::Match::all || c.anyOf.empty()) return engine.count (c.query);
    return (std::int64_t) resultIds (engine, c).size();
}

std::vector<Row> resultRows (Engine& engine, const CompiledSmartQuery& c)
{
    auto all = [&engine] (Query q)
    {
        const auto n = engine.count (q);
        if (n <= 0) return std::vector<Row>();
        q.offset = 0;
        q.limit = (int) std::min<std::int64_t> (n, 1 << 30);
        q.expectedMatches = n;
        return engine.run (q);
    };
    if (c.match == SmartQuery::Match::all || c.anyOf.empty()) return all (c.query);
    std::unordered_set<std::int64_t> matched;
    for (auto& alt : c.anyOf)
        for (auto id : allResultIds (engine, alt)) matched.insert (id);
    std::vector<Row> out;
    if (matched.empty()) return out;
    for (auto& r : all (c.query))
        if (matched.count (r.id) != 0) out.push_back (std::move (r));
    return out;
}

std::vector<std::int64_t> allResultIds (Engine& engine, Query q)
{
    const auto n = engine.count (q);
    std::vector<std::int64_t> ids;
    if (n <= 0) return ids;
    q.offset = 0;
    q.limit = (int) std::min<std::int64_t> (n, 1 << 30);
    q.expectedMatches = n;
    for (auto& r : engine.run (q)) ids.push_back (r.id);
    return ids;
}

} // namespace sv::search
