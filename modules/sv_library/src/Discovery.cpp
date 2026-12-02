// Library discovery (SV-R42). See Discovery.h.
#include "sv/library/Discovery.h"
#include "sv/audio_io/AudioReader.h"
#include "sv/platform/Platform.h"
#include "sv/core/Json.h"
#include "sv/core/Util.h"
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <system_error>
#include <fstream>
#include <optional>
#include <set>

namespace sv::library {
namespace fs = std::filesystem;

namespace {

/** Formats SONIC-VAULT does not decode but that are audio or sampler data: reported as such, so a
    folder of them is not a mystery (REX loops, Sound Designer II, sampler programs). */
bool unsupportedAudio (const std::string& e)
{
    static const std::set<std::string> s { "rx2", "rex", "rcy", "sd2", "wma", "ape", "wv", "opus", "mp2", "ra", "rm", "au", "snd", "voc", "sds",
                                           "sf2", "sfz", "nki", "nkm", "exs", "akp", "akm", "pgm", "xpm" };
    return s.count (e) > 0;
}

/** Extensions that are certainly not audio: not opened at all. */
bool certainlyNotAudio (const std::string& e)
{
    static const std::set<std::string> s {
        "asd", "als", "alp", "adg", "adv", "agr", "amxd", "ableton", "flp", "logicx", "cpr", "ptx", "rpp", "bwproject", "song", "xrns",
        "txt", "rtf", "pdf", "doc", "docx", "md", "nfo", "html", "htm", "url", "webloc", "csv", "xls", "xlsx", "pages", "numbers",
        "jpg", "jpeg", "png", "gif", "bmp", "tif", "tiff", "heic", "svg", "ico", "webp", "psd",
        "zip", "rar", "7z", "gz", "tar", "bz2", "xz", "dmg", "iso", "pkg", "exe", "dll", "app", "msi",
        "plist", "ini", "cfg", "xml", "json", "db", "sqlite", "log", "cue", "m3u", "m3u8", "pls", "nfo", "sfv", "md5", "torrent",
        "mov", "avi", "mkv", "wmv", "mpg", "mpeg", "m4v", "vst", "vst3", "component", "dylib", "so", "ds_store", "lnk", "mid", "midi" };
    return s.count (e) > 0;
}

/** The decodable container the first bytes show, from unambiguous signatures only (a file with no
    audio extension must prove it is audio; an MPEG frame sync alone is not proof). */
std::string strongContainer (const fs::path& p, std::string& openError)
{
    errno = 0;
    std::ifstream in (p, std::ios::binary);
    if (! in.is_open())
    {
        // Could not be opened to look (too many open files, no permission, an I/O error): that is
        // said, never taken as "not audio".
        const int e = errno;
        openError = e != 0 ? std::generic_category().message (e) : std::string ("could not be opened");
        return {};
    }
    std::uint8_t h[64] {};
    in.read (reinterpret_cast<char*> (h), sizeof h);
    const auto n = (std::size_t) std::max<std::streamsize> (0, in.gcount());
    const std::string c = audio::sniffContainer (h, n);
    if (c == "wav" || c == "rf64" || c == "w64" || c == "aiff" || c == "flac" || c == "ogg" || c == "caf" || c == "m4a") return c;
    if (c == "mp3" && n >= 3 && std::memcmp (h, "ID3", 3) == 0) return c;
    return {};
}

std::string lowerExtension (const fs::path& p)
{
    std::string e = toLower (pathToUtf8 (p.extension()));
    return e.empty() ? e : e.substr (1);
}

struct Walker
{
    const fs::path& root;
    const DiscoveryOptions& opts;
    const std::function<void (DiscoveredFile&&)>& onFile;
    DiscoveryReport& r;
    std::string rootCanonical;
    std::set<std::string> visited;              // canonical paths of directories walked
    std::set<std::string> fileAliasTargets;     // canonical paths of files taken through Finder aliases
    /** A folder reached through a link or alias, walked after the folder it is in. */
    struct LinkedDir { fs::path target; std::string rel, how; std::vector<std::uint8_t> bookmark; };
    /** A Finder alias to a file, taken when every folder has been read (SV-R44: never a second way
        to a file the walk finds elsewhere, whatever the order folders are listed in). */
    struct FileAlias { fs::path target; std::string rel; std::vector<std::uint8_t> bookmark; };
    std::vector<FileAlias> fileAliases;

    void link (const std::string& rel, const char* kind, const char* targetKind, const fs::path& target,
               std::vector<std::uint8_t> bookmark, bool followed, const std::string& detail = {})
    {
        DiscoveryReport::Link l;
        l.rel = rel; l.kind = kind; l.targetKind = targetKind; l.target = target; l.bookmark = std::move (bookmark);
        l.followed = followed; l.detail = detail;
        r.links.push_back (std::move (l));
    }

