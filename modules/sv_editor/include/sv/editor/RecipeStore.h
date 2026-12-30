#pragma once
// Recipes and virtual samples in the library database (doc 10 §2 "Save" and "Reopen in editor"; schema
// §8: recipes, virtual_samples, virtual_recipe_history). No GUI code.
//
// - recipes rows are immutable and content-addressed (hash = SHA-256 of the canonical JSON, a trigger
//   refuses UPDATE): put() inserts a recipe only when its hash is new and returns the row either way.
// - A virtual sample points at its current recipe; every saved state is a history row (seq 1, 2, ...),
//   so the editor's "Recipe versions" list is the history, newest first.
// - Nothing here touches audio files (rule 1): a virtual sample is a recipe applied to an original.
// Writes run in one transaction each, on the connection the caller passes (the interface's, in the
// app; it marks itself interactive, SV-R26).
#include "sv/core/Result.h"
#include "sv/recipe/Recipe.h"
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace sv::db { class Database; }

namespace sv::editor {

struct VirtualSampleRecord
{
    std::int64_t id = 0;
    std::string uuid;
    std::int64_t sourceSampleId = 0, recipeId = 0;
    std::string name;
    std::optional<std::int64_t> variationOf;
    std::string createdAt, updatedAt;
};

struct RecipeVersion
{
    std::int64_t seq = 0, recipeId = 0;
    std::string savedAt, note;
    std::string recipeHash;              // recipes.hash as hex (recipe::recipeHash of the stored recipe)
};

class RecipeStore
{
public:
    /** schema11: whether recipes of schema 1.1 may be stored (ADR-0041). The app never passes it: recipe::writeSchema11
        decides, and it is off. Tests pass true, for libraries of their own. Reading is not affected. */
    explicit RecipeStore (db::Database& database, bool schema11Allowed = recipe::writeSchema11) : db (database), schema11 (schema11Allowed) {}

    /** The recipe's row id, inserted when its hash is new. Refuses an invalid recipe, and one of schema 1.1
        unless allowed (recipe_version_off). */
    Result<std::int64_t> put (const recipe::Recipe&);
    /** A stored recipe, parsed (strictly, as any recipe file). */
    Result<recipe::Recipe> recipe (std::int64_t recipeId);

    /** A new virtual sample of `sourceSampleId` with this recipe as its first saved version (seq 1).
        variationOf: the virtual sample it was saved from ("Save as new variation"). */
    Result<VirtualSampleRecord> create (std::int64_t sourceSampleId, const std::string& name, const recipe::Recipe&,
                                        std::optional<std::int64_t> variationOf = std::nullopt, const std::string& note = {});
    /** Saves a new state of a virtual sample: the recipe row, virtual_samples.recipe_id and the derived
        columns, and a history row (the next seq). When the recipe is already the current one nothing is
        written and the current version is returned. A sample that a slice marker points to keeps to schema 1.0:
        anything else is refused (slice_recipe_version), and nothing is written. create() makes a sample of its own. */
    Result<RecipeVersion> save (std::int64_t virtualId, const recipe::Recipe&, const std::string& note = {});
    Result<VirtualSampleRecord> virtualSample (std::int64_t virtualId);
    /** Saved versions, newest first. */
    Result<std::vector<RecipeVersion>> versions (std::int64_t virtualId);
    /** Virtual samples made from an original, newest first (not trashed). */
    Result<std::vector<VirtualSampleRecord>> virtualSamplesOf (std::int64_t sourceSampleId);

private:
    db::Database& db;
    bool schema11;
};

} // namespace sv::editor
