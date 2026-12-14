#include "sv/export/DatabaseCatalogue.h"

#include "sv/contracts/PcmAccess.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include "sv/library/Library.h"

namespace sv::exp {

namespace {

std::string lowerAscii (std::string s)
{
    for (auto& ch : s) if (ch >= 'A' && ch <= 'Z') ch = (char) (ch - 'A' + 'a');
    return s;
}

} // namespace

DatabaseCatalogue::DatabaseCatalogue (db::Database& database) : db_ (database) { refreshLibraries(); }

void DatabaseCatalogue::refreshLibraries()
{
    roots_.clear();
    for (const auto& l : library::listLibraries (db_)) roots_[l.id] = l.root;
}

Result<ItemInfo> DatabaseCatalogue::describe (const ItemRef& ref) const
{
    try
    {
        if (ref.kind == ItemRef::Kind::sample) return original (ref.id, ref);
        auto st = db_.prepare ("SELECT v.source_sample_id, v.name, lower(hex(r.hash)) FROM virtual_samples v"
                               " JOIN recipes r ON r.id = v.recipe_id WHERE v.id = ?1");
        st.bind (1, ref.id);
        if (! st.step()) return fail (errc::notFound, "no virtual sample " + std::to_string (ref.id));
        const auto sourceId = st.int64 (0);
        const auto name = st.text (1);
        const auto recipeHash = st.text (2);
        auto info = original (sourceId, ref);
        if (! info) return info.error();
        info->name = name;
        info->recipeHash = recipeHash;
        return info;
    }
    catch (const db::Error& e) { return fail (errc::ioError, std::string ("library database: ") + e.what()); }
}

Result<ItemInfo> DatabaseCatalogue::original (std::int64_t sampleId, const ItemRef& as) const
{
    auto st = db_.prepare ("SELECT library_id, rel_path, filename, extension, size_bytes, lower(hex(content_hash)), lower(hex(audio_hash)),"
                           " sample_rate, bit_depth, is_float, channels, frames, status FROM sample_files WHERE id = ?1");
    st.bind (1, sampleId);
    if (! st.step()) return fail (errc::notFound, "no sample " + std::to_string (sampleId));
    const auto root = roots_.find (st.int64 (0));
    if (root == roots_.end()) return fail (errc::notFound, "no library for sample " + std::to_string (sampleId));
    ItemInfo i;
    i.ref = as;
    i.sourcePath = root->second / utf8ToPath (st.text (1));
    i.originalFileName = st.text (2);
    i.name = pathToUtf8 (utf8ToPath (i.originalFileName).stem());
    i.container = lowerAscii (st.text (3));
    i.bytes = (std::uint64_t) st.int64 (4);
    i.sourceContentHash = st.isNull (5) ? std::string() : contracts::hashText (st.text (5));
    i.sourcePcmHash = st.isNull (6) ? std::string() : contracts::hashText (st.text (6));
    i.sampleRate = st.isNull (7) ? 0.0 : (double) st.int64 (7);
    i.bitDepth = st.isNull (8) ? 0 : st.int32 (8);
    i.isFloat = ! st.isNull (9) && st.int64 (9) != 0;
    i.channels = st.isNull (10) ? 0 : st.int32 (10);
    i.frames = st.isNull (11) ? 0 : st.int64 (11);
    const auto status = st.text (12);
    i.online = status != "offline" && status != "missing";
    return i;
}

} // namespace sv::exp