    void exclude (const std::string& reason, const std::string& rel, const std::string& detail = {})
    {
        ++r.excluded[reason];
        // What exists but could not be checked keeps its files from being called missing.
        if (reason == "unreadable_entry" || reason == "broken_link" || reason == "alias_unresolved"
            || reason == "cloud_placeholder_unknown_type" || reason == "too_deep")
            r.uncheckedPaths.push_back (rel);
        int n = 0;
        for (auto& e : r.examples) n += e.reason == reason;
        if (n < 10) r.examples.push_back ({ reason, rel, detail });
    }
    void unreadable (const std::string& rel, const std::error_code& ec, const std::string& message = {})
    {
        ++r.directoriesUnreadable;
        r.unreadablePrefixes.push_back (rel);
        if (r.accessErrors.size() < 1000)
            r.accessErrors.push_back ({ rel.empty() ? std::string (".") : rel, ec ? std::to_string (ec.value()) : std::string ("test"),
                                        message.empty() ? ec.message() : message });
    }
    static std::string canonical (const fs::path& p)
    {
        std::error_code ec;
        const auto c = fs::canonical (p, ec);
        return ec ? std::string() : pathToUtf8 (c);
    }
    bool insideRoot (const std::string& canon) const
    {
        return ! rootCanonical.empty() && (canon == rootCanonical || startsWith (canon, rootCanonical + "/"));
    }

    void file (const fs::path& path, const fs::path& readPath, const std::string& rel, const std::string& via)
    {
        ++r.files;
        const std::string ext = lowerExtension (path);
        std::error_code ec;
        const auto size = (std::int64_t) fs::file_size (readPath, ec);
        if (ec) { exclude ("unreadable_entry", rel, ec.message()); return; }
        DiscoveredFile f;
        f.path = readPath; f.rel = rel; f.extension = ext; f.size = size; f.via = via;
        f.mtime = (std::int64_t) fs::last_write_time (readPath, ec).time_since_epoch().count();
        if (audio::isSupportedExtension (ext))
        {
            f.decodeAs = ext;
            ++r.audioCandidates;
            onFile (std::move (f));
            return;
        }
        if (unsupportedAudio (ext)) { ++r.excludedExtensions[ext]; exclude ("unsupported_audio_format", rel, "." + ext); return; }
        if (certainlyNotAudio (ext)) { ++r.excludedExtensions[ext]; exclude ("not_audio_extension", rel, "." + ext); return; }
        // No extension, or one that says nothing: decide by content (classic Mac AIFF and WAV files
        // carry no extension; renamed files keep their content).
        if (size == 0) { exclude ("empty_file", rel); return; }
        if (audio::isCloudPlaceholder (readPath)) { exclude ("cloud_placeholder_unknown_type", rel, "online-only; not downloaded to check its content"); return; }
        std::string openError;
        const std::string c = strongContainer (readPath, openError);
        if (! openError.empty()) { exclude ("unreadable_entry", rel, "could not be opened to check its content: " + openError); return; }
        if (c.empty())
        {
            ++r.excludedExtensions[ext.empty() ? std::string ("(no extension)") : ext];
            exclude ("not_audio_content", rel, ext.empty() ? std::string ("no extension") : "." + ext);
            return;
        }
        f.decodeAs = c;
        f.recognisedByContent = true;
        ++r.recognisedByContent;
        ++r.audioCandidates;
        onFile (std::move (f));
    }

