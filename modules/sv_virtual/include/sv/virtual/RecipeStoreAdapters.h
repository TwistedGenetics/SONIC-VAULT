#pragma once
// Adapters from Stream C's content-addressed recipe store (editor::RecipeStore) to the narrow interfaces
// sv_virtual uses: VirtualSampleCopier (D-09 independent copies) and SliceRecipeStore (D-40 slices).
// Header-only on purpose: the sv_virtual library does not link sv_editor (the editor calls sv_virtual, so a
// link back would be a cycle). A target that includes this header links sv_editor itself: the app and
// Stream B's tests, which therefore test the same code the app runs.
#include "sv/virtual/Slices.h"
#include "sv/virtual/VirtualSamples.h"
#include "sv/editor/RecipeStore.h"
#include "sv/db/Database.h"
#include <exception>

namespace sv::virt {

/** D-09's Copy: a new, independent virtual sample with a new identity, made from the same source with the same
    immutable recipe (content-addressed, so no new recipe row) and its own first saved version. It keeps the
    original's name, lineage (variation_of_id: a copy is the original's sibling) and own metadata (rating,
    favourite, colour, notes), so it looks the same; later edits of either never touch the other. */
class RecipeStoreCopier final : public VirtualSampleCopier
{
public:
    Result<std::int64_t> independentCopy (db::Database& db, std::int64_t virtualId) override
    {
        editor::RecipeStore store (db);
        auto original = store.virtualSample (virtualId);
        if (! original) return original.error();
        auto recipe = store.recipe (original->recipeId);
        if (! recipe) return recipe.error();
        auto made = store.create (original->sourceSampleId, original->name, *recipe, original->variationOf);
        if (! made) return made.error();
        try
        {
            db.prepare ("UPDATE virtual_samples SET (rating, favourite, colour, notes) ="
                        " (SELECT rating, favourite, colour, notes FROM virtual_samples WHERE id = ?2) WHERE id = ?1")
                .bind (1, made->id).bind (2, virtualId).exec();
        }
        catch (const std::exception& e) { return Error { errc::database, e.what() }; }
        return made->id;
    }
};

/** D-40: the slice commands' store (Slices.h), as Stream C's editor passes it. */
class RecipeStoreSlices final : public SliceRecipeStore
{
public:
    Result<std::int64_t> createSlice (db::Database& db, std::int64_t sourceSampleId, const std::string& name, const recipe::Recipe& recipe,
                                      std::int64_t slicedId) override
    {
        auto v = editor::RecipeStore (db).create (sourceSampleId, name, recipe, slicedId);
        if (! v) return v.error();
        return v->id;
    }
    Result<void> saveVersion (db::Database& db, std::int64_t sliceId, const recipe::Recipe& recipe, const std::string& note) override
    {
        auto v = editor::RecipeStore (db).save (sliceId, recipe, note);
        if (! v) return v.error();
        return {};
    }
};

} // namespace sv::virt
