#include "sv/similarity/EmbeddingCatalog.h"

namespace sv::similarity {

EmbeddingCatalog::EmbeddingCatalog (c2::ModelId model, std::string preprocessing)
{
    reference.model = std::move (model);
    reference.inputHash = "xxh3-128:" + std::string (32, '0') + "/" + preprocessing;
}

c2::Embedding EmbeddingCatalog::keyOf (const CatalogEntry& e) const
{
    c2::Embedding k;
    k.model = reference.model;
    k.inputHash = e.inputHash;
    k.decoder = e.decoder;
    k.region = e.region;
    return k;
}

std::optional<ItemId> EmbeddingCatalog::find (const c2::Embedding& e) const
{
    const auto [lo, hi] = byInput.equal_range (e.inputHash);
    for (auto it = lo; it != hi; ++it)
        if (c2::sameInput (keyOf (entries.at (it->second)), e))
            return it->second;
    return std::nullopt;
}

sv::Result<EmbeddingCatalog::Admission> EmbeddingCatalog::admit (const c2::Embedding& e)
{
    using R = sv::Result<Admission>;
    if (! c2::comparable (reference, e))
        return R::failure ("not_comparable", "another model or preprocessing version than this catalogue's");
    if (! c2::isHashText (c2::inputHashSource (e.inputHash)))
        return R::failure ("invalid_input", "inputHash without a PCM hash");
    if (e.region && (e.region->start < 0 || e.region->frames <= 0))
        return R::failure ("invalid_input", "a region needs a start of 0 or more and at least one frame");
    if (const auto id = find (e))
        return Admission { *id, false, entries.at (*id).decoder != e.decoder };
    const ItemId id = next++;
    entries.emplace (id, CatalogEntry { id, e.inputHash, e.region, e.decoder });
    byInput.emplace (e.inputHash, id);
    return Admission { id, true, false };
}

const CatalogEntry* EmbeddingCatalog::entry (ItemId id) const
{
    const auto it = entries.find (id);
    return it == entries.end() ? nullptr : &it->second;
}

std::vector<ItemId> EmbeddingCatalog::itemsOfPcm (std::string_view pcmHash) const
{
    std::vector<ItemId> out;
    for (const auto& [id, e] : entries)
        if (c2::inputHashSource (e.inputHash) == pcmHash)
            out.push_back (id);
    return out;
}

} // namespace sv::similarity