    void walk (const fs::path& dir, const std::string& relDir, int depth, const std::string& via)
    {
        if (opts.cancelled && opts.cancelled()) { r.cancelled = true; return; }
        if (depth > 128) { exclude ("too_deep", relDir); return; }
        ++r.directoriesVisited;
        if (opts.directoryErrorForTests)
            if (auto e = opts.directoryErrorForTests (relDir); ! e.empty()) { unreadable (relDir, {}, e); if (relDir.empty()) r.rootReadable = false; return; }
        std::error_code ec;
        fs::directory_iterator it (dir, ec), end;
        if (ec) { unreadable (relDir, ec); if (relDir.empty() && depth == 0) r.rootReadable = false; return; }
        std::vector<std::pair<fs::path, std::string>> subdirs;   // walked after this directory's files
        std::vector<LinkedDir> linkedDirs;
        while (it != end)
        {
            if (opts.cancelled && opts.cancelled()) { r.cancelled = true; return; }
            const fs::directory_entry entry = *it;
            ++r.entriesSeen;
            const std::string leaf = pathToUtf8 (entry.path().filename());
            const std::string rel = relDir.empty() ? leaf : relDir + "/" + leaf;
            std::error_code e1;
            const auto ls = entry.symlink_status (e1);
            if (e1) exclude ("unreadable_entry", rel, e1.message());
            else if (! leaf.empty() && leaf[0] == '.') exclude ("hidden", rel, fs::is_directory (ls) ? "folder" : "file");
            else if (fs::is_symlink (ls))
            {
                std::error_code e2;
                const auto ts = fs::status (entry.path(), e2);
                if (e2 || ! fs::exists (ts))
                {
                    const std::string why = e2 ? e2.message() : std::string ("target missing");
                    exclude ("broken_link", rel, why);
                    link (rel, "folder_link", "folder", {}, {}, false, why);   // updates its record, if it had one
                }
                else if (fs::is_directory (ts))
                {
                    if (opts.followDirectoryLinks) linkedDirs.push_back ({ entry.path(), rel, "folder link", {} });
                    else exclude ("link_not_followed", rel);
                }
                else if (fs::is_regular_file (ts)) file (entry.path(), entry.path(), rel, "file link");
                else exclude ("special_file", rel);
            }
            else if (fs::is_directory (ls)) subdirs.emplace_back (entry.path(), rel);
            else if (fs::is_regular_file (ls))
            {
                const std::string ext = lowerExtension (entry.path());
                if (opts.resolveAliases && ! audio::isSupportedExtension (ext) && platform::isFinderAlias (entry.path()))
                {
                    // SV-R44: the alias's bookmark data is kept with the library, so its target can be
                    // found again when it is moved or renamed, or its drive comes back.
                    std::string why;
                    auto bookmark = platform::finderAliasBookmark (entry.path(), &why);
                    std::optional<fs::path> target;
                    if (bookmark) target = platform::resolveBookmark (*bookmark, &why);
                    std::error_code e3;
                    if (! target)
                    {
                        exclude ("alias_unresolved", rel, why);
                        link (rel, "finder_alias", "folder", {}, bookmark ? *bookmark : std::vector<std::uint8_t>(), false, why);
                    }
                    else if (fs::is_directory (*target, e3)) linkedDirs.push_back ({ *target, rel, "Finder alias", std::move (*bookmark) });
                    else if (fs::is_regular_file (*target, e3)) fileAliases.push_back ({ *target, rel, std::move (*bookmark) });
                    else
                    {
                        exclude ("alias_unresolved", rel, "target is neither a folder nor a file");
                        link (rel, "finder_alias", "folder", {}, std::move (*bookmark), false, "the alias's target is not there");
                    }
                }
                else file (entry.path(), entry.path(), rel, via);
            }
            else exclude ("special_file", rel);
            std::error_code e4;
            it.increment (e4);
            if (e4)
            {
                // The directory could not be read to its end: what was read is kept; the rest is
                // reported, and nothing under it is treated as gone.
                unreadable (relDir, e4, "stopped part-way: " + e4.message());
                break;
            }
        }
        for (auto& [p, rel] : subdirs)
        {
            const auto canon = canonical (p);
            if (! canon.empty() && ! visited.insert (canon).second) { exclude ("link_loop", rel, "already walked"); continue; }
            walk (p, rel, depth + 1, via);
            if (r.cancelled) return;
        }
        for (auto& d : linkedDirs)
        {
            const bool alias = d.how == "Finder alias";
            const auto canon = canonical (d.target);
            if (canon.empty())
            {
                exclude ("broken_link", d.rel, "target not reachable");
                link (d.rel, alias ? "finder_alias" : "folder_link", "folder", {}, std::move (d.bookmark), false, "target not reachable");
                continue;
            }
            if (insideRoot (canon)) { exclude ("link_inside_library", d.rel, "points into this library; its files are found at their own place"); continue; }
            if (! visited.insert (canon).second) { exclude ("link_loop", d.rel, "already walked"); continue; }
            if (alias) ++r.aliasesFollowed; else ++r.linksFollowed;
            link (d.rel, alias ? "finder_alias" : "folder_link", "folder", utf8ToPath (canon), std::move (d.bookmark), true);
            walk (d.target, d.rel, depth + 1, d.how);
            if (r.cancelled) return;
        }
    }

