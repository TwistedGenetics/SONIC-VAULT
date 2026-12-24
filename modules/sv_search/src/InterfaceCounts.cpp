#include "sv/search/InterfaceCounts.h"
#include "sv/search/Search.h"
#include "sv/library/NameParser.h"
#include "sv/db/Database.h"
#include "sv/core/Json.h"
#include <vector>

namespace sv::search {

InterfaceCounts countForInterface (db::Database& db, bool sidebar, bool review, const std::function<bool()>& stop)
{
    InterfaceCounts out;
    auto stopped = [&] { return stop && stop(); };
    if (! sidebar && ! review) return out;
    const auto vocab = library::Vocabulary::load (db);
    Engine engine (db, vocab);
    if (review)
    {
        // AppModel::updateReviewCount (SV-R28): exactly what the Review list shows.
        Query q;
        q.needsReview = true;
        out.review = engine.count (q);
        out.reviewCounted = true;
    }
    if (! sidebar || stopped()) return out;

    // AppModel::tree: All Samples, each organisation node, each library and each of its folders.
    InterfaceCounts s;
    s.all = db.scalarInt ("SELECT count(*) FROM sample_files s JOIN libraries l ON l.id = s.library_id WHERE l.enabled = 1 AND s.status <> 'trashed'");
    struct Node { std::int64_t id; std::string kind; };
    std::vector<Node> nodes;
    {
        auto st = db.prepare ("SELECT id, kind FROM collection_nodes WHERE trashed_at IS NULL ORDER BY sort_key, id");
        while (st.step()) nodes.push_back ({ st.int64 (0), st.text (1) });
    }
    auto items = db.prepare ("SELECT count(*) FROM collection_items WHERE node_id IN (WITH RECURSIVE sub(id) AS (SELECT ?1 UNION ALL "
                             "SELECT c.id FROM collection_nodes c JOIN sub ON c.parent_id = sub.id) SELECT id FROM sub)");
    auto words = db.prepare ("SELECT query_json FROM saved_queries WHERE node_id = ?1");
    for (const auto& n : nodes)
    {
        if (stopped()) return out;
        if (n.kind == "group") continue;
        if (n.kind == "smart_folder")
        {
            words.reset();
            words.bind (1, n.id);
            if (words.step())
                if (auto j = json::parse (words.text (0)))
                    s.smartFolders[n.id] = engine.count (parseQueryText (vocab, (*j)["text"].asString()).query);
            continue;
        }
        items.reset();
        items.bind (1, n.id);
        s.collections[n.id] = items.step() ? items.int64 (0) : 0;
    }
    std::vector<std::int64_t> libraryIds;
    {
        auto st = db.prepare ("SELECT id FROM libraries ORDER BY id");
        while (st.step()) libraryIds.push_back (st.int64 (0));
    }
    auto inLibrary = db.prepare ("SELECT count(*) FROM sample_files WHERE library_id = ?1 AND status <> 'trashed'");
    auto folded = db.prepare ("SELECT collapsed FROM folders WHERE library_id = ?1 AND rel_path = ''");
    auto folders = db.prepare ("SELECT f.id,"
                               " (SELECT count(*) FROM sample_files s JOIN folders x ON x.id = s.folder_id WHERE s.library_id = f.library_id"
                               "   AND (x.rel_path = f.rel_path OR substr(x.rel_path, 1, length(f.rel_path) + 1) = f.rel_path || '/'))"
                               " FROM folders f WHERE f.library_id = ?1 AND f.rel_path <> ''");
    for (const auto id : libraryIds)
    {
        if (stopped()) return out;
        inLibrary.reset();
        inLibrary.bind (1, id);
        s.libraries[id] = inLibrary.step() ? inLibrary.int64 (0) : 0;
        // As the Phase 1 sidebar: a folded library shows no folders, so they are not counted (a library of
        // thousands of folders takes seconds; Review 03, stream A). Expanding a library asks for a count.
        folded.reset();
        folded.bind (1, id);
        if (folded.step() && folded.int32 (0) == 1) continue;
        folders.reset();
        folders.bind (1, id);
        while (folders.step()) s.folders[folders.int64 (0)] = folders.int64 (1);
    }
    if (stopped()) return out;
    out.all = s.all;
    out.collections = std::move (s.collections);
    out.smartFolders = std::move (s.smartFolders);
    out.libraries = std::move (s.libraries);
    out.folders = std::move (s.folders);
    out.sidebarCounted = true;
    return out;
}

} // namespace sv::search
