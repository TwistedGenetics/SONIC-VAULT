#pragma once
// The item catalogue over the library database (target sv_export_db; Ports.h's ItemCatalogue at
// integration). Originals come from sample_files, virtual samples from virtual_samples and recipes, and
// sources are located through the registered libraries' current roots (sv_library). Reads only.
//
// Originals also carry their known attributes (root note, tempo, key, one-shot or loop), their primary
// category and their Phase 1 measurements (sample_features, for pack QA); virtual samples carry their name and
// category only, since a recipe changes the audio those describe.
#include "sv/export/Ports.h"

#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <string>

namespace sv::db { class Database; }
namespace sv::recipe { struct Recipe; }

namespace sv::exp {

/** An edited sound that is not in the library: an original, a name and a recipe. Exported like a virtual sample; nothing is added to the library. */
struct UnsavedItem
{
    std::int64_t sampleId = 0;
    std::string name;
    std::shared_ptr<const recipe::Recipe> recipe;
};

class DatabaseCatalogue final : public ItemCatalogue
{
public:
    /** Reads the registered libraries' roots now; refreshLibraries() reads them again (after a library
     *  was moved or a volume connected). */
    explicit DatabaseCatalogue (db::Database&);
    void refreshLibraries();
    /** Virtual items this catalogue also knows, by their (negative) ids. */
    void setUnsaved (std::map<std::int64_t, UnsavedItem> items) { unsaved_ = std::move (items); }

    /** An original: its file in its library, its hashes as the scanner stored them (C1 hash texts), its
     *  format and whether it is online. A virtual sample: its source's description with the virtual
     *  sample's name and the SHA-256 hex of its current recipe. Errors: not_found; io_error (database). */
    Result<ItemInfo> describe (const ItemRef&) const override;

private:
    Result<ItemInfo> original (std::int64_t sampleId, const ItemRef& as) const;
    /** The source's description made the edited sound's. */
    Result<ItemInfo> edited (const ItemRef&, std::int64_t sourceId, const std::string& name, const std::string& recipeHash, const recipe::Recipe*) const;
    db::Database& db_;
    std::map<std::int64_t, UnsavedItem> unsaved_;
    std::map<std::int64_t, std::filesystem::path> roots_;
};

} // namespace sv::exp
