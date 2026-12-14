#include "sv/export/CacheMirror.h"

#include "sv/contracts/PcmAccess.h"
#include "sv/core/Hash.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"

#include <map>
#include <optional>
#include <set>
#include <utility>

namespace sv::exp {

namespace {

namespace fs = std::filesystem;

std::vector<unsigned char> hexBytes (const std::string& hex)
{
    auto nibble = [] (char c) { return (unsigned char) (c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c - 'A' + 10); };
    std::vector<unsigned char> out (hex.size() / 2);
    for (std::size_t i = 0; i < out.size(); ++i) out[i] = (unsigned char) ((nibble (hex[2 * i]) << 4) | nibble (hex[2 * i + 1]));
    return out;
}

bool isLowerHex (const std::string& s, std::size_t length)
{
    if (s.size() != length) return false;
    for (char c : s) if (! ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    return true;
}

const char* pinKindName (contracts::PinOwner::Kind k) { return k == contracts::PinOwner::Kind::packProject ? "pack_project" : "export_job"; }

/** The original or virtual sample a key belongs to, from the key alone: a conversion of an original by its
 *  PCM hash; a render by its recipe hash and its source's PCM hash. Lowest id when several match. */
std::optional<ItemRef> attribute (db::Database& db, const contracts::RenderKey& key)
{
    const std::string pcmHex (contracts::hashHexOf (key.sourcePcmHash));
    if (! isLowerHex (pcmHex, 32)) return std::nullopt;
    const auto pcm = hexBytes (pcmHex);
    if (key.recipeHash == contracts::conversionOnlyRecipeHash)
    {
        auto st = db.prepare ("SELECT id FROM sample_files WHERE audio_hash = ?1 ORDER BY id LIMIT 1");
        st.bindBlob (1, pcm.data(), pcm.size());
        if (st.step()) return ItemRef { ItemRef::Kind::sample, st.int64 (0) };
        return std::nullopt;
    }
    if (! isLowerHex (key.recipeHash, 64)) return std::nullopt;
    const auto recipe = hexBytes (key.recipeHash);
    auto st = db.prepare ("SELECT v.id FROM virtual_samples v JOIN recipes r ON r.id = v.recipe_id JOIN sample_files s ON s.id = v.source_sample_id"
                          " WHERE r.hash = ?1 AND s.audio_hash = ?2 ORDER BY v.id LIMIT 1");
    st.bindBlob (1, recipe.data(), recipe.size());
    st.bindBlob (2, pcm.data(), pcm.size());
    if (st.step()) return ItemRef { ItemRef::Kind::virtualSample, st.int64 (0) };
    return std::nullopt;
}

/** One index entry as it will be written; everything that needs the file system is worked out here,
 *  before the transaction. */
struct Row
{
    IndexedEntry e;
    bool kept = false;
    std::string keyHex, rel;
    std::set<std::pair<std::string, std::string>> pins;   // (owner_kind, owner_ref)
};

std::string relativeTo (const fs::path& file, const fs::path& root)
{
    std::error_code ec1, ec2;
    const auto f = fs::weakly_canonical (file, ec1);
    const auto r = fs::weakly_canonical (root, ec2);
    return relativeUtf8 (ec1 ? file : f, ec2 ? root : r);   // the store keeps its files under its resolved folders
}

} // namespace

Result<CacheMirrorReport> mirrorRenderCache (const RenderCache& store, db::Database& db, const std::string& now)
{
    const auto& cfg = store.config();
    std::vector<Row> rows;
    for (auto& ie : store.indexed())
    {
        Row r;
        r.kept = ie.entry.area == contracts::CacheArea::kept;
        r.keyHex = r.kept ? sha256Hex ("sv-render-cache/kept\n" + ie.entry.id) : ie.entry.id;
        r.rel = relativeTo (ie.entry.file, r.kept ? cfg.keptRoot : cfg.cacheRoot);
        for (const auto& p : ie.entry.pins) r.pins.insert ({ pinKindName (p.kind), p.ref });
        r.e = std::move (ie);
        rows.push_back (std::move (r));
    }

    CacheMirrorReport rep;
    try
    {
        db::Transaction tx (db);
        rep.pinsTable = db.scalarInt ("SELECT count(*) FROM sqlite_master WHERE type = 'table' AND name = 'cache_pins'") > 0;
        std::set<std::string> mirrored;
        for (const auto& r : rows)
        {
            const auto& e = r.e.entry;
            auto subject = r.e.subject ? r.e.subject : attribute (db, e.key);
            if (! subject) { rep.unattributed.push_back (e.id); continue; }
            if (! isLowerHex (r.keyHex, 64)) { rep.unattributed.push_back (e.id); continue; }
            const auto keyBytes = hexBytes (r.keyHex);
            const char* ownerKind = subject->kind == ItemRef::Kind::virtualSample ? "virtual" : "original";
            const char* kind = r.kept ? "dragout_render" : "preview_render";
            const std::int64_t pinned = (r.kept || ! r.pins.empty()) ? 1 : 0;
            const std::string created = r.e.createdAt.empty() ? now : r.e.createdAt;
            const std::string used = r.e.lastUsedAt.empty() ? created : r.e.lastUsedAt;
            std::int64_t rowId = 0;
            {
                auto st = db.prepare ("SELECT id FROM cache_entries WHERE cache_key = ?1");
                st.bindBlob (1, keyBytes.data(), keyBytes.size());
                if (st.step()) rowId = st.int64 (0);
            }
            if (rowId == 0)
            {
                db.prepare ("INSERT INTO cache_entries (owner_kind, owner_id, kind, cache_key, rel_path, bytes, algo_version, pinned, created_at, last_used_at)"
                            " VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10)")
                    .bind (1, ownerKind).bind (2, subject->id).bind (3, kind).bindBlob (4, keyBytes.data(), keyBytes.size()).bind (5, r.rel)
                    .bind (6, (std::int64_t) e.bytes).bind (7, e.key.rendererVersion).bind (8, pinned).bind (9, created).bind (10, used).exec();
                rowId = db.lastInsertId();
            }
            else
            {
                db.prepare ("UPDATE cache_entries SET owner_kind = ?2, owner_id = ?3, kind = ?4, rel_path = ?5, bytes = ?6, algo_version = ?7,"
                            " last_used_at = ?8 WHERE id = ?1")
                    .bind (1, rowId).bind (2, ownerKind).bind (3, subject->id).bind (4, kind).bind (5, r.rel).bind (6, (std::int64_t) e.bytes)
                    .bind (7, e.key.rendererVersion).bind (8, used).exec();
            }
            if (rep.pinsTable)
            {
                std::set<std::pair<std::string, std::string>> have;
                {
                    auto st = db.prepare ("SELECT owner_kind, owner_ref FROM cache_pins WHERE cache_entry_id = ?1");
                    st.bind (1, rowId);
                    while (st.step()) have.insert ({ st.text (0), st.text (1) });
                }
                for (const auto& [k, ref] : have)
                    if (! r.pins.count ({ k, ref }))
                        db.prepare ("DELETE FROM cache_pins WHERE cache_entry_id = ?1 AND owner_kind = ?2 AND owner_ref = ?3")
                            .bind (1, rowId).bind (2, k).bind (3, ref).exec();
                for (const auto& [k, ref] : r.pins)
                    if (! have.count ({ k, ref }))
                        db.prepare ("INSERT INTO cache_pins (cache_entry_id, owner_kind, owner_ref, created_at) VALUES (?1, ?2, ?3, ?4)")
                            .bind (1, rowId).bind (2, k).bind (3, ref).bind (4, now).exec();
                rep.pins += r.pins.size();
            }
            // The flag: kept entries always; cache entries while pinned (cache_pins' triggers agree with this).
            db.prepare ("UPDATE cache_entries SET pinned = ?2 WHERE id = ?1 AND pinned <> ?2").bind (1, rowId).bind (2, pinned).exec();
            mirrored.insert (r.keyHex);
            ++rep.entries;
        }
        std::vector<std::int64_t> stale;
        {
            auto st = db.prepare ("SELECT id, lower(hex(cache_key)) FROM cache_entries WHERE kind IN ('preview_render', 'dragout_render')");
            while (st.step()) if (! mirrored.count (st.text (1))) stale.push_back (st.int64 (0));
        }
        for (auto id : stale)
        {
            if (rep.pinsTable) db.prepare ("DELETE FROM cache_pins WHERE cache_entry_id = ?1").bind (1, id).exec();
            db.prepare ("DELETE FROM cache_entries WHERE id = ?1").bind (1, id).exec();
            ++rep.removed;
        }
        tx.commit();
    }
    catch (const db::Error& e)
    {
        return fail (errc::ioError, std::string ("library database: ") + e.what());
    }
    return rep;
}

} // namespace sv::exp
