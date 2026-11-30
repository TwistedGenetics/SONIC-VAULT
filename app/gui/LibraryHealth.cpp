// Library Health window data (SV-R15): one query per section, plain-language reasons, and an export
// that contains counts and reasons only unless the user asks for file names.
#include "AppModel.h"
#include "sv/analysis/Features.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include <cmath>
#include <map>
#include <sstream>

namespace sv::gui {
namespace fs = std::filesystem;

namespace {

/** Plain-language reason for a decode or probe failure code (codes come from sv_audio_io and the scanner). */
std::string reasonFor (const std::string& code)
{
    static const std::map<std::string, std::string> m {
        { "cloud_placeholder", "In the cloud, not downloaded to this Mac" },
        { "read_error",        "Could not be read from the disk" },
        { "empty",             "Empty file (no audio)" },
        { "bad_header",        "Damaged or unreadable header" },
        { "codec_unsupported", "Compression format not supported" },
        { "decode_error",      "Audio data could not be decoded" },
        { "not_audio",         "Not an audio file" },
        { "truncated",         "File is cut short" },
        { "bad_format",        "Header describes an impossible format" },
        { "too_long",          "Longer than the 24-hour analysis limit" },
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

std::string sectionCondition (HealthSection s)
{
    switch (s)
    {
        case HealthSection::analysis:
            return " WHERE (s.status IN ('discovered', 'probed') OR (s.status = 'analysed' AND NOT EXISTS"
                   " (SELECT 1 FROM sample_features f WHERE f.sample_id = s.id AND f.algo_version = ?4)))";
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
            return " JOIN sample_features f ON f.sample_id = s.id WHERE s.status = 'analysed' AND (f.clip_status IN ('suspected_hard_clipping', 'over_full_scale_float')"
                   " OR json_extract(f.extra_json, '$.warning') LIKE 'truncated%' OR (abs(f.dc_offset) >= 0.02 AND s.duration_ms >= 1000))";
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
        case HealthSection::duplicates:  return "Duplicates";
        case HealthSection::quality:     return "Audio quality warnings";
        case HealthSection::performance: return "Performance";
        default: return "";
    }
}

std::array<std::int64_t, (std::size_t) HealthSection::count> AppModel::healthCounts()
{
    library::refreshVolumeStates (*db);
    std::array<std::int64_t, (std::size_t) HealthSection::count> n {};
    n.fill (-1);
    n[(std::size_t) HealthSection::overview] = db->scalarInt ("SELECT count(*) FROM sample_files");
    for (auto s : { HealthSection::analysis, HealthSection::decode, HealthSection::unsupported, HealthSection::missing,
                    HealthSection::duplicates, HealthSection::quality })
    {
        auto st = db->prepare ("SELECT count(*)" + std::string (fileJoins) + sectionCondition (s) + filterClause);
        st.bind (1, "").bind (2, "%");
        if (s == HealthSection::analysis) st.bind (4, analysis::featuresAlgoVersion);
        n[(std::size_t) s] = st.step() ? st.int64 (0) : 0;
    }
    n[(std::size_t) HealthSection::offline] = db->scalarInt ("SELECT count(*) FROM libraries l JOIN volumes v ON v.id = l.volume_id WHERE l.state = 'offline' OR v.state = 'offline'");
    return n;
}

std::vector<HealthEntry> AppModel::healthEntries (HealthSection s, const std::string& filter, std::size_t limit)
{
    std::vector<HealthEntry> out;
    if (s == HealthSection::overview || s == HealthSection::performance) return out;
    if (s == HealthSection::offline)
    {
        library::refreshVolumeStates (*db);
        auto st = db->prepare ("SELECT l.id, l.name, v.last_mount_path, l.root_rel_path, v.name, (SELECT count(*) FROM sample_files WHERE library_id = l.id)"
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
        return out;
    }

    std::string extra, order = " ORDER BY l.name, s.rel_path";
    if (s == HealthSection::duplicates)
    {
        extra = ", (SELECT count(*) FROM sample_files d WHERE d.content_hash = s.content_hash AND d.status NOT IN ('missing', 'trashed')), hex(s.content_hash)";
        order = " ORDER BY s.content_hash, l.name, s.rel_path";
    }
    else if (s == HealthSection::quality)
        extra = ", f.clip_status, f.hard_clip_events, f.full_scale_samples, COALESCE(json_extract(f.extra_json, '$.warning'), ''), f.dc_offset, s.duration_ms";
    else if (s == HealthSection::analysis)
        extra = ", s.status, (SELECT algo_version FROM sample_features f WHERE f.sample_id = s.id)";

    auto st = db->prepare (std::string (fileColumns) + extra + fileJoins + sectionCondition (s) + filterClause + order + " LIMIT ?3");
    st.bind (1, filter).bind (2, likePattern (filter)).bind (3, (std::int64_t) limit);
    if (s == HealthSection::analysis) st.bind (4, analysis::featuresAlgoVersion);
    std::string lastHash;
    int group = 0;
    while (st.step())
    {
        HealthEntry e;
        e.sampleId = st.int64 (0);
        e.libraryId = st.int64 (1);
        e.library = st.text (2);
        const auto rel = st.text (5);
        e.path = joinPath (st.text (3), st.text (4), rel);
        e.file = st.text (6);
        e.folder = folderOf (rel);
        e.extension = st.text (7);
        e.code = st.text (8);
        const auto err = st.text (9);
        switch (s)
        {
            case HealthSection::decode:
            case HealthSection::unsupported:
                e.reason = reasonFor (e.code);
                e.detail = err;
                e.canRetry = true;
                break;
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
                if (clip == "suspected_hard_clipping")
                    why.push_back ("Suspected hard clipping (" + std::to_string (st.int64 (11)) + " flat tops at full scale)");
                else if (clip == "over_full_scale_float")
                    why.push_back ("Floating-point samples above full scale (" + std::to_string (st.int64 (12)) + " samples)");
                if (! st.text (13).empty()) why.push_back ("Shorter than its header says");
                if (! st.isNull (14) && std::abs (st.real (14)) >= 0.02 && st.int64 (15) >= 1000) why.push_back ("DC offset " + dbFixed (st.real (14), 3));
                for (std::size_t i = 0; i < why.size(); ++i) e.reason += (i ? "; " : "") + why[i];
                e.detail = (st.text (13).empty() ? std::string() : st.text (13) + ". ")
                         + "Warnings only: SONIC-VAULT never changes the file. See the Analysis tab for the measurements.";
                break;
            }
            case HealthSection::analysis:
            {
                const auto status = st.text (10);
                if (status == "analysed")
                {
                    e.reason = "Analysed with an older method";
                    e.detail = "Measured with " + (st.isNull (11) ? std::string ("an unknown version") : st.text (11)) + "; the next scan measures it again with "
                             + analysis::featuresAlgoVersion + ".";
                }
                else
                {
                    e.reason = "Waiting for analysis";
                    e.detail = "Found but not analysed yet. The background scan reaches it shortly; pausing analysis stops it.";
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

std::string AppModel::healthSummary (HealthSection s)
{
    std::ostringstream o;
    auto byCode = [&] (const char* status)
    {
        auto st = db->prepare ("SELECT COALESCE(error_code, ''), count(*) FROM sample_files WHERE status = ?1 GROUP BY 1 ORDER BY 2 DESC");
        st.bind (1, status);
        while (st.step()) o << "  " << reasonFor (st.text (0)) << ": " << st.int64 (1) << "\n";
        auto ex = db->prepare ("SELECT extension, count(*) FROM sample_files WHERE status = ?1 GROUP BY 1 ORDER BY 2 DESC LIMIT 12");
        ex.bind (1, status);
        std::string exts;
        while (ex.step()) exts += (exts.empty() ? "" : ", ") + (ex.text (0).empty() ? std::string ("no extension") : "." + ex.text (0)) + " " + std::to_string (ex.int64 (1));
        if (! exts.empty()) o << "By extension: " << exts << "\n";
    };
    switch (s)
    {
        case HealthSection::overview:
        {
            library::refreshVolumeStates (*db);
            const auto h = library::healthReport (*db);
            const auto n = healthCounts();
            o << "Files known: " << h.samples << "\n"
              << "Analysed: " << h.analysed << "\n"
              << "Waiting for analysis or out of date: " << n[(std::size_t) HealthSection::analysis] << "\n"
              << "Decode failures: " << h.corrupt << "\n"
              << "Unsupported: " << h.unsupported << "\n"
              << "Missing: " << h.missing << "\n"
              << "Libraries on offline drives: " << n[(std::size_t) HealthSection::offline] << "\n"
              << "Exact duplicates: " << h.duplicateFiles << " files in " << h.duplicateGroups << " groups\n"
              << "Audio quality warnings: " << n[(std::size_t) HealthSection::quality] << "\n"
              << "Files you have edited: " << h.userEdited << "\n\n";
            o << "Content types (automatic, or yours where you set one):\n";
            auto ct = db->prepare ("SELECT COALESCE(content_type_user, content_type, ''), count(*) FROM sample_files GROUP BY 1 ORDER BY 2 DESC");
            while (ct.step()) o << "  " << (ct.text (0).empty() ? std::string ("Not classified yet") : typeLabel (ct.text (0))) << ": " << ct.int64 (1) << "\n";
            o << "\nLibraries:\n";
            for (const auto& l : library::listLibraries (*db))
                o << "  " << l.name << ": " << (l.purpose == "reference" ? "reference music" : l.purpose == "mixed" ? "mixed" : "samples")
                  << (l.enabled ? "" : ", disabled") << (l.online ? "" : ", offline") << "\n";
            o << "\n" << statusText() << "\n\nChoose a section on the left for the files behind each number.";
            break;
        }
        case HealthSection::analysis:
        {
            o << "Files found but not analysed yet, and files measured with an older analysis method (re-measured on the next scan).\n\nBy state:\n";
            auto st = db->prepare ("SELECT status, count(*) FROM sample_files GROUP BY 1 ORDER BY 2 DESC");
            while (st.step()) o << "  " << st.text (0) << ": " << st.int64 (1) << "\n";
            o << "Analysis method in use: " << analysis::featuresAlgoVersion << "\n";
            auto av = db->prepare ("SELECT algo_version, count(*) FROM sample_features GROUP BY 1 ORDER BY 2 DESC");
            while (av.step()) o << "  measured with " << av.text (0) << ": " << av.int64 (1) << "\n";
            o << (scanRunning() ? "A scan is running now." : "No scan is running. Retry Analysis starts one for the selected files.");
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
            break;
        case HealthSection::duplicates:
            o << "Files with byte-for-byte identical contents (same content hash). Listed for information only: "
                 "SONIC-VAULT never deletes, moves or merges files.";
            break;
        case HealthSection::quality:
        {
            o << "Warnings from measurement, by kind:\n";
            auto st = db->prepare ("SELECT f.clip_status, count(*) FROM sample_features f JOIN sample_files s ON s.id = f.sample_id"
                                   " WHERE s.status = 'analysed' GROUP BY 1 ORDER BY 2 DESC");
            while (st.step()) o << "  " << (st.isNull (0) ? std::string ("clipping not measured (older method; re-measured on the next scan)") : clipLabel (st.text (0))) << ": " << st.int64 (1) << "\n";
            o << "  shorter than the header says: " << db->scalarInt ("SELECT count(*) FROM sample_features WHERE json_extract(extra_json, '$.warning') LIKE 'truncated%'") << "\n";
            o << "Listed below: suspected hard clipping (three or more flat tops at full scale, entered and left abruptly), floating-point samples "
                 "above full scale, truncated files, and a DC offset of at least 0.02 on sounds of one second or longer. A sound that merely "
                 "peaks at full scale (normalised) is not a warning. Nothing is repaired or normalised.";
            break;
        }
        case HealthSection::performance:
        {
            const auto md = evidenceMarkdown();
            const auto from = md.find ("## Scans in this session");
            const auto to = md.find ("## Not covered by this report");
            o << (from == std::string::npos ? md : md.substr (from, to == std::string::npos ? std::string::npos : to - from));
            o << "\nHelp > Run Performance Check and Help > Run 100,000-Sample Search Benchmark add search timings here.";
            break;
        }
        default: break;
    }
    return o.str();
}

std::string AppModel::healthExport (bool includeNames)
{
    std::ostringstream o;
    o << "# SONIC-VAULT library health\n\n"
      << (includeNames ? "This export includes file names and library-relative paths (you chose to include them).\n\n"
                       : "Counts and reasons only: no file names, folder names or paths.\n\n");
    for (int i = 0; i < (int) HealthSection::count; ++i)
    {
        const auto s = (HealthSection) i;
        if (s == HealthSection::performance) continue;
        o << "## " << healthSectionName (s) << "\n\n";
        auto text = healthSummary (s);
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
            const auto entries = healthEntries (s, {}, 5000);
            for (const auto& e : entries)
                o << "- " << e.library << ": " << (e.folder.empty() || s == HealthSection::offline ? "" : e.folder + "/") << e.file << " | " << e.reason
                  << (e.detail.empty() ? "" : " | " + e.detail) << "\n";
            if (entries.size() >= 5000) o << "- (first 5,000 shown)\n";
            if (! entries.empty()) o << "\n";
        }
    }
    o << "## Performance\n\n" << healthSummary (HealthSection::performance) << "\n";
    return o.str();
}

} // namespace sv::gui