    /** Finder aliases to files, after every folder has been read (SV-R44). */
    void takeFileAliases()
    {
        for (auto& a : fileAliases)
        {
            if (opts.cancelled && opts.cancelled()) { r.cancelled = true; return; }
            const auto canon = canonical (a.target);
            if (canon.empty())
            {
                exclude ("alias_unresolved", a.rel, "target not reachable");
                link (a.rel, "finder_alias", "file", {}, std::move (a.bookmark), false, "target not reachable");
                continue;
            }
            if (insideRoot (canon)) { exclude ("link_inside_library", a.rel, "points into this library; the file is found at its own place"); continue; }
            if (visited.count (pathToUtf8 (utf8ToPath (canon).parent_path())))
            { exclude ("link_loop", a.rel, "its target is in a folder this walk already read"); continue; }
            if (! fileAliasTargets.insert (canon).second) { exclude ("link_loop", a.rel, "already reached through another alias"); continue; }
            const auto before = r.audioCandidates;
            file (a.target, a.target, a.rel, "Finder alias");
            if (r.audioCandidates > before)
            {
                ++r.aliasesFollowed;
                link (a.rel, "finder_alias", "file", utf8ToPath (canon), std::move (a.bookmark), true);
            }
        }
    }
};

} // namespace

bool DiscoveryReport::underUnreadable (const std::string& rel) const
{
    if (! rootReadable || cancelled) return true;
    for (const auto* list : { &unreadablePrefixes, &uncheckedPaths })
        for (const auto& p : *list)
            if (p.empty() || rel == p || startsWith (rel, p + "/")) return true;
    return false;
}

std::string exclusionReasonText (const std::string& reason)
{
    if (reason == "hidden") return "hidden (name starts with a dot)";
    if (reason == "not_audio_extension") return "not an audio file (by extension)";
    if (reason == "unsupported_audio_format") return "audio or sampler format this build does not read";
    if (reason == "not_audio_content") return "no audio extension and the content is not audio";
    if (reason == "empty_file") return "empty file";
    if (reason == "cloud_placeholder_unknown_type") return "online-only file with no audio extension (not downloaded)";
    if (reason == "broken_link") return "link whose target is missing";
    if (reason == "link_loop") return "folder already walked (link loop)";
    if (reason == "link_inside_library") return "link to a folder already in this library";
    if (reason == "link_not_followed") return "folder link not followed";
    if (reason == "alias_unresolved") return "Finder alias that could not be resolved";
    if (reason == "special_file") return "not a file or folder (device, pipe, socket)";
    if (reason == "unreadable_entry") return "could not be examined";
    if (reason == "too_deep") return "more than 128 folders deep";
    return reason;
}

std::string DiscoveryReport::toJson() const
{
    json::Value o = json::Value::object();
    o.set ("version", version);
    o.set ("complete", complete());
    o.set ("root_readable", rootReadable);
    o.set ("cancelled", cancelled);
    o.set ("directories_visited", directoriesVisited);
    o.set ("directories_unreadable", directoriesUnreadable);
    o.set ("entries_seen", entriesSeen);
    o.set ("files", files);
    o.set ("audio_candidates", audioCandidates);
    o.set ("recognised_by_content", recognisedByContent);
    o.set ("folder_links_followed", linksFollowed);
    o.set ("finder_aliases_followed", aliasesFollowed);
    json::Value ex = json::Value::object();
    for (auto& [k, v] : excluded) ex.set (k, v);
    o.set ("excluded", ex);
    std::vector<std::pair<std::string, std::int64_t>> exts (excludedExtensions.begin(), excludedExtensions.end());
    std::sort (exts.begin(), exts.end(), [] (auto& a, auto& b) { return a.second > b.second; });
    json::Value e2 = json::Value::object();
    for (std::size_t i = 0; i < exts.size() && i < 20; ++i) e2.set (exts[i].first, exts[i].second);
    o.set ("excluded_extensions", e2);
    json::Value exa = json::Value::array();
    for (auto& e : examples) { json::Value v = json::Value::object(); v.set ("reason", e.reason); v.set ("path", e.rel); v.set ("detail", e.detail); exa.push (v); }
    o.set ("examples", exa);
    json::Value ae = json::Value::array();
    for (auto& e : accessErrors) { json::Value v = json::Value::object(); v.set ("folder", e.rel); v.set ("code", e.code); v.set ("message", e.message); ae.push (v); }
    o.set ("access_errors", ae);
    return json::write (o);
}

void discover (const fs::path& root, const DiscoveryOptions& options, const std::function<void (DiscoveredFile&&)>& onFile, DiscoveryReport& report)
{
    Walker w { root, options, onFile, report, Walker::canonical (root), {}, {}, {} };
    if (! w.rootCanonical.empty()) w.visited.insert (w.rootCanonical);
    w.walk (root, std::string(), 0, std::string());
    if (! report.cancelled) w.takeFileAliases();
}

} // namespace sv::library
