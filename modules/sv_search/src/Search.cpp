#include "sv/search/Search.h"
#include "sv/library/NameParser.h"
#include "sv/db/Database.h"
#include "sv/core/Util.h"
#include <algorithm>
#include <chrono>
#include <cctype>
#include <cmath>
#include <sstream>
#include <unordered_map>

namespace sv::search {

std::string ftsExpression (std::string_view words)
{
    std::string out;
    for (auto& t : library::tokenize (words))
    {
        std::string w;
        for (char c : t.lower) if (c != '"') w += c;
        if (w.empty() || w == "&") continue;
        if (! out.empty()) out += " AND ";
        out += "\"" + w + "\"*";
    }
    return out;
}

static std::string fmt (double v) { std::ostringstream o; o << v; return o.str(); }

std::vector<library::Term> fxMeaning (const library::Vocabulary& vocab, bool besideVoice, bool stored)
{
    std::vector<library::Term> out;
    if (! besideVoice) if (auto t = vocab.bySlug ("category", "fx")) out.push_back (*t);
    if (besideVoice || stored) if (auto t = vocab.bySlug ("category", "vocals.fx")) out.push_back (*t);
    return out;
}

ParsedQuery parseQueryText (const library::Vocabulary& vocab, std::string_view text)
{
    ParsedQuery pq;
    auto tokens = library::tokenize (text);
    std::vector<bool> used (tokens.size(), false);
    std::vector<std::string> catNames, genreNames;
    std::vector<std::size_t> namedWords;
    static const char* stop[] = { "and", "&", "with", "in", "around", "about", "approx", "the", "a", "of", "to", "bpm", "at", "~" };
    auto isStop = [&] (const std::string& w) { return std::find (std::begin (stop), std::end (stop), w) != std::end (stop); };

    for (std::size_t i = 0; i < tokens.size(); ++i)
    {
        const auto& w = tokens[i].lower;
        // "tracks", "mixes", "reference": search the music that ordinary searches leave out (SV-R13).
        if (w == "track" || w == "tracks") { pq.query.contentTypes.push_back ("track"); used[i] = true; pq.chips.push_back ({ "type", "Tracks" }); continue; }
        if (w == "mixes" || w == "djmix" || w == "djmixes") { pq.query.contentTypes.push_back ("dj_mix"); used[i] = true; pq.chips.push_back ({ "type", "DJ mixes" }); continue; }
        if (w == "reference") { pq.query.music = Query::Music::only; used[i] = true; pq.chips.push_back ({ "type", "Reference music" }); continue; }
        const bool isNum = ! w.empty() && std::all_of (w.begin(), w.end(), [] (char c) { return std::isdigit ((unsigned char) c); });
        if (isNum && w.size() <= 3)
        {
            const int n = std::stoi (w);
            // "160-180" / "160 to 180" (the separator is dropped by the tokenizer, so look ahead).
            if (i + 1 < tokens.size() && n >= 40 && n <= 300)
            {
                std::size_t j = i + 1;
                if (j < tokens.size() && tokens[j].lower == "to") ++j;
                const auto& w2 = j < tokens.size() ? tokens[j].lower : std::string();
                const bool num2 = ! w2.empty() && w2.size() <= 3 && std::all_of (w2.begin(), w2.end(), [] (char c) { return std::isdigit ((unsigned char) c); });
                if (num2 && std::stoi (w2) > n && std::stoi (w2) <= 300)
                {
                    pq.query.bpmMin = n; pq.query.bpmMax = std::stoi (w2);
                    for (std::size_t k = i; k <= j; ++k) used[k] = true;
                    i = j; continue;
                }
            }
            if (n >= 40 && n <= 300)
            {
                const bool around = i > 0 && (tokens[i - 1].lower == "around" || tokens[i - 1].lower == "about" || tokens[i - 1].lower == "approx");
                const bool exactBpm = i + 1 < tokens.size() && tokens[i + 1].lower == "bpm";
                const double spread = around ? 10 : exactBpm ? 2 : 5;
                pq.query.bpmMin = n - spread; pq.query.bpmMax = n + spread;
                used[i] = true; continue;
            }
        }
    }
    if (pq.query.bpmMin) pq.chips.push_back ({ "tempo", "Tempo " + fmt (*pq.query.bpmMin) + "\xE2\x80\x93" + fmt (*pq.query.bpmMax) });

    const bool voice = library::saysVoice (tokens);
    // Taxonomy phrases (longest first).
    for (std::size_t i = 0; i < tokens.size(); ++i)
    {
        if (used[i]) continue;
        for (int len = vocab.maxWords(); len >= 1; --len)
        {
            if (i + (std::size_t) len > tokens.size()) continue;
            std::string phrase;
            bool ok = true;
            for (int k = 0; k < len; ++k) { if (used[i + (std::size_t) k]) { ok = false; break; } if (k) phrase += ' '; phrase += tokens[i + (std::size_t) k].lower; }
            if (! ok) continue;
            const auto* terms = vocab.lookup (phrase);
            // Plurals, including the last word of a phrase: "drum loops" means drum loops, not "drums
            // or loops" (SV-R21: the benchmark's expected counts caught this).
            if (! terms && phrase.size() > 3 && phrase.back() == 's') terms = vocab.lookup (phrase.substr (0, phrase.size() - 1));
            if (! terms) continue;
            bool took = false, named = false;
            if (phrase == "fx")        // SV-ENG-009
            {
                for (auto& t : fxMeaning (vocab, voice, true))
                    if (std::find (pq.query.categories.begin(), pq.query.categories.end(), t.taxonId) == pq.query.categories.end())
                    { pq.query.categories.push_back (t.taxonId); catNames.push_back (t.name); }
                used[i] = true;
                break;
            }
            for (auto& t : *terms)
            {
                if (t.kind == "category" && std::find (pq.query.categories.begin(), pq.query.categories.end(), t.taxonId) == pq.query.categories.end())
                { pq.query.categories.push_back (t.taxonId); catNames.push_back (t.name); took = true; named = t.named; break; }
            }
            // A named instance ("amen") narrows to files that name it, within its category.
            if (named) { for (int k = 0; k < len; ++k) namedWords.push_back (i + (std::size_t) k); }
            for (auto& t : *terms)
                if (t.kind == "genre" && ! took && std::find (pq.query.genres.begin(), pq.query.genres.end(), t.taxonId) == pq.query.genres.end())
                { pq.query.genres.push_back (t.taxonId); std::string n = t.name; if (! n.empty()) n[0] = (char) std::toupper ((unsigned char) n[0]); genreNames.push_back (n); took = true; break; }
            if (took) { for (int k = 0; k < len; ++k) used[i + (std::size_t) k] = true; break; }
        }
    }
    // Notes ("F#", "Gm"): filter on the root note's pitch class.
    static const int pcs[] = { 9, 11, 0, 2, 4, 5, 7 };
    static const char* names[] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
    for (std::size_t i = 0; i < tokens.size(); ++i)
    {
        if (used[i]) continue;
        const auto& o = tokens[i].original;
        if (o.size() >= 1 && o.size() <= 3 && o[0] >= 'A' && o[0] <= 'G' && (o.size() == 1 || o[1] == '#' || o[1] == 'b' || o[1] == 'm'))
        {
            if (o.size() == 1 && tokens.size() == 1) continue;   // a single letter alone is just text
            int pc = pcs[o[0] - 'A'];
            if (o.size() >= 2 && o[1] == '#') pc = (pc + 1) % 12;
            if (o.size() >= 2 && o[1] == 'b') pc = (pc + 11) % 12;
            pq.query.pitchClass = pc;
            pq.chips.push_back ({ "note", std::string ("Note: ") + names[pc] });
            used[i] = true;
        }
    }
    if (! catNames.empty())
    {
        std::string s;
        for (auto& n : catNames) { if (! s.empty()) s += ", "; s += n; }
        pq.chips.insert (pq.chips.begin(), { "category", s });
    }
    for (auto& g : genreNames) pq.chips.push_back ({ "genre", "Genre: " + g });
    for (auto i : namedWords) used[i] = false;
    std::string rest;
    for (std::size_t i = 0; i < tokens.size(); ++i)
        if (! used[i] && ! isStop (tokens[i].lower)) { if (! rest.empty()) rest += ' '; rest += tokens[i].lower; }
    pq.query.text = rest;
    return pq;
}

/** The full-text expression of q's words. */
static std::string matchOf (const Query& q) { return q.match.empty() ? ftsExpression (q.text) : q.match; }

static std::string idList (const std::vector<std::int64_t>& ids)
{
    std::string s;
    for (auto id : ids) { if (! s.empty()) s += ','; s += std::to_string (id); }
    return s;
}

// Filters are written as IN-subqueries against the narrow indexes (labels by taxon, attributes by
// key and value, FTS rowids), so the outer query touches sample_files only; row details are fetched
// for the one page of ids afterwards.
Engine::Sql Engine::sqlWithParams (const Query& q, bool countOnly) const
{
    Sql out;
    // String values are bound, never written into the text (Stream B's finding): a status or type
    // holding a quote or SQL is matched as data. Placeholders from ?10 (?1 FTS, ?2 folder, ?9 indexOf).
    // One value is written "= ?N", several "IN (?N, ...)" (E-109): SQLite rewrites a one-element
    // "x IN (?)" as "x = +?", and with STAT4 it then never plans with the bound value (CI run
    // 46808193327: a common status used the status index where a full scan is cheaper). With "= ?" and
    // with lists, SQLite plans the statement again with the bound values, as it does for literals.
    auto oneOf = [&] (const std::string& lhs, const std::vector<std::string>& values)
    {
        std::string list;
        for (const auto& v : values)
        {
            out.params.push_back (v);
            list += (list.empty() ? "?" : ",?") + std::to_string (9 + out.params.size());
        }
        return values.size() == 1 ? lhs + " = " + list : lhs + " IN (" + list + ")";
    };
    std::string w;
    if (q.statuses.empty()) w = "s.status <> 'trashed'";
    else w = oneOf ("s.status", q.statuses);
    // SV-BETA-013: the conditions the typed text makes. When files have exactly the name typed, those conditions
    // go in one group beside them, so none of them can hide such a file; what is browsed (library, folder,
    // collection, favourites) applies to them as to everything. Without such files the SQL is as it was.
    std::string named;
    std::string& typed = q.exactIds.empty() ? w : named;
    if (! matchOf (q).empty()) typed += " AND s.id IN (SELECT rowid FROM sample_fts WHERE sample_fts MATCH ?1)";
    // Index filters, most selective first: SQLite drives the query from the first IN-list, so the
    // order decides how many rows are visited (SV-R21: 44 ms to 28 ms for the jungle query's count).
    std::vector<std::pair<std::int64_t, std::string>> filters;
    if (! q.categories.empty())
    {
        std::vector<std::int64_t> all;
        for (auto c : q.categories) { auto sub = vocab.subtree (c); all.insert (all.end(), sub.begin(), sub.end()); }
        const std::string sel = "SELECT sample_id FROM sample_labels WHERE state = 'active' AND taxon_id IN (" + idList (all) + ")";
        filters.emplace_back (estimate (sel), " AND s.id IN (" + sel + ")");
    }
    if (! q.genres.empty())
    {
        const std::string sel = "SELECT sample_id FROM sample_labels WHERE state = 'active' AND taxon_id IN (" + idList (q.genres) + ")";
        filters.emplace_back (estimate (sel), " AND s.id IN (" + sel + ")");
    }
    if (q.bpmMin || q.bpmMax)
    {
        const std::string sel = "SELECT sample_id FROM sample_attributes WHERE attr_key = 'bpm' AND value_num BETWEEN "
                                + fmt (q.bpmMin.value_or (0)) + " AND " + fmt (q.bpmMax.value_or (1e9));
        filters.emplace_back (estimate (sel), " AND s.id IN (" + sel + ")");
    }
    std::stable_sort (filters.begin(), filters.end(), [] (const auto& a, const auto& b) { return a.first < b.first; });
    for (auto& f : filters) typed += f.second;
    if (q.pitchClass)
    {
        // Every MIDI note with this pitch class, so the (attr_key, value_num) index is used.
        std::string notes;
        for (int n = *q.pitchClass; n < 128; n += 12) notes += (notes.empty() ? "" : ",") + std::to_string (n);
        // SV-R34: a sound whose name gives only a pitch class ("F#" with no octave) matches too, unless
        // it has a root note (yours, or established) or you cleared it.
        typed += " AND (s.id IN (SELECT sample_id FROM sample_attributes WHERE attr_key = 'root_note' AND value_num IN (" + notes + "))"
             " OR (s.id IN (SELECT sample_id FROM sample_attributes WHERE attr_key = 'pitch_class' AND value_num = " + std::to_string (*q.pitchClass) + ")"
             " AND s.id NOT IN (SELECT sample_id FROM sample_attributes WHERE attr_key = 'root_note')))";
    }
    // Disabled libraries are left out unless browsed directly; music is left out of ordinary searches.
    if (! q.libraryId) w += " AND s.library_id NOT IN (SELECT id FROM libraries WHERE enabled = 0)";
    const char* effectiveType = "COALESCE(s.content_type_user, s.content_type, '')";
    if (! q.contentTypes.empty())
    {
        typed += " AND " + oneOf (effectiveType, q.contentTypes);
    }
    else
    {
        // Music: tracks and DJ mixes, and what a reference library holds unless it is a sample type,
        // yours or automatic (round 4, Q3: long recordings are source material and stay searchable;
        // round 6: the reference purpose does not override stronger sample evidence).
        const std::string music = std::string ("(") + effectiveType + " IN ('track','dj_mix') OR (s.library_id IN (SELECT id FROM libraries WHERE purpose = 'reference')"
                                  " AND " + effectiveType + " NOT IN ('one_shot','break','loop','multisample','long_recording')))";
        if (q.music == Query::Music::only) typed += " AND " + music;
        else if (q.music == Query::Music::automatic && ! q.libraryId && ! q.collectionNodeId) typed += " AND NOT " + music;
    }
    if (! q.exactIds.empty()) w += " AND (s.id IN (" + idList (q.exactIds) + ")" + (named.empty() ? "" : " OR (" + named.substr (5) + ")") + ")";
    for (const auto& n : q.also) w += narrowing (n, out.params);
    // The library's drive is away, or the file was found through a link whose target is (SV-R44).
    if (q.hideOffline)
        w += " AND s.status <> 'offline' AND s.library_id NOT IN (SELECT id FROM libraries WHERE state = 'offline')"
             " AND NOT EXISTS (SELECT 1 FROM library_links k WHERE k.library_id = s.library_id AND k.state <> 'available'"
             " AND (s.rel_path = k.item_rel OR substr(s.rel_path, 1, length(k.item_rel) + 1) = k.item_rel || '/'))";
    if (q.durationMinMs) w += " AND s.duration_ms >= " + fmt (*q.durationMinMs);
    if (q.durationMaxMs) w += " AND s.duration_ms <= " + fmt (*q.durationMaxMs);
    if (q.minRating) w += " AND s.id IN (SELECT sample_id FROM sample_user WHERE rating >= " + std::to_string (*q.minRating) + ")";
    if (q.favouritesOnly) w += " AND s.id IN (SELECT sample_id FROM sample_user WHERE favourite = 1)";
    if (q.libraryId)
    {
        w += " AND s.library_id = " + std::to_string (*q.libraryId);
        if (q.folderRelPath && ! q.folderRelPath->empty())
            w += " AND s.folder_id IN (SELECT id FROM folders WHERE library_id = " + std::to_string (*q.libraryId)
                 + " AND (rel_path = ?2 OR substr(rel_path, 1, length(?2) + 1) = ?2 || '/'))";
    }
    if (q.collectionNodeId)
        w += " AND s.id IN (SELECT sample_id FROM collection_items WHERE item_kind = 'original' AND node_id IN ("
             "WITH RECURSIVE sub(id) AS (SELECT " + std::to_string (*q.collectionNodeId) + " UNION ALL "
             "SELECT c.id FROM collection_nodes c JOIN sub ON c.parent_id = sub.id) SELECT id FROM sub))";
    if (q.duplicatesOnly)
        w += " AND s.content_hash IN (SELECT content_hash FROM sample_files WHERE content_hash IS NOT NULL GROUP BY content_hash HAVING count(*) > 1)";
    if (q.needsReview)
        // Per-row lookups on the label table's primary key (sample_id, taxon_id) instead of building
        // the whole set of confidently labelled samples (SV-R26: this count ran during every refresh).
        w += " AND (EXISTS (SELECT 1 FROM sample_attributes ac WHERE ac.sample_id = s.id AND ac.has_conflict = 1)"
             " OR (NOT EXISTS (SELECT 1 FROM sample_labels lr WHERE lr.sample_id = s.id AND lr.is_primary = 1 AND lr.state = 'active' AND lr.confidence >= 0.5)"
             // SV-R24: "no category, set by you" is a decision, not something left to review.
             " AND NOT EXISTS (SELECT 1 FROM sample_attributes cc WHERE cc.sample_id = s.id AND cc.attr_key = 'category')))";
    if (countOnly) { out.text = "SELECT count(*) FROM sample_files s WHERE " + w; return out; }

    const char* dir = q.descending ? " DESC" : "";
    std::string from = "FROM sample_files s", order;
    std::vector<std::int64_t> first = q.exactIds;
    for (const auto& n : q.also) first.insert (first.end(), n.exactIds.begin(), n.exactIds.end());
    if (first.empty() && q.sort == Query::Sort::name && q.expectedMatches >= 2000) from = "FROM sample_files s INDEXED BY idx_samples_name";
    switch (q.sort)
    {
        case Query::Sort::name:     order = std::string ("s.filename COLLATE NOCASE") + dir; break;
        case Query::Sort::duration: order = std::string ("s.duration_ms") + dir + ", s.filename COLLATE NOCASE"; break;
        case Query::Sort::recent:   order = "s.id DESC"; break;
        case Query::Sort::bpm:
            from += " LEFT JOIN sample_attributes ab ON ab.sample_id = s.id AND ab.attr_key = 'bpm' AND ab.value_state = 'known'";
            order = std::string ("ab.value_num") + dir + ", s.filename COLLATE NOCASE"; break;
        case Query::Sort::rating:
            from += " LEFT JOIN sample_user u ON u.sample_id = s.id";
            order = std::string ("u.rating") + (q.descending ? "" : " DESC") + ", s.filename COLLATE NOCASE"; break;
    }
    if (! first.empty()) order = "(s.id NOT IN (" + idList (first) + ")), " + order;       // the file with the name typed comes first
    out.text = "SELECT s.id " + from + " WHERE " + w + " ORDER BY " + order + " LIMIT " + std::to_string (std::max (0, q.limit))
               + " OFFSET " + std::to_string (std::max (0, q.offset));
    return out;
}

static void bindCommon (db::Statement& st, const Query& q, const std::vector<std::string>& params)
{
    const auto fts = matchOf (q);
    if (! fts.empty()) st.bind (1, fts);
    if (q.libraryId && q.folderRelPath && ! q.folderRelPath->empty()) st.bind (2, *q.folderRelPath);
    for (std::size_t i = 0; i < params.size(); ++i) st.bind ((int) (10 + i), params[i]);
}

/** One query of Query::also as a condition: its words and the filters the text made, or an exact name. */
std::string Engine::narrowing (const Query& q, std::vector<std::string>& params) const
{
    std::string c;
    auto labelled = [&] (const std::vector<std::int64_t>& ids, bool subtrees)
    {
        std::vector<std::int64_t> all;
        for (auto id : ids) { if (! subtrees) { all.push_back (id); continue; } auto sub = vocab.subtree (id); all.insert (all.end(), sub.begin(), sub.end()); }
        c += " AND s.id IN (SELECT sample_id FROM sample_labels WHERE state = 'active' AND taxon_id IN (" + idList (all) + "))";
    };
    if (const auto m = matchOf (q); ! m.empty())
    {
        params.push_back (m);
        c += " AND s.id IN (SELECT rowid FROM sample_fts WHERE sample_fts MATCH ?" + std::to_string (9 + params.size()) + ")";
    }
    if (! q.categories.empty()) labelled (q.categories, true);
    if (! q.genres.empty()) labelled (q.genres, false);
    if (q.bpmMin || q.bpmMax)
        c += " AND s.id IN (SELECT sample_id FROM sample_attributes WHERE attr_key = 'bpm' AND value_num BETWEEN " + fmt (q.bpmMin.value_or (0)) + " AND " + fmt (q.bpmMax.value_or (1e9)) + ")";
    if (q.pitchClass)
    {
        std::string notes;
        for (int n = *q.pitchClass; n < 128; n += 12) notes += (notes.empty() ? "" : ",") + std::to_string (n);
        c += " AND (s.id IN (SELECT sample_id FROM sample_attributes WHERE attr_key = 'root_note' AND value_num IN (" + notes + "))"
             " OR (s.id IN (SELECT sample_id FROM sample_attributes WHERE attr_key = 'pitch_class' AND value_num = " + std::to_string (*q.pitchClass) + ")"
             " AND s.id NOT IN (SELECT sample_id FROM sample_attributes WHERE attr_key = 'root_note')))";
    }
    if (! q.contentTypes.empty())
    {
        std::string list;
        for (auto& t : q.contentTypes) { params.push_back (t); list += (list.empty() ? "?" : ",?") + std::to_string (9 + params.size()); }
        c += " AND COALESCE(s.content_type_user, s.content_type, '') IN (" + list + ")";
    }
    if (c.empty()) return {};
    if (q.exactIds.empty()) return c;
    return " AND (s.id IN (" + idList (q.exactIds) + ") OR (" + c.substr (5) + "))";
}

Query Engine::withExactNames (Query q)
{
    for (auto& n : q.also) n = withExactNames (n);
    q.exactIds.clear();
    auto parts = [] (std::string_view s) { std::vector<std::string> v; for (auto& t : library::tokenize (s)) v.push_back (t.lower); return v; };
    std::string text (trim (q.exactText));
    if (text.size() > 1 && text.front() == '"' && text.back() == '"') text = text.substr (1, text.size() - 2);
    const auto wanted = parts (text);
    if (wanted.empty()) return q;
    auto st = db.prepare ("SELECT id, filename FROM sample_files WHERE filename COLLATE NOCASE >= ?1 AND filename COLLATE NOCASE < ?2 AND status <> 'trashed'");
    st.bind (1, wanted.front()).bind (2, wanted.front() + "\xF4\x8F\xBF\xBF");
    while (st.step())
    {
        const auto name = st.text (1);
        const auto dot = name.rfind ('.');
        if (parts (name.substr (0, dot)) == wanted || (dot != std::string::npos && parts (name) == wanted)) q.exactIds.push_back (st.int64 (0));
        if (q.exactIds.size() >= 1000) break;
    }
    return q;
}

std::vector<Row> Engine::run (const Query& q)
{
    if (q.expectedMatches == 0) return {};
    std::vector<std::int64_t> ids;
    {
        const auto s = sqlWithParams (q, false);
        auto st = db.prepare (s.text);
        bindCommon (st, q, s.params);
        while (st.step()) ids.push_back (st.int64 (0));
    }
    return rows (ids);
}

std::vector<Row> Engine::rows (const std::vector<std::int64_t>& ids)
{
    if (ids.empty()) return {};
    auto st = db.prepare (
        "SELECT s.id, s.filename, s.extension, fo.rel_path, l.name, COALESCE(s.duration_ms, -1), COALESCE(s.sample_rate, 0), COALESCE(s.bit_depth, 0),"
        " COALESCE(s.channels, 0), s.status, COALESCE(tp.name, ''), COALESCE(tp.slug, ''), COALESCE(lp.confidence, 0), COALESCE(lp.source, ''),"
        " ab.value_num, ar.value_num, ak.value_text, COALESCE(u.rating, 0), COALESCE(u.favourite, 0), s.audio_hash, l.state,"
        " COALESCE(s.content_type_user, s.content_type, ''),"
        " EXISTS (SELECT 1 FROM sample_attributes cc WHERE cc.sample_id = s.id AND cc.attr_key = 'category'),"
        // The same definition of music as the search filter (SV-R13, SV-R28).
        " (COALESCE(s.content_type_user, s.content_type, '') IN ('track','dj_mix') OR (l.purpose = 'reference'"
        "  AND COALESCE(s.content_type_user, s.content_type, '') NOT IN ('one_shot','break','loop','multisample','long_recording'))),"
        // SV-R34: the pitch class when no root note row exists (none established, none set or cleared by you).
        " (SELECT pc.value_num FROM sample_attributes pc WHERE pc.sample_id = s.id AND pc.attr_key = 'pitch_class' AND pc.value_state = 'known'"
        "  AND NOT EXISTS (SELECT 1 FROM sample_attributes rn WHERE rn.sample_id = s.id AND rn.attr_key = 'root_note')),"
        " CASE WHEN s.content_type_user IS NOT NULL THEN 1.0 ELSE COALESCE(s.content_type_confidence, 0) END,"
        " COALESCE(s.size_bytes, -1), COALESCE(s.mtime_ns, -1), s.library_id,"
        // SV-R44: found through an alias or link whose target is away (library_links, few rows per library).
        " EXISTS (SELECT 1 FROM library_links k WHERE k.library_id = s.library_id AND k.state <> 'available'"
        "  AND (s.rel_path = k.item_rel OR substr(s.rel_path, 1, length(k.item_rel) + 1) = k.item_rel || '/'))"
        " FROM sample_files s JOIN folders fo ON fo.id = s.folder_id JOIN libraries l ON l.id = s.library_id"
        " LEFT JOIN sample_user u ON u.sample_id = s.id"
        " LEFT JOIN sample_attributes ab ON ab.sample_id = s.id AND ab.attr_key = 'bpm' AND ab.value_state = 'known'"
        " LEFT JOIN sample_attributes ar ON ar.sample_id = s.id AND ar.attr_key = 'root_note' AND ar.value_state = 'known'"
        " LEFT JOIN sample_attributes ak ON ak.sample_id = s.id AND ak.attr_key = 'key' AND ak.value_state = 'known'"
        " LEFT JOIN sample_labels lp ON lp.sample_id = s.id AND lp.is_primary = 1 AND lp.state = 'active'"
        " LEFT JOIN taxonomy tp ON tp.id = lp.taxon_id"
        " WHERE s.id IN (" + idList (ids) + ")");
    std::unordered_map<std::int64_t, Row> byId;
    while (st.step())
    {
        Row r;
        r.id = st.int64 (0); r.filename = st.text (1); r.extension = st.text (2); r.folder = st.text (3); r.libraryName = st.text (4);
        r.durationMs = st.int64 (5); r.sampleRate = st.int32 (6); r.bitDepth = st.int32 (7); r.channels = st.int32 (8); r.status = st.text (9);
        r.categoryName = st.text (10); r.categorySlug = st.text (11); r.categoryConfidence = st.real (12); r.categorySource = st.text (13);
        r.bpm = st.optReal (14);
        if (auto m = st.optReal (15)) r.rootMidi = (int) std::lround (*m);
        r.key = st.optText (16); r.rating = st.int32 (17); r.favourite = st.int32 (18) != 0;
        r.audioHash = st.blob (19); r.libraryOnline = st.text (20) != "offline"; r.contentType = st.text (21);
        r.categoryCleared = st.int32 (22) != 0;
        r.isMusic = st.int32 (23) != 0;
        if (auto pc = st.optReal (24)) r.pitchClassOnly = (int) std::lround (*pc);
        r.contentTypeConfidence = st.real (25);
        r.sizeBytes = st.int64 (26); r.mtimeNs = st.int64 (27); r.libraryId = st.int64 (28);
        r.linkAvailable = st.int32 (29) == 0;
        byId.emplace (r.id, std::move (r));
    }
    std::vector<Row> out;
    out.reserve (ids.size());
    for (auto id : ids) if (auto it = byId.find (id); it != byId.end()) out.push_back (std::move (it->second));
    return out;
}

std::int64_t Engine::estimate (const std::string& sel) const
{
    if (auto it = estimates.find (sel); it != estimates.end()) return it->second;
    auto st = db.prepare ("SELECT count(*) FROM (" + sel + ")");
    const std::int64_t n = st.step() ? st.int64 (0) : 0;
    estimates[sel] = n;
    return n;
}

std::optional<std::int64_t> Engine::indexOf (const Query& q, std::int64_t sampleId)
{
    if (q.expectedMatches == 0) return std::nullopt;
    Query all = q;
    all.offset = 0;
    const auto s = sqlWithParams (all, false);
    std::string base = s.text;
    base = base.substr (0, base.rfind (" LIMIT "));
    const auto orderAt = base.rfind (" ORDER BY ");
    const auto fromAt = base.find (" FROM ");
    if (orderAt == std::string::npos || fromAt == std::string::npos) return std::nullopt;
    const std::string order = base.substr (orderAt + 10);
    const std::string body = base.substr (fromAt, orderAt - fromAt);
    auto st = db.prepare ("SELECT rn FROM (SELECT s.id AS sid, row_number() OVER (ORDER BY " + order + ") - 1 AS rn" + body + ") WHERE sid = ?9");
    bindCommon (st, q, s.params);
    st.bind (9, sampleId);
    if (! st.step()) return std::nullopt;
    return st.int64 (0);
}

std::int64_t Engine::count (const Query& q)
{
    const auto s = sqlWithParams (q, true);
    auto st = db.prepare (s.text);
    bindCommon (st, q, s.params);
    return st.step() ? st.int64 (0) : 0;
}

// ---- benchmark -------------------------------------------------------------------------------------
std::vector<BenchmarkCase> standardBenchmarkCases()
{
    return {
        { "browse all, first page", "", std::nullopt, false },
        { "drum loops 165-180 BPM", "drum loops 165-180", std::nullopt, false },
        { "dark reese bass F#", "dark reese bass F#", std::nullopt, false },
        { "short kicks (< 300 ms)", "kick", 300.0, false },
        { "text: amen", "amen", std::nullopt, false },
        { "jungle bass & breaks around 170", "jungle bass & breaks around 170", std::nullopt, false },
        { "favourites", "", std::nullopt, true },
    };
}

double percentile (std::vector<double> v, double p)
{
    if (v.empty()) return 0;
    std::sort (v.begin(), v.end());
    const double idx = std::clamp (p, 0.0, 1.0) * (double) (v.size() - 1);   // linear interpolation between ranks
    const auto lo = (std::size_t) idx;
    const auto hi = std::min (v.size() - 1, lo + 1);
    return v[lo] + (v[hi] - v[lo]) * (idx - (double) lo);
}

std::vector<BenchmarkResult> runBenchmark (Engine& e, const library::Vocabulary& vocab, const std::vector<BenchmarkCase>& cases,
                                           int runs, const std::function<bool()>& cancelled)
{
    std::vector<BenchmarkResult> out;
    for (auto& c : cases)
    {
        if (cancelled && cancelled()) break;
        auto pq = parseQueryText (vocab, c.text);
        if (c.durationMaxMs) pq.query.durationMaxMs = c.durationMaxMs;
        pq.query.favouritesOnly = c.favouritesOnly;
        pq.query.expectedMatches = e.count (pq.query);
        e.run (pq.query);                                    // warm-up
        std::vector<double> ms;
        BenchmarkResult r;
        r.name = c.name;
        for (int i = 0; i < runs; ++i)
        {
            const auto t0 = std::chrono::steady_clock::now();
            r.matches = e.count (pq.query);
            pq.query.expectedMatches = r.matches;
            e.run (pq.query);
            ms.push_back (std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count());
        }
        r.runs = runs;
        r.expected = c.expectedMatches;
        r.correct = ! c.expectedMatches || *c.expectedMatches == r.matches;
        r.p50Ms = percentile (ms, 0.5);
        r.p95Ms = percentile (ms, 0.95);
        r.maxMs = ms.empty() ? 0 : *std::max_element (ms.begin(), ms.end());
        out.push_back (r);
    }
    return out;
}

} // namespace sv::search
