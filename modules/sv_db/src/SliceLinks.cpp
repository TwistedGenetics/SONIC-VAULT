#include "sv/db/Database.h"
#include "sv/recipe/RecipeIO.h"
#include <sqlite3.h>
#include <iterator>

namespace sv::db {

namespace {
constexpr const char* names[] = { "sv_slice_recipe", "sv_slice_sample", "sv_slice_made", "sv_slice_link", "sv_slice_stored" };
static_assert (std::size (names) == sliceGuardTriggers);

/** SQL: sv_slice_can_use (schema_version, json): 1 when this app reads the text as a recipe of schema 1.0, in full and strictly, and the column says 1.0 too.
    0 for everything else, also for no text, damaged text and a failure while reading: the statement that asked is then refused. */
void sliceCanUse (sqlite3_context* context, int, sqlite3_value** values)
{
    int fit = 0;
    try
    {
        const auto text = [&] (int i) { const auto* t = sqlite3_value_text (values[i]); return t != nullptr ? std::string (reinterpret_cast<const char*> (t), (std::size_t) sqlite3_value_bytes (values[i])) : std::string(); };
        if (text (0) == recipe::currentSchemaVersion)
        {
            const auto r = recipe::parse (text (1));
            fit = r.ok() && r.recipe->schemaVersion == recipe::currentSchemaVersion && ! recipe::usesSchema11 (*r.recipe);
        }
    }
    catch (...) { fit = 0; }
    sqlite3_result_int (context, fit);
}
} // namespace

void unguardSliceLinks (Database& db)
{
    db.sliceGuardWaits = false;
    for (const auto* n : names) db.exec (std::string ("DROP TRIGGER IF EXISTS temp.") + n);
}

void guardSliceLinks (Database& db)
{
    db.sliceGuardWaits = db.scalarInt ("SELECT count(*) FROM main.sqlite_master WHERE type = 'table' AND name IN ('virtual_slices', 'virtual_samples', 'recipes')") != 3;
    if (db.sliceGuardWaits) return;                     // no slice markers in this file. Each write looks again (lookForSliceTables): another connection may make the tables
    if (sqlite3_create_function_v2 (db.handle(), "sv_slice_can_use", 2, SQLITE_UTF8 | SQLITE_DETERMINISTIC | SQLITE_INNOCUOUS, nullptr, sliceCanUse, nullptr, nullptr, nullptr) != SQLITE_OK)
        throw Error (std::string ("the rule for slices could not be set: ") + sqlite3_errmsg (db.handle()));
    // A recipe or a sample that is not there yet is no fault here: Redo sets a slice's recipe before it inserts the row, and the trigger on recipes looks at it then.
    // That nothing is missing in the end is the foreign keys' work.
    const auto unfit = [] (const std::string& r) { return "NOT sv_slice_can_use(" + r + ".schema_version, " + r + ".json)"; };
    const std::string refuse = std::string (" BEGIN SELECT RAISE(ABORT, '") + sliceLinkRefused + "'); END";
    const std::string sample = " WHEN EXISTS (SELECT 1 FROM main.virtual_slices s WHERE s.slice_virtual_id = NEW.id) AND EXISTS (SELECT 1 FROM main.recipes r WHERE r.id = NEW.recipe_id AND " + unfit ("r") + ")" + refuse;
    const std::string link = " WHEN EXISTS (SELECT 1 FROM main.virtual_samples v JOIN main.recipes r ON r.id = v.recipe_id WHERE v.id = NEW.slice_virtual_id AND " + unfit ("r") + ")" + refuse;
    const auto make = [&] (int i, const std::string& rest) { db.exec (std::string ("CREATE TEMP TRIGGER IF NOT EXISTS ") + names[i] + " AFTER " + rest); };
    make (0, "UPDATE OF id, recipe_id ON main.virtual_samples" + sample);
    make (1, "INSERT ON main.virtual_samples" + sample);
    make (2, "INSERT ON main.virtual_slices" + link);
    make (3, "UPDATE OF slice_virtual_id ON main.virtual_slices" + link);
    // a recipe that comes after the sample that uses it (Redo), and INSERT OR REPLACE, which would get round the rule that recipes never change
    make (4, "INSERT ON main.recipes WHEN EXISTS (SELECT 1 FROM main.virtual_samples v JOIN main.virtual_slices s ON s.slice_virtual_id = v.id WHERE v.recipe_id = NEW.id) AND " + unfit ("NEW") + refuse);
}

} // namespace sv::db
