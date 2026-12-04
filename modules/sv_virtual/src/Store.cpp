#include "sv/virtual/CollectionStore.h"
#include "sv/virtual/Organiser.h"
#include "sv/search/Search.h"
#include "sv/search/SmartQuery.h"
#include "sv/db/Database.h"
#include <algorithm>

namespace sv::virt {

namespace {
class DatabaseStore final : public CollectionStore
{
public:
    DatabaseStore (db::Database& d, const library::Vocabulary& v) : db (d), vocab (v), organiser (d) {}
    // Both items() overloads are overridden; the using-declaration keeps that true if one ever is not.
    using CollectionStore::items;

    Result<std::vector<NodeId>> children (std::optional<NodeId> parent) const override { return organiser.children (parent); }
    Result<NodeInfo> info (NodeId id) const override { return organiser.node (id); }

    Result<std::vector<ItemRef>> items (NodeId id) const override { return page (id, 0, -1); }

    Result<std::int64_t> count (NodeId id) const override
    {
        auto n = organiser.node (id);
        if (! n) return n.error();
        try
        {
            if (n->kind == NodeKind::smartFolder)
            {
                auto compiled = compiledRules (*n);
                if (! compiled) return compiled.error();
                search::Engine engine (db, vocab);
                return search::resultCount (engine, *compiled);
            }
            auto st = db.prepare ("SELECT count(*) FROM collection_items WHERE node_id = ?1");
            st.bind (1, id.value);
            return st.step() ? st.int64 (0) : 0;
        }
        catch (const db::Error& e) { return fail (errc::database, e.what()); }
    }

    Result<std::vector<ItemRef>> items (NodeId id, std::int64_t offset, std::int64_t limit) const override
    {
        if (offset < 0 || limit < 0) return fail (errc::invalidArgument, "Paging needs a non-negative offset and limit.");
        return page (id, offset, limit);
    }

private:
    Result<search::CompiledSmartQuery> compiledRules (const NodeInfo& n) const
    {
        auto q = organiser.smartQuery (n.id);
        if (! q) return q.error();
        auto compiled = search::compile (*q, db, vocab);
        if (! compiled.ok())
        {
            std::string why;
            for (auto& p : compiled.problems) why += (why.empty() ? "" : "; ") + p;
            return fail (errc::notFound, "The smart folder \u201c" + n.name + "\u201d cannot be evaluated: " + why + ".");
        }
        return compiled;
    }

    // limit < 0: everything from offset.
    Result<std::vector<ItemRef>> page (NodeId id, std::int64_t offset, std::int64_t limit) const
    {
        auto n = organiser.node (id);
        if (! n) return n.error();
        std::vector<ItemRef> out;
        try
        {
            if (n->kind == NodeKind::smartFolder)
            {
                auto compiled = compiledRules (*n);
                if (! compiled) return compiled.error();
                search::Engine engine (db, vocab);
                if (compiled->match == search::SmartQuery::Match::any && ! compiled->anyOf.empty())
                {
                    // Any of the rules: the union is built, then paged.
                    const auto ids = search::resultIds (engine, *compiled);
                    const auto total = (std::int64_t) ids.size();
                    const auto end = limit < 0 ? total : std::min (total, offset + limit);
                    for (auto i = offset; i < end; ++i) out.push_back ({ ItemRef::Kind::sample, ids[(std::size_t) i] });
                    return out;
                }
                auto q = compiled->query;
                const auto total = engine.count (q);
                if (offset >= total || limit == 0) return out;
                q.offset = (int) std::min<std::int64_t> (offset, 1 << 30);
                q.limit = (int) std::min<std::int64_t> (limit < 0 ? total - offset : std::min (limit, total - offset), 1 << 30);
                q.expectedMatches = total;
                for (auto& r : engine.run (q)) out.push_back ({ ItemRef::Kind::sample, r.id });
                return out;
            }
            auto st = db.prepare ("SELECT item_kind, sample_id, virtual_id FROM collection_items WHERE node_id = ?1 ORDER BY sort_key, id LIMIT ?2 OFFSET ?3");
            st.bind (1, id.value).bind (2, limit < 0 ? (std::int64_t) -1 : limit).bind (3, offset);
            while (st.step())
                out.push_back (st.text (0) == "virtual" ? ItemRef { ItemRef::Kind::virtualSample, st.int64 (2) } : ItemRef { ItemRef::Kind::sample, st.int64 (1) });
            return out;
        }
        catch (const db::Error& e) { return fail (errc::database, e.what()); }
    }

private:
    db::Database& db;
    const library::Vocabulary& vocab;
    Organiser organiser;
};
} // namespace

std::unique_ptr<CollectionStore> makeDatabaseStore (db::Database& db, const library::Vocabulary& vocabulary)
{
    return std::make_unique<DatabaseStore> (db, vocabulary);
}

} // namespace sv::virt
