#include "sv/library/AddFolders.h"

#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include "sv/library/Library.h"
#include "sv/platform/Platform.h"

#include <algorithm>
#include <iterator>
#include <numeric>
#include <optional>

namespace sv::library {
namespace fs = std::filesystem;

namespace {

std::string quoted (const std::string& s) { return "\xE2\x80\x9C" + s + "\xE2\x80\x9D"; }
std::string leafOf (const fs::path& p) { return p.has_filename() ? pathToUtf8 (p.filename()) : pathToUtf8 (p); }

bool pathInside (const fs::path& folder, const fs::path& other)
{
    const auto end = std::mismatch (other.begin(), other.end(), folder.begin(), folder.end());
    return end.first == other.end() && end.second != folder.end();
}
/** Whether `other` is one of the folders above `folder`, by identity on the disk. */
bool heldBy (fs::path folder, const fs::path& other)
{
    std::error_code ec;
    while (folder.has_parent_path() && folder.parent_path() != folder)
    {
        folder = folder.parent_path();
        if (fs::equivalent (folder, other, ec) && ! ec) return true;
    }
    return false;
}

/** The given path without a separator at its end, absolute. */
fs::path tidy (const fs::path& p)
{
    std::error_code ec;
    auto a = fs::absolute (p, ec).lexically_normal();
    return ! a.has_filename() && a.has_relative_path() ? a.parent_path() : a;
}

/** The folder a given path leads to, or why there is none. */
std::optional<fs::path> resolve (const fs::path& given, std::string& why)
{
    std::error_code ec;
    if (! fs::exists (fs::symlink_status (given, ec)))
    {
        why = ec && ec != std::errc::no_such_file_or_directory && ec != std::errc::not_a_directory
                  ? "It cannot be read: " + ec.message() + "."
                  : std::string ("It is not there: it was moved or renamed, or its drive is not connected.");
        return std::nullopt;
    }
    fs::path at = given;
    const auto status = fs::status (given, ec);
    if (ec || ! fs::exists (status))
    {
        why = ec && ec != std::errc::no_such_file_or_directory ? "It cannot be read: " + ec.message() + "." : std::string ("The folder it links to is not there.");
        return std::nullopt;
    }
    if (fs::is_regular_file (status))
    {
        if (! platform::isFinderAlias (given)) { why = "It is a file, not a folder."; return std::nullopt; }
        std::string aliasError;
        const auto target = platform::resolveFinderAlias (given, &aliasError);
        if (! target) { why = "The folder this alias points to was not found" + (aliasError.empty() ? std::string (".") : ": " + aliasError + "."); return std::nullopt; }
        if (! fs::is_directory (*target, ec)) { why = "It is an alias to a file, not to a folder."; return std::nullopt; }
        at = *target;
    }
    else if (! fs::is_directory (status)) { why = "It is not a folder."; return std::nullopt; }
    const auto canon = fs::canonical (at, ec);
    if (ec) { why = "It cannot be read: " + ec.message() + "."; return std::nullopt; }
    fs::directory_iterator readable (canon, ec);
    if (ec) { why = "It cannot be read: " + ec.message() + "."; return std::nullopt; }
    return canon;
}

struct Link { std::int64_t libraryId; std::string library, item; fs::path target; };

std::vector<Link> followedFolders (db::Database& db)
{
    std::vector<Link> v;
    auto st = db.prepare ("SELECT l.id, l.name, k.item_rel, k.target_path FROM library_links k JOIN libraries l ON l.id = k.library_id"
                          " WHERE k.target_kind = 'folder' AND k.state <> 'broken' ORDER BY k.id");
    while (st.step()) v.push_back ({ st.int64 (0), st.text (1), st.text (2), utf8ToPath (st.text (3)) });
    return v;
}

/** The checks, and for each folder inside another of the same call the index of that one (else none). */
std::vector<FolderResult> check (db::Database& db, const std::vector<fs::path>& folders, std::vector<std::optional<std::size_t>>& outer)
{
    std::vector<FolderResult> out (folders.size());
    outer.assign (folders.size(), std::nullopt);
    const auto libraries = listLibraries (db, false);
    const auto links = followedFolders (db);
    auto set = [] (FolderResult& r, FolderOutcome o, std::int64_t id, const std::string& name, std::string reason)
    { r.outcome = o; r.libraryId = id; r.library = name; r.reason = std::move (reason); };

    for (std::size_t i = 0; i < folders.size(); ++i)
    {
        auto& r = out[i];
        r.given = folders[i];
        std::string why;
        if (folders[i].empty()) { r.reason = "No folder was given."; continue; }
        if (const auto found = resolve (tidy (folders[i]), why)) { r.folder = *found; continue; }
        r.reason = why;
        // A registered library whose drive is away is still a registered library.
        std::error_code ec;
        const auto path = tidy (folders[i]);
        if (! fs::exists (fs::symlink_status (path, ec)))
            for (const auto& l : libraries)
                if (l.root == path || l.root == fs::weakly_canonical (path, ec))
                    set (r, FolderOutcome::alreadyThere, l.id, l.name, "It is the library " + quoted (l.name) + " already; its folder is not available now.");
    }

    // The outer folders first, so that a folder given with one that holds it is found through that one, in any order.
    std::vector<std::size_t> order (folders.size());
    std::iota (order.begin(), order.end(), std::size_t { 0 });
    auto depth = [&] (std::size_t i) { return std::distance (out[i].folder.begin(), out[i].folder.end()); };
    std::stable_sort (order.begin(), order.end(), [&] (std::size_t a, std::size_t b) { return depth (a) < depth (b); });

    std::vector<std::size_t> accepted;
    for (const auto i : order)
    {
        auto& r = out[i];
        if (r.folder.empty()) continue;
        r.outcome = FolderOutcome::added;
        std::vector<const LibraryRow*> held;
        for (const auto& l : libraries)
        {
            const auto place = folderPlace (r.folder, l.root);
            if (place == FolderPlace::same) set (r, FolderOutcome::alreadyThere, l.id, l.name, "It is the library " + quoted (l.name) + " already.");
            else if (place == FolderPlace::inside) set (r, FolderOutcome::insideLibrary, l.id, l.name, "It is inside the library " + quoted (l.name) + ", which finds its files.");
            else if (place == FolderPlace::contains) held.push_back (&l);
            if (r.outcome != FolderOutcome::added) break;
        }
        if (r.outcome != FolderOutcome::added) continue;
        if (! held.empty())
        {
            std::string names;
            for (std::size_t k = 0; k < held.size(); ++k) names += (k == 0 ? "" : k + 1 == held.size() ? " and " : ", ") + quoted (held[k]->name);
            set (r, FolderOutcome::containsLibrary, held.front()->id, held.front()->name,
                 "It contains the " + std::string (held.size() == 1 ? "library " : "libraries ") + names + ". Adding it would index the same files twice.");
            continue;
        }
        for (const auto& k : links)
        {
            const auto place = folderPlace (r.folder, k.target);
            if (place == FolderPlace::apart) continue;
            const bool holds = place == FolderPlace::contains;
            set (r, holds ? FolderOutcome::containsLibrary : FolderOutcome::insideLibrary, k.libraryId, k.library,
                 holds ? "It contains a folder that the library " + quoted (k.library) + " already finds through its link " + quoted (k.item) + ". Adding it would index the same files twice."
                       : "The library " + quoted (k.library) + " already finds its files through its link " + quoted (k.item) + ".");
            break;
        }
        if (r.outcome != FolderOutcome::added) continue;
        for (const auto a : accepted)
        {
            const auto place = folderPlace (r.folder, out[a].folder);
            if (place != FolderPlace::same && place != FolderPlace::inside) continue;
            outer[i] = a;
            const auto name = leafOf (out[a].folder);
            if (place == FolderPlace::same) set (r, FolderOutcome::alreadyThere, 0, name, "It was given twice; it is added once.");
            else set (r, FolderOutcome::insideLibrary, 0, name, "It is inside " + quoted (name) + ", which is added with it and finds its files.");
            break;
        }
        if (r.outcome == FolderOutcome::added) { r.library = leafOf (r.folder); accepted.push_back (i); }
    }
    return out;
}

} // namespace

const char* folderOutcomeCode (FolderOutcome o)
{
    switch (o)
    {
        case FolderOutcome::added:           return "added";
        case FolderOutcome::alreadyThere:    return "already_there";
        case FolderOutcome::insideLibrary:   return "inside_library";
        case FolderOutcome::containsLibrary: return "contains_library";
        case FolderOutcome::refused:         return "refused";
    }
    return "?";
}

FolderPlace folderPlace (const fs::path& folder, const fs::path& other)
{
    if (folder == other) return FolderPlace::same;
    if (pathInside (folder, other)) return FolderPlace::inside;
    if (pathInside (other, folder)) return FolderPlace::contains;
    std::error_code ec;
    if (fs::equivalent (folder, other, ec) && ! ec) return FolderPlace::same;
    if (heldBy (folder, other)) return FolderPlace::inside;
    if (heldBy (other, folder)) return FolderPlace::contains;
    return FolderPlace::apart;
}

std::vector<FolderResult> checkFolders (db::Database& db, const std::vector<fs::path>& folders)
{
    std::vector<std::optional<std::size_t>> outer;
    return check (db, folders, outer);
}

std::vector<FolderResult> addFolders (db::Database& db, const std::vector<fs::path>& folders, const std::string& purpose, bool c4IsMiddleC)
{
    if (purpose != "samples" && purpose != "reference" && purpose != "mixed") throw db::Error ("unknown library purpose: " + purpose);
    std::vector<std::optional<std::size_t>> outer;
    auto out = check (db, folders, outer);
    for (auto& r : out)
    {
        if (r.outcome != FolderOutcome::added) continue;
        try
        {
            r.libraryId = registerLibrary (db, r.folder);
            if (purpose != "samples") setLibraryPurpose (db, r.libraryId, purpose, c4IsMiddleC);
            for (const auto& l : listLibraries (db, false)) if (l.id == r.libraryId) r.library = l.name;
        }
        catch (const std::exception& e)
        {
            if (r.libraryId != 0) { r.reason = std::string ("It was added, but its purpose could not be set: ") + e.what(); continue; }
            r.outcome = FolderOutcome::refused;
            r.library.clear();
            r.reason = e.what();
        }
    }
    for (std::size_t i = 0; i < out.size(); ++i)
    {
        if (! outer[i]) continue;
        const auto& o = out[*outer[i]];
        if (o.outcome == FolderOutcome::added) { out[i].libraryId = o.libraryId; out[i].library = o.library; continue; }
        out[i].outcome = FolderOutcome::refused;
        out[i].library.clear();
        out[i].reason = "The folder given with it that holds it could not be added: " + o.reason;
    }
    return out;
}

} // namespace sv::library
