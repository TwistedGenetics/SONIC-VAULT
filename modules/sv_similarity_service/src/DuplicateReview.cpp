#include "sv/similarity_service/DuplicateReview.h"

#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include "sv/library/SamplePaths.h"

#include <algorithm>
#include <map>
#include <unordered_map>

namespace sv::similarity::service {

namespace {

constexpr const char* choicePrefix = "duplicate_choice/";

const char* className (Classification kind) { return kind == Classification::identicalFile ? "file" : "audio"; }
const char* hashColumn (Classification kind) { return kind == Classification::identicalFile ? "content_hash" : "audio_hash"; }

std::string choiceKey (Classification kind, const std::string& key) { return std::string (choicePrefix) + className (kind) + "/" + key; }

/** The files a group may have: in an enabled library, neither missing nor in the trash. */
constexpr const char* counted = "s.status NOT IN ('missing', 'trashed') AND l.enabled = 1";

std::map<std::string, std::string> choices (db::Database& conn)
{
    std::map<std::string, std::string> out;
    auto q = conn.prepare ("SELECT key, value FROM app_meta WHERE key >= 'duplicate_choice/' AND key < 'duplicate_choice0'");   // '0' follows '/'
    while (q.step())
        if (! q.text (1).empty()) out[q.text (0)] = q.text (1);
    return out;
}

std::vector<ReviewGroup> groupsOf (db::Database& conn, Classification kind, library::SamplePaths& paths, const std::map<std::string, std::string>& chosen)
{
    const std::string h = hashColumn (kind);
    // identical files: two files with one content hash; same audio: one audio hash over at least two different contents
    const std::string enough = kind == Classification::identicalFile ? "count(*) > 1" : "count(DISTINCT s.content_hash) > 1";
    auto q = conn.prepare ("SELECT s.id, s.uuid, s.library_id, l.name, s.filename, s.rel_path, COALESCE(fo.rel_path, ''), s.size_bytes, s.duration_ms,"
                           " lower(hex(s." + h + ")), COALESCE(hex(s.content_hash), '') FROM sample_files s JOIN libraries l ON l.id = s.library_id"
                           " LEFT JOIN folders fo ON fo.id = s.folder_id WHERE " + counted + " AND s." + h + " IN (SELECT s." + h
                           + " FROM sample_files s JOIN libraries l ON l.id = s.library_id WHERE s." + h + " IS NOT NULL AND " + counted
                           + " GROUP BY s." + h + " HAVING " + enough + ") ORDER BY s." + h + ", l.name, s.rel_path, s.id");
    std::vector<ReviewGroup> out;
    std::unordered_map<std::string, int> versions;
    std::string mark;
    while (q.step())
    {
        const auto key = q.text (9);
        if (out.empty() || out.back().key != key)
        {
            ReviewGroup g;
            g.kind = kind;
            g.key = key;
            out.push_back (std::move (g));
            versions.clear();
            const auto c = chosen.find (choiceKey (kind, key));
            mark = c == chosen.end() ? std::string() : c->second;
        }
        auto& g = out.back();
        ReviewCopy c;
        c.sampleId = q.int64 (0);
        c.uuid = q.text (1);
        c.libraryId = q.int64 (2);
        c.library = q.text (3);
        c.filename = q.text (4);
        c.folder = q.text (6);
        const auto where = paths.file (c.libraryId, q.text (5));
        c.path = where.revealPath();
        c.available = where.available();
        if (! c.available) c.unavailableReason = where.reason.empty() ? "The file is not available" : where.reason;
        if (! q.isNull (7)) c.sizeBytes = q.int64 (7);
        if (! q.isNull (8)) c.durationMs = q.int64 (8);
        c.version = versions.emplace (q.text (10), (int) versions.size() + 1).first->second;
        c.chosen = ! mark.empty() && mark == c.uuid;
        g.versions = (int) versions.size();
        g.copies.push_back (std::move (c));
    }
    return out;
}

bool matches (const ReviewGroup& g, const std::string& lowered)
{
    if (lowered.empty()) return true;
    return std::any_of (g.copies.begin(), g.copies.end(), [&] (const ReviewCopy& c)
    {
        return toLower (c.filename).find (lowered) != std::string::npos || toLower (c.folder).find (lowered) != std::string::npos
            || toLower (c.library).find (lowered) != std::string::npos;
    });
}

} // namespace

DuplicateReview reviewDuplicates (db::Database& conn, const ReviewFilter& filter)
{
    DuplicateReview out;
    library::SamplePaths paths (conn);
    const auto chosen = choices (conn);
    const auto lowered = toLower (filter.text);
    for (const auto kind : { Classification::identicalFile, Classification::sameAudio })
    {
        auto groups = groupsOf (conn, kind, paths, chosen);
        auto& n = kind == Classification::identicalFile ? out.identicalGroups : out.sameAudioGroups;
        auto& files = kind == Classification::identicalFile ? out.identicalFiles : out.sameAudioFiles;
        n = (std::int64_t) groups.size();
        for (const auto& g : groups) files += (std::int64_t) g.copies.size();
        if (filter.kind && *filter.kind != kind) continue;
        std::vector<std::pair<std::string, std::size_t>> order;   // by the first copy's name; the hash order breaks ties
        for (std::size_t i = 0; i < groups.size(); ++i)
            if (matches (groups[i], lowered)) order.emplace_back (toLower (groups[i].copies.front().filename), i);
        std::sort (order.begin(), order.end());
        out.matching += (std::int64_t) order.size();
        for (const auto& [name, i] : order)
        {
            if (out.groups.size() >= filter.maxGroups) break;
            out.groups.push_back (std::move (groups[i]));
        }
    }
    out.notScanned = conn.scalarInt (std::string ("SELECT count(*) FROM sample_files s JOIN libraries l ON l.id = s.library_id WHERE s.content_hash IS NULL AND ") + counted);
    return out;
}

sv::Result<void> chooseToKeep (db::Database& conn, Classification kind, const std::string& key, std::optional<std::int64_t> sampleId)
{
    if (kind != Classification::identicalFile && kind != Classification::sameAudio)
        return Error { "not_a_class", "only identical files and files with the same audio are reviewed here" };
    try
    {
        std::string uuid;
        if (sampleId)
        {
            auto q = conn.prepare (std::string ("SELECT uuid FROM sample_files WHERE id = ? AND lower(hex(") + hashColumn (kind) + ")) = ?");
            q.bind (1, *sampleId).bind (2, key);
            if (! q.step()) return Error { "not_in_group", "This file is no longer in that group. Refresh the list." };
            uuid = q.text (0);
        }
        conn.prepare ("INSERT OR REPLACE INTO app_meta (key, value) VALUES (?, ?)").bind (1, choiceKey (kind, key)).bind (2, uuid).exec();
    }
    catch (const std::exception& e)
    {
        return Error { "write_failed", e.what() };
    }
    return {};
}

} // namespace sv::similarity::service
