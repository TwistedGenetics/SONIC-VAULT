#include "sv/library/Changes.h"
#include "sv/library/Library.h"
#include "sv/audio_io/AudioReader.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include <set>
#include <sstream>

namespace sv::library {
namespace fs = std::filesystem;
using platform::FileEvent;

std::int64_t fileModificationTicks (const fs::path& p)
{
    std::error_code ec;
    const auto t = fs::last_write_time (p, ec);
    return ec ? 0 : (std::int64_t) t.time_since_epoch().count();
}

namespace {

/** The library-relative path of `p` (UTF-8, '/' separators), or nothing if it is outside `root`. */
std::optional<std::string> relativeTo (const fs::path& root, const fs::path& p)
{
    const std::string r = pathToUtf8 (root.lexically_normal());
    std::string s = pathToUtf8 (p.lexically_normal());
    std::string base = r;
    while (base.size() > 1 && base.back() == '/') base.pop_back();
    if (s == base) return std::string();
    if (s.size() <= base.size() + 1 || s.compare (0, base.size(), base) != 0 || s[base.size()] != '/') return std::nullopt;
    return s.substr (base.size() + 1);
}

struct Located { std::size_t root; std::string rel; };

std::optional<Located> locate (const std::vector<fs::path>& roots, const fs::path& p)
{
    // Fast path: the event path starts with the root as stored.
    for (std::size_t i = 0; i < roots.size(); ++i)
        if (auto rel = relativeTo (roots[i], p)) return Located { i, *rel };
    // The same folder can be spelled differently (macOS firmlinks and /private, Windows short names
    // or drive-letter case): walk up from the event path to the first folder that is the same file
    // system object as a root, and take the components below it (as the scanner records them).
    std::vector<std::string> below;
    fs::path cur = p;
    for (int depth = 0; depth < 64 && ! cur.empty(); ++depth)
    {
        std::error_code ec;
        if (fs::is_directory (cur, ec))
            for (std::size_t i = 0; i < roots.size(); ++i)
            {
                std::error_code e2;
                if (fs::equivalent (cur, roots[i], e2) && ! e2)
                {
                    std::string rel;
                    for (auto it = below.rbegin(); it != below.rend(); ++it) rel += (rel.empty() ? "" : "/") + *it;
                    return Located { i, rel };
                }
            }
        if (! cur.has_parent_path() || cur.parent_path() == cur) break;
        below.push_back (pathToUtf8 (cur.filename()));
        cur = cur.parent_path();
    }
    return std::nullopt;
}

bool hiddenComponent (const std::string& rel)
{
    std::size_t start = 0;
    while (start <= rel.size())
    {
        const auto end = rel.find ('/', start);
        const auto part = rel.substr (start, end == std::string::npos ? std::string::npos : end - start);
        if (! part.empty() && part[0] == '.') return true;
        if (end == std::string::npos) break;
        start = end + 1;
    }
    return false;
}

bool audioExtension (const std::string& rel)
{
    const auto dot = rel.rfind ('.');
    const auto slash = rel.rfind ('/');
    if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) return false;
    return audio::isSupportedExtension (toLower (rel.substr (dot + 1)));
}

} // namespace

EventRelevance classifyEvent (const std::vector<fs::path>& roots, const FileEvent& e)
{
    if (e.flags & FileEvent::rescanRequired) return EventRelevance::rescanRequired;
    // Cheap checks on the name first, so noise never costs a file-system lookup.
    const fs::path path = utf8ToPath (e.pathUtf8);
    const std::string leaf = pathToUtf8 (path.filename());
    if (! leaf.empty() && leaf[0] == '.') return EventRelevance::ignored;
    if (! (e.flags & FileEvent::isDirectory) && ! audioExtension (leaf)) return EventRelevance::ignored;
    const auto where = locate (roots, path);
    if (! where) return EventRelevance::ignored;
    if (where->rel.empty()) return EventRelevance::ignored;                      // the root itself, attributes only
    if (hiddenComponent (where->rel)) return EventRelevance::ignored;            // .DS_Store, .Spotlight-V100, ._x.wav, ...
    const std::uint32_t structural = FileEvent::created | FileEvent::removed | FileEvent::renamed;
    if (e.flags & FileEvent::isDirectory)
        return (e.flags & structural) ? EventRelevance::folder : EventRelevance::ignored;
    if (! audioExtension (where->rel)) return EventRelevance::ignored;           // the scanner never reads it
    if (e.flags & (structural | FileEvent::contentModified | FileEvent::metadataModified)) return EventRelevance::audioFile;
    if (e.flags == 0 || e.flags == FileEvent::isFile) return EventRelevance::audioFile;   // no detail given: check it
    return EventRelevance::ignored;                                              // extended attributes or Finder info only
}

std::string ChangeSummary::text() const
{
    std::ostringstream o;
    auto add = [&] (std::int64_t n, const char* what)
    {
        if (n <= 0) return;
        if (o.tellp() > 0) o << ", ";
        o << n << " " << what;
    };
    add (added, added == 1 ? "audio file added" : "audio files added");
    add (modified, "modified");
    add (removed, "removed");
    add (folders, folders == 1 ? "folder added, removed or renamed" : "folders added, removed or renamed");
    add (rescanRequired, "full-folder rescans requested by the system");
    add (unchecked, "not checked individually");
    if (o.tellp() == 0) o << "no change found (" << unchanged << " notified files unchanged)";
    return o.str();
}

ChangeSummary verifyChanges (db::Database& db, const std::vector<FileEvent>& relevant, std::size_t limit)
{
    ChangeSummary s;
    const auto libs = listLibraries (db);
    std::vector<fs::path> roots;
    for (auto& l : libs) roots.push_back (l.root);
    std::set<std::pair<std::size_t, std::string>> files;
    for (const auto& e : relevant)
    {
        switch (classifyEvent (roots, e))
        {
            case EventRelevance::rescanRequired: ++s.rescanRequired; break;
            case EventRelevance::folder: ++s.folders; break;
            case EventRelevance::audioFile:
                if (auto where = locate (roots, utf8ToPath (e.pathUtf8))) files.insert ({ where->root, where->rel });
                break;
            case EventRelevance::ignored: break;
        }
    }
    auto st = db.prepare ("SELECT size_bytes, mtime_ns, status FROM sample_files WHERE library_id = ?1 AND rel_path = ?2");
    std::size_t checked = 0;
    for (const auto& [rootIndex, rel] : files)
    {
        if (checked++ >= limit) { ++s.unchecked; continue; }
        if (! libs[rootIndex].enabled) { ++s.unchanged; continue; }           // disabled libraries are not scanned
        const fs::path full = roots[rootIndex] / utf8ToPath (rel);
        std::error_code ec;
        const bool exists = fs::is_regular_file (full, ec);
        st.reset();
        st.bind (1, libs[rootIndex].id).bind (2, rel);
        if (! st.step())
        {
            if (exists) ++s.added; else ++s.unchanged;                            // created and deleted again
            continue;
        }
        const std::int64_t size = st.int64 (0), mtime = st.int64 (1);
        const std::string status = st.text (2);
        if (! exists) { if (status != "missing" && status != "trashed") ++s.removed; else ++s.unchanged; continue; }
        const std::int64_t nowSize = (std::int64_t) fs::file_size (full, ec);
        if (status == "missing" || nowSize != size || fileModificationTicks (full) != mtime) ++s.modified;
        else ++s.unchanged;
    }
    return s;
}

} // namespace sv::library
