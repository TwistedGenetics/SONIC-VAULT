#include "sv/virtual/CollectionStore.h"
#include "sv/virtual/Organiser.h"
#include "sv/search/Search.h"
#include "sv/search/SmartQuery.h"
#include "sv/db/Database.h"

namespace sv::virt {

namespace {
class DatabaseStore final : public CollectionStore
{
public:
    DatabaseStore (db::Database& d, const library::Vocabulary& v) : db (d), vocab (v), organiser (d) {}

    Result<std::vector<NodeId>> children (std::optional<NodeId> parent) const override { return organiser.children (parent); }
    Result<NodeInfo> info (NodeId id) const override { return organiser.node (id); }

    Result<std::vector<ItemRef>> items (NodeId id) const override
    {
        auto n = organiser.node (id);
        if (! n) return n.error();
        std::vector<ItemRef> out;
        if (n->kind == NodeKind::smartFolder)
        {
            auto q = organiser.smartQuery (id);
            if (! q) return q.error();
            try
            {
                auto compiled = search::compile (*q, db, vocab);
                if (! compiled.ok())
                {
                    std::string why;
                    for (auto& p : compiled.problems) why += (why.empty() ? "" : "; ") + p;
                    return fail (ErrorCode::notFound, "The smart folder “" + n->name + "” cannot be evaluated: " + why + ".");
                }
                search::Engine engine (db, vocab);
                for (auto sid : search::allResultIds (engine, compiled.query)) out.push_back ({ ItemRef::Kind::sample, sid });
            }
            catch (const db::Error& e) { return fail (ErrorCode::database, e.what()); }
            return out;
        }
        auto items = organiser.items (id);
        if (! items) return items.error();
        for (auto& i : *items) out.push_back (i.ref);
        return out;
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
