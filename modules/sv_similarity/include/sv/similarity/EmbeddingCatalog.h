#pragma once
// Which vector-index item holds the embedding of which input (contract C2 embedding/1.2, E-116).
//
// - One item per distinct input. An input is identified by c2::sameInput(): the same inputHash
//   ("<pcmHash>/<preprocessing>") and the same region (absent = the whole source). Audio-identical files
//   (the same pcmHash) therefore share one item, and two regions of one source are two items.
// - One catalogue serves one model and one preprocessing version: an embedding that is not comparable()
//   with the catalogue's is refused, so vectors of different models never share an index.
// - Decoder provenance: each item records Embedding::decoder (C1 1.2 PcmInfo::decoder) of the input it
//   was made from. It is recorded, not compared: the same input arriving from another decoder version is
//   the same input (its PCM is bit-identical, or pcmHash would differ), so the stored vector is kept and
//   the difference is reported (Admission::decoderDiffers) for the caller's log.
// - In memory. The database form is migration 11 section 3 (embeddings per distinct input, with decoder
//   and region columns: schema/proposed/E-near-duplicates.sql, a proposal through the lead).
// Not thread-safe; the indexing worker owns it. Reads no audio and writes nothing.
#include "sv/core/Result.h"
#include "sv/similarity/C2.h"
#include "sv/similarity/VectorStore.h"

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sv::similarity {

struct CatalogEntry
{
    ItemId id = 0;
    std::string inputHash;                          // "<pcmHash>/<preprocessing>"
    std::optional<c2::EmbeddingRegion> region;      // absent = the whole source
    std::string decoder;                            // provenance of the stored vector's input
};

class EmbeddingCatalog
{
public:
    EmbeddingCatalog (c2::ModelId model, std::string preprocessing);

    struct Admission
    {
        ItemId id = 0;
        bool added = false;                         // false: the same input already has an item
        bool decoderDiffers = false;                // the same input, recorded from another decoder
    };
    /** The item for e's input, adding one (with the next id) if the input is new.
        Errors: not_comparable (another model or preprocessing), invalid_input (an inputHash without a PCM
        hash, or a region with a negative start or no frames). */
    sv::Result<Admission> admit (const c2::Embedding& e);
    /** The item for e's input, if any (sameInput). */
    std::optional<ItemId> find (const c2::Embedding& e) const;
    const CatalogEntry* entry (ItemId id) const;
    /** Every item made from one PCM hash, whatever the region, in id order. */
    std::vector<ItemId> itemsOfPcm (std::string_view pcmHash) const;
    std::size_t size() const { return entries.size(); }

private:
    c2::Embedding keyOf (const CatalogEntry& e) const;
    c2::Embedding reference;                        // model and preprocessing, for comparable()
    std::map<ItemId, CatalogEntry> entries;
    std::multimap<std::string, ItemId, std::less<>> byInput;   // inputHash -> items (one per region)
    ItemId next = 1;
};

} // namespace sv::similarity
