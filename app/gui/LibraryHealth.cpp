// Library Health window data (SV-R15): one query per section, plain-language reasons, and an export
// that contains counts and reasons only unless the user asks for file names.
#include "AppModel.h"
#include "StallMonitor.h"
#include <future>
#include "sv/analysis/Features.h"
#include "sv/core/Util.h"
#include "sv/library/Stages.h"
#include "sv/library/Discovery.h"
#include "sv/library/SamplePaths.h"
#include "sv/audio_io/AudioReader.h"
#include "sv/db/Database.h"
#include <cmath>
#include <map>
#include <sstream>

namespace sv::gui {
namespace fs = std::filesystem;

namespace {

/** Plain-language reason for a decode or probe failure code (codes come from sv_audio_io and the scanner).
    Round 5 (SV-R14): each reason says what this build observed, not a verdict on the file. A file
    this build cannot read is not thereby corrupt; that needs checking with other software. */
std::string reasonFor (const std::string& code)
{
    static const std::map<std::string, std::string> m {
        { "cloud_placeholder", "In the cloud, not downloaded to this Mac" },
        { "read_error",        "Could not be read from the disk" },
        { "empty",             "No audio frames found (0 bytes, or a header with no audio)" },
        { "bad_header",        "Damaged or unreadable header" },
        { "codec_unsupported", "Compression format not supported" },
        { "decode_error",      "Audio data not decodable by this build" },
        { "not_audio",         "Not recognised as audio by this build" },
        { "truncated",         "File is cut short" },
        { "bad_format",        "Header describes an impossible format" },
        { "too_long",          "Longer than the 24-hour analysis limit" },
        { "decode_open",       "Could not be opened (diagnosed by the first test build)" },
    };
    const auto it = m.find (code);
    return it != m.end() ? it->second : (code.empty() ? std::string ("Unknown reason") : code);
}

/** Escapes LIKE wildcards so the user's text is matched literally. */
std::string likePattern (const std::string& s)
{
    std::string o = "%";
    for (char c : s) { if (c == '%' || c == '_' || c == '\\') o += '\\'; o += c; }
    return o + "%";
}

const char* const fileColumns =
    "SELECT s.id, s.library_id, l.name, v.last_mount_path, l.root_rel_path, s.rel_path, s.filename, s.extension,"
    " COALESCE(s.error_code, ''), COALESCE(s.error_detail, '')";
const char* const fileJoins =
    " FROM sample_files s JOIN libraries l ON l.id = s.library_id JOIN volumes v ON v.id = l.volume_id";
const char* const filterClause =
    " AND (?1 = '' OR s.rel_path LIKE ?2 ESCAPE '\\' OR l.name LIKE ?2 ESCAPE '\\' OR COALESCE(s.error_code, '') LIKE ?2 ESCAPE '\\'"
    " OR COALESCE(s.error_detail, '') LIKE ?2 ESCAPE '\\')";

/** SQL: true when a stage row of this file is older than this build's version. */
std::string staleStageCase()
{
    std::string c = "a.version <> CASE a.stage";
    for (const auto& st : library::analysisStages())
    {
        const auto v = library::currentStageVersion (st.id);
        if (! v.empty()) c += std::string (" WHEN '") + st.id + "' THEN '" + v + "'";
    }
    return c + " ELSE a.version END";
}

std::string currentStage (const char* stage)
{
    return std::string ("EXISTS (SELECT 1 FROM analysis_stages a WHERE a.sample_id = s.id AND a.stage = '") + stage + "' AND a.version = '"
           + library::currentStageVersion (stage) + "')";
}

thread_local double gDcWarning = 0.010;   // set from the thresholds before each query (per thread: SV-R26)
thread_local int gAckFilter = 0;          // quality section (SV-R29): 0 not acknowledged, 1 acknowledged, 2 all

std::string sectionCondition (HealthSection s)
{
    switch (s)
    {
        case HealthSection::analysis:
            // Not analysed yet, or any result from an older method (SV-R16, SV-R22).
            return " WHERE (s.status IN ('discovered', 'probed') OR EXISTS (SELECT 1 FROM analysis_stages a WHERE a.sample_id = s.id AND " + staleStageCase() + ")"
                   " OR (s.status = 'analysed' AND NOT " + currentStage ("clipping") + "))";
        case HealthSection::decode:      return " WHERE s.status = 'corrupt'";
        case HealthSection::unsupported: return " WHERE s.status = 'unsupported'";
        case HealthSection::missing:     return " WHERE s.status = 'missing'";
        case HealthSection::duplicates:
            return " WHERE s.content_hash IN (SELECT content_hash FROM sample_files WHERE content_hash IS NOT NULL"
                   " AND status NOT IN ('missing', 'trashed') GROUP BY content_hash HAVING count(*) > 1) AND s.status NOT IN ('missing', 'trashed')";
        case HealthSection::quality:
            // Thresholds (documented in docs/registers/engineering-issues.md, SV-R15/SV-R16): suspected hard
            // clipping or float samples over full scale; a truncated file; a DC offset of at least 0.02
            // (-34 dBFS) on a sound of at least one second, where a short decaying low note is not mistaken for one.
            // Only measurements by this build's methods count (SV-R16): an older clipping or DC result is
            // listed under Analysis status instead. DC uses the warning threshold on the lower bound
            // |dc| - uncertainty (round 4, Q2).
        {
            // SV-R29: a clipping or float-over warning you acknowledged is listed under "Acknowledged"
            // (its measurements are unchanged); the other warnings are unaffected.
            const std::string clip = "(f.clip_status IN ('suspected_hard_clipping', 'over_full_scale_float') AND " + currentStage ("clipping") + ")";
            // D-27: an acknowledgement counts only while it is current; one that needs your review (the
            // file changed, or the finding differs from the one you acknowledged) is listed again.
            const std::string ackOf = "FROM warning_acknowledgement_state w WHERE w.sample_id = s.id AND w.warning = "
                                      "CASE f.clip_status WHEN 'over_full_scale_float' THEN 'float_over' ELSE 'clipping' END";
            const std::string acked = "EXISTS (SELECT 1 " + ackOf + " AND w.review_reason IS NULL)";
            const std::string review = "EXISTS (SELECT 1 " + ackOf + " AND w.review_reason IS NOT NULL)";
            const std::string other = "json_extract(f.extra_json, '$.warning') LIKE 'truncated%' OR (abs(f.dc_offset) - COALESCE(f.dc_uncertainty, 0) >= "
                                      + std::to_string (gDcWarning) + " AND " + currentStage ("dc") + ")";
            const std::string which = gAckFilter == 1 ? "(" + clip + " AND " + acked + ")"
                                    : gAckFilter == 2 ? "(" + clip + " OR " + other + ")"
                                    : gAckFilter == 3 ? "(" + clip + " AND " + review + ")"
                                                      : "((" + clip + " AND NOT " + acked + ") OR " + other + ")";
            return " JOIN sample_features f ON f.sample_id = s.id WHERE s.status = 'analysed' AND " + which;
        }
        default: return {};
    }
}

fs::path joinPath (const std::string& mount, const std::string& root, const std::string& rel)
{
    fs::path p = utf8ToPath (mount);
    if (! root.empty()) p /= utf8ToPath (root);
    if (! rel.empty()) p /= utf8ToPath (rel);
    return p;
}

std::string folderOf (const std::string& rel)
{
    const auto slash = rel.rfind ('/');
    return slash == std::string::npos ? std::string() : rel.substr (0, slash);
}

std::string clipLabel (const std::string& c)
{
    if (c == "none") return "no full-scale samples";
    if (c == "full_scale_peak") return "peaks at full scale (normalised; not a warning)";
    if (c == "true_peak_over") return "true peak above 0 dBTP between samples (not a warning)";
    if (c == "suspected_hard_clipping") return "suspected hard clipping";
    if (c == "over_full_scale_float") return "floating-point samples above full scale";
    if (c == "inconclusive") return "inconclusive (lossy source)";
    return c;
}

std::string typeLabel (const std::string& t)
{
    if (t == "one_shot") return "One-shots";
    if (t == "loop") return "Loops";
    if (t == "break") return "Breaks";
    if (t == "multisample") return "Multisamples";
    if (t == "track") return "Tracks";
    if (t == "dj_mix") return "DJ mixes";
    if (t == "long_recording") return "Long recordings";
    if (t == "unknown") return "Not determined";
    return t;
}

std::string dbFixed (double v, int decimals)
{
    std::ostringstream o; o.setf (std::ios::fixed); o.precision (decimals); o << v; return o.str();
}

} // namespace

const char* AppModel::healthSectionName (HealthSection s)
{
    switch (s)
    {
        case HealthSection::overview:    return "Overview";
        case HealthSection::analysis:    return "Analysis status";
        case HealthSection::decode:      return "Decode failures";
        case HealthSection::unsupported: return "Unsupported";
        case HealthSection::missing:     return "Missing";
        case HealthSection::offline:     return "Offline drives";
        case HealthSection::discovery:   return "Folder walk";
        case HealthSection::duplicates:  return "Duplicates";
        case HealthSection::quality:     return "Audio quality warnings";
        case HealthSection::performance: return "Performance";
        default: return "";
    }
}

namespace {
using HealthCounts = std::array<std::int64_t, (std::size_t) HealthSection::count>;
/** SV-R44: Finder aliases and folder links (of libraries whose own drive is connected) whose target is
    not available now. Their files are listed with offline drives: kept, not missing. */
const char* unavailableLinksCount = "SELECT count(*) FROM library_links k JOIN libraries l ON l.id = k.library_id JOIN volumes v ON v.id = l.volume_id"
                                    " WHERE k.state <> 'available' AND l.state <> 'offline' AND v.state <> 'offline'";
/** SV-R42: the latest scan of each library that recorded its folder walk. */
const char* latestDiscoveryJoin = " WHERE j.discovery_json IS NOT NULL AND j.id = (SELECT max(k.id) FROM scan_jobs k WHERE k.library_id = j.library_id AND k.discovery_json IS NOT NULL)";
struct HealthContext { db::Database& db; analysis::DcThresholds dc; bool scanning; std::string status; int ackFilter = 0;
                       bool names = true;   // false in the privacy-safe export: libraries are "library #id" (E-29)
};

/** `text` with every library name replaced by "library #id" (for the privacy-safe export). */
std::string withoutLibraryNames (db::Database& db, std::string text)
{
    auto st = db.prepare ("SELECT id, name FROM libraries ORDER BY length(name) DESC");
    while (st.step())
    {
        const std::string name = st.text (1), id = "library #" + std::to_string (st.int64 (0));
        if (name.empty()) continue;
        for (std::size_t at = text.find (name); at != std::string::npos; at = text.find (name, at + id.size()))
            text.replace (at, name.size(), id);
    }
    return text;
}

HealthCounts countsImpl (HealthContext& c)
{
    gDcWarning = c.dc.warning;
    gAckFilter = 0;                              // the section count is what still needs your attention
    library::refreshVolumeStates (c.db);
    HealthCounts n {};
    n.fill (-1);
    n[(std::size_t) HealthSection::overview] = c.db.scalarInt ("SELECT count(*) FROM sample_files");
    for (auto s : { HealthSection::analysis, HealthSection::decode, HealthSection::unsupported, HealthSection::missing,
                    HealthSection::duplicates, HealthSection::quality })
    {
        auto st = c.db.prepare ("SELECT count(*)" + std::string (fileJoins) + sectionCondition (s) + filterClause);
        st.bind (1, "").bind (2, "%");
        n[(std::size_t) s] = st.step() ? st.int64 (0) : 0;
    }
    n[(std::size_t) HealthSection::offline] = c.db.scalarInt ("SELECT count(*) FROM libraries l JOIN volumes v ON v.id = l.volume_id WHERE l.state = 'offline' OR v.state = 'offline'")
                                              + c.db.scalarInt (unavailableLinksCount);   // SV-R44
    // SV-R42: folders the latest walk of each library could not read.
    n[(std::size_t) HealthSection::discovery] = c.db.scalarInt (std::string ("SELECT COALESCE(SUM(json_extract(j.discovery_json, '$.directories_unreadable')), 0) FROM scan_jobs j")
                                                                + latestDiscoveryJoin);
    return n;
}

std::vector<HealthEntry> entriesImpl (HealthContext& c, HealthSection s, const std::string& filter, std::size_t limit)
{
    gDcWarning = c.dc.warning;
    gAckFilter = c.ackFilter;
    std::vector<HealthEntry> out;
    if (s == HealthSection::overview || s == HealthSection::performance) return out;
    if (s == HealthSection::offline)
    {
        library::refreshVolumeStates (c.db);
        auto st = c.db.prepare ("SELECT l.id, l.name, v.last_mount_path, l.root_rel_path, v.name, (SELECT count(*) FROM sample_files WHERE library_id = l.id)"
                               " FROM libraries l JOIN volumes v ON v.id = l.volume_id WHERE (l.state = 'offline' OR v.state = 'offline')"
                               " AND (?1 = '' OR l.name LIKE ?2 ESCAPE '\\' OR v.name LIKE ?2 ESCAPE '\\') ORDER BY l.name");
        st.bind (1, filter).bind (2, likePattern (filter));
        while (st.step())
        {
            HealthEntry e;
            e.libraryId = st.int64 (0);
            e.library = st.text (1);
            e.file = "(whole library)";
            e.path = joinPath (st.text (2), st.text (3), {});
            e.folder = pathToUtf8 (e.path);
            e.reason = "Drive \"" + st.text (4) + "\" is not connected";
            e.detail = std::to_string (st.int64 (5)) + " files. Connect the drive and the library comes back; nothing is lost while it is away."
                       " If it moved, use Change Location in the library's right-click menu.";
            out.push_back (std::move (e));
        }
        // SV-R44: Finder aliases and folder links whose target is away (in libraries that are connected).
        library::SamplePaths paths (c.db);
        auto ks = c.db.prepare ("SELECT k.library_id, l.name, k.item_rel, k.kind, k.state, COALESCE(k.reason, ''),"
                                " (SELECT count(*) FROM sample_files s WHERE s.library_id = k.library_id"
                                "  AND (s.rel_path = k.item_rel OR substr(s.rel_path, 1, length(k.item_rel) + 1) = k.item_rel || '/'))"
                                " FROM library_links k JOIN libraries l ON l.id = k.library_id JOIN volumes v ON v.id = l.volume_id"
                                " WHERE k.state <> 'available' AND l.state <> 'offline' AND v.state <> 'offline'"
                                " AND (?1 = '' OR l.name LIKE ?2 ESCAPE '\\' OR k.item_rel LIKE ?2 ESCAPE '\\') ORDER BY l.name, k.item_rel");
        ks.bind (1, filter).bind (2, likePattern (filter));
        while (ks.step())
        {
            HealthEntry e;
            e.libraryId = ks.int64 (0);
            e.library = ks.text (1);
            const std::string rel = ks.text (2);
            const bool alias = ks.text (3) == "finder_alias";
            e.file = rel.substr (rel.rfind ('/') == std::string::npos ? 0 : rel.rfind ('/') + 1) + (alias ? " (Finder alias)" : " (folder link)");
            e.folder = folderOf (rel);
            e.path = paths.file (e.libraryId, rel).revealPath();       // the alias or link itself, in the library's folder
            std::string reason = ks.text (5);
            if (! reason.empty()) reason[0] = (char) std::toupper ((unsigned char) reason[0]);
            e.reason = reason.empty() ? std::string (ks.text (4) == "unavailable" ? "Its target's drive is not connected" : "Its target was not found") : reason;
            e.detail = std::to_string (ks.int64 (6)) + " files found through it. They keep everything you set and are not marked missing; they come back"
                       " when the target is found again (connect its drive). If the target was moved to another drive or deleted, point the alias at it"
                       " again in Finder, then rescan the library.";
            out.push_back (std::move (e));
        }
        return out;
    }

    if (s == HealthSection::discovery)
    {
        // SV-R42: from the latest walk of each library: every folder that could not be read, then
        // examples of the files left out, under their reasons.
        auto st = c.db.prepare (std::string ("SELECT l.id, l.name, v.last_mount_path, l.root_rel_path, j.discovery_json, j.finished_at FROM scan_jobs j"
                                             " JOIN libraries l ON l.id = j.library_id JOIN volumes v ON v.id = l.volume_id") + latestDiscoveryJoin + " ORDER BY l.name");
        while (st.step())
        {
            auto d = json::parse (st.text (4));
            if (! d) continue;
            const auto when = st.isNull (5) ? std::string() : st.text (5);
            library::SamplePaths paths (c.db);
            auto add = [&] (const std::string& rel, const std::string& reason, const std::string& detail, bool folder)
            {
                if (! filter.empty() && toLower (rel).find (toLower (filter)) == std::string::npos && toLower (st.text (1)).find (toLower (filter)) == std::string::npos) return;
                if (out.size() >= limit) return;
                HealthEntry e;
                e.libraryId = st.int64 (0);
                e.library = st.text (1);
                e.path = paths.file (e.libraryId, rel == "." ? std::string() : rel).revealPath();   // SV-R44: through aliases
                e.file = folder ? "(folder)" : rel.substr (rel.rfind ('/') == std::string::npos ? 0 : rel.rfind ('/') + 1);
                e.folder = folder ? rel : folderOf (rel);
                e.reason = reason;
                e.detail = detail + (when.empty() ? std::string() : " Scan of " + when + ".");
                out.push_back (std::move (e));
            };
            for (auto& a : (*d)["access_errors"].items())
                add (a["folder"].asString(), "Folder could not be read: " + a["message"].asString(),
                     "Its files are not in the library until it can be read. Nothing under it is marked missing. Check the folder's permissions in Finder (Get Info) "
                     "and that SONIC-VAULT may use removable volumes (System Settings › Privacy & Security › Files and Folders).", true);
            for (auto& x : (*d)["examples"].items())
                add (x["path"].asString(), "Left out: " + library::exclusionReasonText (x["reason"].asString()),
                     x["detail"].asString().empty() ? std::string ("Example of this reason.") : x["detail"].asString() + ". Example of this reason.", false);
        }
        return out;
    }

    std::string extra, order = " ORDER BY l.name, s.rel_path";
    if (s == HealthSection::duplicates)
    {
        extra = ", (SELECT count(*) FROM sample_files d WHERE d.content_hash = s.content_hash AND d.status NOT IN ('missing', 'trashed')), hex(s.content_hash)";
        order = " ORDER BY s.content_hash, l.name, s.rel_path";
    }
    else if (s == HealthSection::quality)
        extra = ", f.clip_status, f.hard_clip_events, f.full_scale_samples, COALESCE(json_extract(f.extra_json, '$.warning'), ''), f.dc_offset, s.duration_ms,"
                " f.dc_uncertainty, f.clip_event_density, f.clip_affected_pct, " + currentStage ("clipping") + ", " + currentStage ("dc") + ","
                " (SELECT w.verdict || CASE WHEN w.review_reason IS NULL THEN '' ELSE ', needs review' END FROM warning_acknowledgement_state w WHERE w.sample_id = s.id AND w.warning ="
                " CASE f.clip_status WHEN 'over_full_scale_float' THEN 'float_over' ELSE 'clipping' END)";
    else if (s == HealthSection::analysis)
        extra = ", s.status, (SELECT group_concat(a.stage || ' ' || a.version, ', ') FROM analysis_stages a WHERE a.sample_id = s.id AND " + staleStageCase() + ")";
    else if (s == HealthSection::decode || s == HealthSection::unsupported)
        extra = ", (SELECT a.version FROM analysis_stages a WHERE a.sample_id = s.id AND a.stage = 'decode'),"
                " (SELECT COALESCE(a.detail, '') FROM analysis_stages a WHERE a.sample_id = s.id AND a.stage = 'decode'), COALESCE(s.last_probed_at, '')";

    auto st = c.db.prepare (std::string (fileColumns) + extra + fileJoins + sectionCondition (s) + filterClause + order + " LIMIT ?3");
    st.bind (1, filter).bind (2, likePattern (filter)).bind (3, (std::int64_t) limit);
    library::SamplePaths paths (c.db);                  // SV-R44: one read of each library's aliases
    std::string lastHash;
    int group = 0;
    while (st.step())
    {
        HealthEntry e;
        e.sampleId = st.int64 (0);
        e.libraryId = st.int64 (1);
        e.library = st.text (2);
        const auto rel = st.text (5);
        e.path = paths.file (e.libraryId, rel).revealPath();   // SV-R44: the file itself, through a Finder alias's target
        e.file = st.text (6);
        e.folder = folderOf (rel);
        e.extension = st.text (7);
        e.code = st.text (8);
        const auto err = st.text (9);
        switch (s)
        {
            case HealthSection::decode:
            case HealthSection::unsupported:
            {
                // SV-R14: which version found the failure, what it tried, and when.
                const std::string version = st.isNull (10) ? std::string() : st.text (10);
                const bool stale = version != audio::decodeStageVersion;
                e.reason = reasonFor (e.code) + (stale ? " (found by an older version; retried by the next scan)" : "");
                const std::string stageDetail = st.isNull (11) ? std::string() : st.text (11);
                e.detail = (stageDetail.empty() ? err : stageDetail)
                         + (version.empty() ? std::string() : " [" + version + (st.text (12).empty() ? std::string() : ", checked " + st.text (12)) + "]");
                e.canRetry = true;
                break;
            }
            case HealthSection::missing:
                e.reason = "Not found at its last known location";
                e.detail = "The library's drive is connected but this file is gone. If you moved it, a rescan finds it again;"
                           " your edits are kept until you remove the library.";
                break;
            case HealthSection::duplicates:
            {
                const auto hash = st.text (11);
                if (hash != lastHash) { ++group; lastHash = hash; }
                e.reason = "Identical bytes to " + std::to_string (st.int64 (10) - 1) + (st.int64 (10) == 2 ? " other file" : " other files");
                e.detail = "Group " + std::to_string (group) + ". Exact copies are only listed; nothing is deleted or merged.";
                break;
            }
            case HealthSection::quality:
            {
                std::vector<std::string> why;
                const auto clip = st.text (10);
                const bool clipCurrent = st.int32 (19) != 0, dcCurrent = st.int32 (20) != 0;
                if (clipCurrent && clip == "suspected_hard_clipping")
                    why.push_back ("Suspected hard clipping (" + std::to_string (st.int64 (11)) + " flat tops"
                                   + (st.isNull (17) ? std::string() : ", " + dbFixed (st.real (17), 1) + " per second")
                                   + (st.isNull (18) ? std::string() : ", " + dbFixed (st.real (18), 2) + " % of samples") + ")");
                else if (clipCurrent && clip == "over_full_scale_float")
                    why.push_back ("Floating-point samples above full scale (" + std::to_string (st.int64 (12)) + " samples)");
                if (! st.text (13).empty()) why.push_back ("Shorter than its header says");
                if (dcCurrent && ! st.isNull (14))
                {
                    const double u = st.isNull (16) ? 0.0 : st.real (16);
                    const auto level = analysis::dcLevel (st.real (14), u, c.dc);
                    if (level >= analysis::DcLevel::warning)
                        why.push_back ("DC offset " + dbFixed (st.real (14), 4) + " +/- " + dbFixed (u, 4) + " (" + analysis::dcLevelName (level) + ")");
                }
                if (! st.isNull (21) && ! why.empty() && clipCurrent && (clip == "suspected_hard_clipping" || clip == "over_full_scale_float"))
                    why.front() += st.text (21) == "intentional" ? ", acknowledged as intentional processing" : ", acknowledged as acceptable";
                for (std::size_t i = 0; i < why.size(); ++i) e.reason += (i ? "; " : "") + why[i];
                e.acknowledged = ! st.isNull (21);
                e.detail = (st.text (13).empty() ? std::string() : st.text (13) + ". ")
                         + "Warnings only: SONIC-VAULT never changes the file. See the Analysis tab for the measurements.";
                break;
            }
            case HealthSection::analysis:
            {
                const auto status = st.text (10);
                const bool queued = c.scanning;
                if (status == "discovered" || status == "probed")
                {
                    e.reason = queued ? "Not yet analysed (queued)" : "Not yet analysed";
                    e.detail = "Found but not analysed yet. The background scan reaches it; pausing analysis stops it.";
                }
                else
                {
                    e.reason = queued ? "Results from an older method (queued)" : "Results from an older method";
                    e.detail = "Outdated: " + (st.isNull (11) ? std::string ("measurements not recorded by stage") : st.text (11))
                             + ". The next scan redoes only what changed; names and folders without decoding.";
                }
                e.canRetry = true;
                break;
            }
            default: break;
        }
        out.push_back (std::move (e));
    }
    return out;
}

std::string summaryImpl (HealthContext& c, HealthSection s)
{
    std::ostringstream o;
    auto byCode = [&] (const char* status)
    {
        auto st = c.db.prepare ("SELECT COALESCE(error_code, ''), count(*) FROM sample_files WHERE status = ?1 GROUP BY 1 ORDER BY 2 DESC");
        st.bind (1, status);
        while (st.step()) o << "  " << reasonFor (st.text (0)) << ": " << st.int64 (1) << "\n";
        auto ex = c.db.prepare ("SELECT extension, count(*) FROM sample_files WHERE status = ?1 GROUP BY 1 ORDER BY 2 DESC LIMIT 12");
        ex.bind (1, status);
        std::string exts;
        while (ex.step()) exts += (exts.empty() ? "" : ", ") + (ex.text (0).empty() ? std::string ("no extension") : "." + ex.text (0)) + " " + std::to_string (ex.int64 (1));
        if (! exts.empty()) o << "By extension: " << exts << "\n";
    };
    switch (s)
    {
        case HealthSection::overview:
        {
            library::refreshVolumeStates (c.db);
            const auto h = library::healthReport (c.db);
            const auto n = countsImpl (c);
            o << "Files known: " << h.samples << "\n"
              << "Analysed: " << h.analysed << "\n"
              << "Waiting for analysis or out of date: " << n[(std::size_t) HealthSection::analysis] << "\n"
              << "Decode failures: " << h.corrupt << "\n"
              << "Unsupported: " << h.unsupported << "\n"
              << "Missing: " << h.missing << "\n"
              << "Libraries on offline drives: " << c.db.scalarInt ("SELECT count(*) FROM libraries l JOIN volumes v ON v.id = l.volume_id WHERE l.state = 'offline' OR v.state = 'offline'") << "\n"
              << "Exact duplicates: " << h.duplicateFiles << " files in " << h.duplicateGroups << " groups\n"
              << "Audio quality warnings: " << n[(std::size_t) HealthSection::quality] << "\n"
              << "Files you have edited: " << h.userEdited << "\n\n";
            o << "Content types (automatic, or yours where you set one):\n";
            auto ct = c.db.prepare ("SELECT COALESCE(content_type_user, content_type, ''), count(*) FROM sample_files GROUP BY 1 ORDER BY 2 DESC");
            while (ct.step()) o << "  " << (ct.text (0).empty() ? std::string ("Not classified yet") : typeLabel (ct.text (0))) << ": " << ct.int64 (1) << "\n";
            o << "\nLibraries:\n";
            for (const auto& l : library::listLibraries (c.db))
                o << "  " << l.name << ": " << (l.purpose == "reference" ? "reference music" : l.purpose == "mixed" ? "mixed" : "samples")
                  << (l.enabled ? "" : ", disabled") << (l.online ? "" : ", offline") << "\n";
            o << "\n" << (c.names ? c.status : withoutLibraryNames (c.db, c.status)) << "\n\nChoose a section on the left for the files behind each number.";
            break;
        }
        case HealthSection::analysis:
        {
            o << "Each result records the method that produced it. Results from an older method are outdated, not current: a scan redoes "
                 "only what changed (names, folders and content types without decoding).\n\n";
            o << "Stage: complete / outdated / not yet analysed / failed / unavailable\n";
            for (const auto& c : library::stageCounts (c.db))
            {
                if (c.current.empty()) { o << "  " << c.label << ": not in this build\n"; continue; }
                o << "  " << c.label << " (" << c.current << "): " << c.complete << " / " << c.outdated << " / " << c.notAnalysed << " / " << c.failed << " / " << c.unavailable << "\n";
            }
            o << (c.scanning ? "A scan is running now: outdated and unanalysed files are queued." : "No scan is running. Retry Analysis starts one for the selected files.");
            break;
        }
        case HealthSection::decode:
            o << "Files that look like audio but could not be decoded, by reason:\n";
            byCode ("corrupt");
            o << "Built-in decoders are tried first, then Core Audio. The file is never changed. Retry Analysis tries again "
                 "(for example after re-downloading or replacing a damaged file).";
            break;
        case HealthSection::unsupported:
            o << "Files SONIC-VAULT does not analyse, by reason:\n";
            byCode ("unsupported");
            o << "Files in the cloud are not downloaded automatically: download them in Finder, then use Retry Analysis.";
            break;
        case HealthSection::missing:
            o << "Files that were in a connected library but are no longer at their last known location. "
                 "A rescan finds files that were moved inside the library. Edits, ratings and collection entries are kept.";
            break;
        case HealthSection::offline:
            o << "Libraries whose drive is not connected. Their files stay in the catalogue and in collections; "
                 "they cannot be auditioned until the drive is back.";
            // SV-R44: counts only (the privacy-safe export shows this text).
            if (const auto links = c.db.scalarInt (unavailableLinksCount); links > 0)
                o << "\n\nAlso listed: " << links << (links == 1 ? " Finder alias or folder link" : " Finder aliases or folder links")
                  << " whose target is not available (its drive is not connected, or it was not found). The files found through them"
                     " are kept the same way, and come back when the target is found again.";
            break;
        case HealthSection::discovery:
        {
            // SV-R42: what the latest walk of each library saw, so a library with fewer files than its
            // folder can be explained.
            o << "What the latest scan of each library found in its folders, and what it left out and why.\n\n";
            auto st = c.db.prepare (std::string ("SELECT CASE WHEN ?1 THEN l.name ELSE 'library #' || l.id END, j.discovery_json, j.finished_at, j.kind"
                                                 " FROM scan_jobs j JOIN libraries l ON l.id = j.library_id")
                                    + latestDiscoveryJoin + " ORDER BY l.name");
            st.bind (1, c.names ? 1 : 0);
            bool any = false;
            while (st.step())
            {
                auto d = json::parse (st.text (1));
                if (! d) continue;
                any = true;
                auto n = [&] (const char* k) { const auto& v = (*d)[k]; return v.isNumber() ? std::to_string ((std::int64_t) v.asNumber()) : std::string ("0"); };
                o << st.text (0) << (st.isNull (2) ? std::string() : " (" + st.text (3) + " scan, " + st.text (2) + ")") << ":\n"
                  << "  Folders read: " << n ("directories_visited") << "; could not be read: " << n ("directories_unreadable") << "\n"
                  << "  Files seen: " << n ("files") << "; audio files: " << n ("audio_candidates")
                  << " (recognised by content, no audio extension: " << n ("recognised_by_content") << ")\n"
                  << "  Folder links followed: " << n ("folder_links_followed") << "; Finder aliases followed: " << n ("finder_aliases_followed") << "\n";
                std::string left;
                for (auto& [k, v] : (*d)["excluded"].members()) left += (left.empty() ? "" : "; ") + library::exclusionReasonText (k) + " " + std::to_string ((std::int64_t) v.asNumber());
                o << "  Left out: " << (left.empty() ? std::string ("nothing") : left) << "\n";
                std::string exts;
                for (auto& [k, v] : (*d)["excluded_extensions"].members()) exts += (exts.empty() ? "" : ", ") + (k.front() == '(' ? k : "." + k) + " " + std::to_string ((std::int64_t) v.asNumber());
                if (! exts.empty()) o << "  Left-out files by extension: " << exts << "\n";
                o << "  The walk read every folder: " << ((*d)["complete"].isBool() && (*d)["complete"].asBool() ? "yes" : "NO (see the list below)") << "\n\n";
            }
            if (! any) o << "No scan has recorded its folder walk yet (scans by earlier versions did not). Rescan a library to see it.\n\n";
            o << "Audio files are recognised by extension, and files with no or an unknown extension by their content (old Mac AIFF files). "
                 "Hidden files, links to folders already in the library and formats this build does not read are left out and counted. "
                 "Your files are only read, never changed.";
            break;
        }
        case HealthSection::duplicates:
            o << "Files with byte-for-byte identical contents (same content hash). Listed for information only: "
                 "SONIC-VAULT never deletes, moves or merges files.";
            break;
        case HealthSection::quality:
        {
            o << "Warnings from measurement, by kind:\n";
            auto st = c.db.prepare ("SELECT f.clip_status, count(*) FROM sample_features f JOIN sample_files s ON s.id = f.sample_id"
                                   " WHERE s.status = 'analysed' GROUP BY 1 ORDER BY 2 DESC");
            while (st.step()) o << "  " << (st.isNull (0) ? std::string ("clipping not measured (older method; re-measured on the next scan)") : clipLabel (st.text (0))) << ": " << st.int64 (1) << "\n";
            o << "  shorter than the header says: " << c.db.scalarInt ("SELECT count(*) FROM sample_features WHERE json_extract(extra_json, '$.warning') LIKE 'truncated%'") << "\n";
            o << "Acknowledged by you (listened to and accepted; measurements unchanged): "
              << c.db.scalarInt ("SELECT count(*) FROM warning_acknowledgement_state WHERE verdict = 'intentional' AND review_reason IS NULL") << " as intentional processing, "
              << c.db.scalarInt ("SELECT count(*) FROM warning_acknowledgement_state WHERE verdict = 'acceptable' AND review_reason IS NULL") << " as acceptable; "
              << c.db.scalarInt ("SELECT count(*) FROM warning_acknowledgement_state WHERE review_reason IS NOT NULL") << " need your review (the file changed, or the finding is no longer the one you acknowledged); "
              << c.db.scalarInt ("SELECT count(*) FROM warning_acknowledgements WHERE ended_at IS NOT NULL") << " earlier acknowledgements kept in the history.\n";
            o << "These are measurements of the waveform, not judgements of how it sounds: suspected clipping can be deliberate limiting.\n";
            o << "Listed below: suspected hard clipping (three or more flat tops at full scale, entered and left abruptly), floating-point samples "
                 "above full scale, truncated files, and a DC offset of at least 0.02 on sounds of one second or longer. A sound that merely "
                 "peaks at full scale (normalised) is not a warning. Nothing is repaired or normalised.";
            break;
        }
        case HealthSection::performance: break;    // built from the app's measurements by AppModel::healthSummary
        default: break;
    }
    return o.str();
}

std::string exportImpl (HealthContext& c, bool includeNames, const std::string& performanceText)
{
    std::ostringstream o;
    o << "# SONIC-VAULT library health\n\n"
      << (includeNames ? "This export includes file names and library-relative paths (you chose to include them).\n\n"
                       : "Counts and reasons only: no file names, folder names or paths.\n\n");
    c.names = includeNames;
    for (int i = 0; i < (int) HealthSection::count; ++i)
    {
        const auto s = (HealthSection) i;
        if (s == HealthSection::performance) continue;
        o << "## " << AppModel::healthSectionName (s) << "\n\n";
        auto text = summaryImpl (c, s);
        if (! includeNames && s == HealthSection::overview)
        {
            // Library names can identify a collection; leave them out of the privacy-safe export.
            const auto a = text.find ("\nLibraries:\n");
            const auto b = a == std::string::npos ? std::string::npos : text.find ("\n\n", a + 1);
            if (a != std::string::npos) text.erase (a, b == std::string::npos ? std::string::npos : b - a);
        }
        o << "```\n" << text << "\n```\n\n";
        if (includeNames)
        {
            const auto entries = entriesImpl (c, s, {}, 5000);
            for (const auto& e : entries)
                o << "- " << e.library << ": " << (e.folder.empty() || s == HealthSection::offline ? "" : e.folder + "/") << e.file << " | " << e.reason
                  << (e.detail.empty() ? "" : " | " + e.detail) << "\n";
            if (entries.size() >= 5000) o << "- (first 5,000 shown)\n";
            if (! entries.empty()) o << "\n";
        }
    }
    o << "## Performance\n\n" << performanceText << "\n";
    return o.str();
}

} // namespace

// The section queries run on whichever connection the caller passes: the interface's own for the
// self-test and other synchronous callers, a worker's own for the Library Health window (SV-R26),
// so the window never queries (or waits for the scanner's write lock) on the message thread.
std::array<std::int64_t, (std::size_t) HealthSection::count> AppModel::healthCounts()
{
    StallScope stallScope ("library health: counts");
    HealthContext c { *db, dcThresholds, scanRunning(), statusText() };
    return countsImpl (c);
}

std::vector<HealthEntry> AppModel::healthEntries (HealthSection s, const std::string& filter, std::size_t limit)
{
    StallScope stallScope ("library health: list");
    HealthContext c { *db, dcThresholds, scanRunning(), statusText() };
    return entriesImpl (c, s, filter, limit);
}

std::string AppModel::healthPerformanceText()
{
    std::ostringstream o;
    const auto md = evidenceMarkdown();
    const auto from = md.find ("## Scans in this session");
    const auto to = md.find ("## Not covered by this report");
    o << (from == std::string::npos ? md : md.substr (from, to == std::string::npos ? std::string::npos : to - from));
    o << "\nHelp > Run Performance Check and Help > Run 100,000-Sample Search Benchmark add search timings here.";
    return o.str();
}

std::string AppModel::healthSummary (HealthSection s)
{
    StallScope stallScope ("library health: summary");
    if (s == HealthSection::performance) return healthPerformanceText();
    HealthContext c { *db, dcThresholds, scanRunning(), statusText() };
    return summaryImpl (c, s);
}

std::string AppModel::healthExport (bool includeNames)
{
    StallScope stallScope ("library health: export");
    HealthContext c { *db, dcThresholds, scanRunning(), statusText() };
    return exportImpl (c, includeNames, healthPerformanceText());
}

void AppModel::healthAsync (HealthSection s, const std::string& filter, std::size_t limit, bool withCounts, std::function<void (HealthResult)> done, int ackFilter)
{
    StallScope stallScope ("library health: request");
    const auto flag = alive;
    const fs::path file = opts.database;
    const auto dc = dcThresholds;
    const bool scanning = scanRunning();
    const std::string status = statusText();
    // The performance text comes from the app's own measurements: built here, cheaply.
    std::string performance = s == HealthSection::performance ? healthPerformanceText() : std::string();
    background.push_back (std::async (std::launch::async, [=, performance = std::move (performance)]
    {
        HealthResult r;
        r.section = s;
        try
        {
            auto conn = db::Database::open (file);       // read-write: refreshing volume states writes
            HealthContext c { *conn, dc, scanning, status, ackFilter };
            if (withCounts) { r.counts = countsImpl (c); r.hasCounts = true; }
            r.summary = s == HealthSection::performance ? performance : summaryImpl (c, s);
            r.entries = entriesImpl (c, s, filter, limit);
        }
        catch (const std::exception& e) { r.error = e.what(); }
        juce::MessageManager::callAsync ([flag, done, r = std::move (r)]() mutable { if (*flag && done) done (std::move (r)); });
    }));
}

void AppModel::healthExportAsync (bool includeNames, std::function<void (std::string text, std::string error)> done)
{
    const auto flag = alive;
    const fs::path file = opts.database;
    const auto dc = dcThresholds;
    const bool scanning = scanRunning();
    const std::string status = statusText();
    std::string performance = healthPerformanceText();
    background.push_back (std::async (std::launch::async, [=, performance = std::move (performance)]
    {
        std::string text, error;
        try
        {
            auto conn = db::Database::open (file);
            HealthContext c { *conn, dc, scanning, status };
            text = exportImpl (c, includeNames, performance);
        }
        catch (const std::exception& e) { error = e.what(); }
        juce::MessageManager::callAsync ([flag, done, text = std::move (text), error = std::move (error)] { if (*flag && done) done (text, error); });
    }));
}

} // namespace sv::gui
