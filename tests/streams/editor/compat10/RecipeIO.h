// KEPT COPY, do not edit: modules/sv_recipe/include/sv/recipe/RecipeIO.h of commit 6b1e3487 (recipe schema 1.0), made by tools/make_compat10.py.
#pragma once
// Reading, validating, canonical serialisation and hashing of recipes (doc 09 §1, §4, §5).
#include "compat10/Recipe.h"
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sv::recipe10 {

/** One problem, located by a JSON pointer into the recipe ("/region/end_frame"; "" = the document). */
struct Diagnostic
{
    std::string path;
    std::string message;
};

struct ParseResult
{
    std::optional<Recipe> recipe;          // set only when there are no errors
    std::vector<Diagnostic> errors;
    std::vector<Diagnostic> warnings;      // e.g. written by a newer minor schema version
    bool ok() const { return recipe.has_value(); }
};

/** Strict JSON (no duplicate keys, valid UTF-8), every schema rule of recipe.schema.json, and the
    semantic rules of doc 09 §4. Unknown members are errors. Never throws. */
ParseResult parse (std::string_view json);

/** Every schema rule that applies to a model value (ranges, patterns, sizes, finite numbers) plus the
    semantic rules (doc 09 §4). Empty = valid. Used for recipes built in code (the editor), and by parse(). */
std::vector<Diagnostic> validate (const Recipe& r);

/** Canonical JSON (recipe-canonical/1): UTF-8, object keys sorted by code point, no insignificant
    whitespace, strings escaped as Python's json.dumps(ensure_ascii=False) does, integers as integers,
    "number" members as canonicalNumber(), absent optional members omitted, null written as null.
    The recipe must be valid; NaN or infinity are written as null and fail validation. */
std::string canonicalJson (const Recipe& r);

/** SHA-256 of canonicalJson(r): the recipe's identity (doc 09 §1.2, ADR-0003, recipes.hash). */
std::array<std::uint8_t, 32> recipeHashBytes (const Recipe& r);
/** The same as 64 lower-case hex digits. */
std::string recipeHash (const Recipe& r);

// ---- schema versions (doc 09 §5) ---------------------------------------------------------------
struct SchemaVersion { int major = 0, minor = 0, patch = 0; };
std::optional<SchemaVersion> parseSchemaVersion (std::string_view text);

enum class VersionSupport
{
    current,           // the version this build writes
    olderMinor,        // 1.x older than current: read as is (minor versions only add optional members)
    newerMinor,        // 1.x newer than current: read with a warning; a member this build does not know is an error
    unsupportedMajor,  // needs a migration this build does not have
    malformed
};
VersionSupport schemaVersionSupport (std::string_view text);

} // namespace sv::recipe10
