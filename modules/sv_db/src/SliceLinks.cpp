#include "sv/db/Database.h"

namespace sv::db {

namespace { constexpr const char* names[] = { "sv_slice_recipe", "sv_slice_sample", "sv_slice_made", "sv_slice_link", "sv_slice_stored" }; }

void unguardSliceLinks (Database& db) { for (const auto* n : names) db.exec (std::string ("DROP TRIGGER IF EXISTS temp.") + n); }

void guardSliceLinks (Database& db)
{
    if (db.scalarInt ("SELECT count(*) FROM main.sqlite_master WHERE type = 'table' AND name IN ('virtual_slices', 'virtual_samples', 'recipes')") != 3) return;
    // Whether recipe row `r` is not of schema 1.0, by its column and by its own text. A recipe or a sample that is not there yet is no fault here:
    // Redo sets a slice's recipe before it inserts the row, and the trigger on recipes looks at it then. That nothing is missing in the end is the foreign keys' work.
    const auto unfit = [] (const std::string& r)
    {
        return "NOT (" + r + ".schema_version IS '1.0.0' AND json_extract(" + r + ".json, '$.schema_version') IS '1.0.0'"
               " AND json_type(" + r + ".json, '$.time.slice_points') IS NULL AND json_extract(" + r + ".json, '$.time.algorithm') IS NOT 'slices')";
    };
    const std::string refuse = std::string (" BEGIN SELECT RAISE(ABORT, '") + sliceLinkRefused + "'); END";
    const std::string sample = " WHEN EXISTS (SELECT 1 FROM main.virtual_slices s WHERE s.slice_virtual_id = NEW.id) AND EXISTS (SELECT 1 FROM main.recipes r WHERE r.id = NEW.recipe_id AND " + unfit ("r") + ")" + refuse;
    const std::string link = " WHEN EXISTS (SELECT 1 FROM main.virtual_samples v JOIN main.recipes r ON r.id = v.recipe_id WHERE v.id = NEW.slice_virtual_id AND " + unfit ("r") + ")" + refuse;
    const auto make = [&] (int i, const std::string& rest) { db.exec (std::string ("CREATE TEMP TRIGGER IF NOT EXISTS ") + names[i] + " AFTER " + rest); };
    make (0, "UPDATE OF id, recipe_id ON main.virtual_samples" + sample);
    make (1, "INSERT ON main.virtual_samples" + sample);
    make (2, "INSERT ON main.virtual_slices" + link);
    make (3, "UPDATE OF slice_virtual_id ON main.virtual_slices" + link);
    // a recipe that comes after the sample that uses it (Redo), and INSERT OR REPLACE, which would get round the rule that recipes never change
    make (4, "INSERT ON main.recipes WHEN " + unfit ("NEW") + " AND EXISTS (SELECT 1 FROM main.virtual_samples v JOIN main.virtual_slices s ON s.slice_virtual_id = v.id"
             " WHERE v.recipe_id = NEW.id)" + refuse);
}

} // namespace sv::db
