#include "sv/library/Library.h"
#include "sv/db/Database.h"
#include <sstream>

namespace sv::library {

HealthReport healthReport (db::Database& db)
{
    HealthReport h;
    auto st = db.prepare ("SELECT status, count(*) FROM sample_files GROUP BY status");
    while (st.step())
    {
        const auto s = st.text (0); const auto n = st.int64 (1);
        h.samples += n;
        if (s == "analysed") h.analysed += n;
        else if (s == "discovered" || s == "probed") h.pending += n;
        else if (s == "missing") h.missing += n;
        else if (s == "offline") h.offline += n;
        else if (s == "corrupt") h.corrupt += n;
        else if (s == "unsupported") h.unsupported += n;
    }
    h.offline += db.scalarInt ("SELECT count(*) FROM sample_files s JOIN libraries l ON l.id = s.library_id WHERE l.state = 'offline'");
    // SV-R16: suspected hard clipping by the flat-top method (features/1.1.0). Rows measured by the old
    // method have no clip_status and are not counted; the next scan re-measures them.
    h.clipped = db.scalarInt ("SELECT count(*) FROM sample_features WHERE clip_status IN ('suspected_hard_clipping', 'over_full_scale_float')");
    h.duplicateGroups = db.scalarInt ("SELECT count(*) FROM (SELECT content_hash FROM sample_files WHERE content_hash IS NOT NULL GROUP BY content_hash HAVING count(*) > 1)");
    h.duplicateFiles = db.scalarInt ("SELECT COALESCE(sum(n), 0) FROM (SELECT count(*) AS n FROM sample_files WHERE content_hash IS NOT NULL GROUP BY content_hash HAVING count(*) > 1)");
    h.userEdited = db.scalarInt ("SELECT count(DISTINCT sample_id) FROM sample_attributes WHERE source IN ('user_confirmed','user_override')");
    // SV-R44: files behind an alias or link whose target is away are kept and reported, never missing.
    h.behindUnavailableLinks = db.scalarInt ("SELECT count(*) FROM sample_files s JOIN libraries l ON l.id = s.library_id WHERE l.state <> 'offline'"
                                             " AND EXISTS (SELECT 1 FROM library_links k WHERE k.library_id = s.library_id AND k.state <> 'available'"
                                             " AND (s.rel_path = k.item_rel OR substr(s.rel_path, 1, length(k.item_rel) + 1) = k.item_rel || '/'))");
    auto off = db.prepare ("SELECT l.name, v.last_mount_path || '/' || l.root_rel_path FROM libraries l JOIN volumes v ON v.id = l.volume_id WHERE l.state = 'offline'");
    while (off.step()) h.librariesOffline.emplace_back (off.text (0), off.text (1));
    auto err = db.prepare ("SELECT rel_path, error_code || ': ' || COALESCE(detail, '') FROM scan_errors ORDER BY id DESC LIMIT 50");
    while (err.step()) h.recentErrors.emplace_back (err.text (0), err.text (1));
    return h;
}

std::string HealthReport::text() const
{
    std::ostringstream o;
    o << "Samples:            " << samples << "\n"
      << "Analysed:           " << analysed << "\n"
      << "Waiting for scan:   " << pending << "\n"
      << "Missing files:      " << missing << "\n"
      << "On offline drives:  " << offline << "\n";
    if (behindUnavailableLinks > 0) o << "Behind unavailable aliases or links: " << behindUnavailableLinks << "\n";
    o << "Could not decode:   " << corrupt << "\n"
      << "Suspected clipping: " << clipped << "\n"
      << "Exact duplicates:   " << duplicateFiles << " files in " << duplicateGroups << " groups\n"
      << "Edited by you:      " << userEdited << "\n";
    for (auto& [n, p] : librariesOffline) o << "Offline library:    " << n << " (" << p << ")\n";
    for (auto& [p, e] : recentErrors) o << "Error:              " << p << " — " << e << "\n";
    return o.str();
}

} // namespace sv::library
