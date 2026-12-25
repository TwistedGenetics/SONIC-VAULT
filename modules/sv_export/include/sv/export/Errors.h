#pragma once
// Error codes of sv_export, for sv::Result / sv::Error (sv_core). Codes are lower_snake_case ASCII, as
// sv::Result requires; callers branch on `code` and show `message` to people. The same strings appear in
// manifests (items[].error), export_items.error_code and the job report.
//
// Conventions in this module:
// - Functions return sv::Result<T>, or sv::Result<void> for operations without a value.
// - Report structures (ExportReport, ItemOutcome, Preflight) record a problem as an sv::Error whose code
//   is empty when there is none (`none()`), so a report can be inspected without the abort-on-misuse
//   accessors of sv::Result.
#include "sv/core/Result.h"

#include <string>
#include <vector>

namespace sv::exp {

using sv::Error;
using sv::Result;

namespace errc {
inline constexpr const char* invalidTemplate = "invalid_template";              // template grammar or unknown token/filter
inline constexpr const char* missingValue = "missing_value";                    // strict templates: a token had no value
inline constexpr const char* nameCollision = "name_collision";                  // collision policy "fail"
inline constexpr const char* pathTooLong = "path_too_long";                     // relative path over the target's limit
inline constexpr const char* invalidPlan = "invalid_plan";                      // the plan has errors; nothing is written
inline constexpr const char* destinationInsideLibrary = "destination_inside_library";
inline constexpr const char* libraryInsideDestination = "library_inside_destination";
inline constexpr const char* destinationExists = "destination_exists";          // and no (valid) replace confirmation
inline constexpr const char* confirmationStale = "confirmation_stale";          // the target changed after the confirmation
inline constexpr const char* destinationMissing = "destination_missing";
inline constexpr const char* notEnoughSpace = "not_enough_space";
inline constexpr const char* permissionDenied = "permission_denied";
inline constexpr const char* diskFull = "disk_full";
inline constexpr const char* ioError = "io_error";                              // also C6's io_error
inline constexpr const char* sourceMissing = "source_missing";                  // offline or unreadable
inline constexpr const char* sourceChanged = "source_changed";                  // also C1's and C4's source_changed
inline constexpr const char* renderFailed = "render_failed";
inline constexpr const char* renderUnavailable = "render_unavailable";          // no render path for this item
inline constexpr const char* cancelled = "cancelled";                           // also C4's cancelled
inline constexpr const char* zipLimit = "zip_limit";                            // beyond ZIP without ZIP64
inline constexpr const char* invalidProfile = "invalid_profile";
inline constexpr const char* invalidConfiguration = "invalid_configuration";    // render cache folders overlap
inline constexpr const char* notFound = "not_found";                            // also C3's and C6's not_found
inline constexpr const char* invalidArgument = "invalid_argument";              // also C3's invalid_argument
inline constexpr const char* renderMismatch = "render_mismatch";                // C6: result key, location or hash differ
inline constexpr const char* insideLibrary = "inside_library";                  // C6: an area folder inside a library
inline constexpr const char* recipeUnavailable = "recipe_unavailable";          // no recipe for a virtual sample
inline constexpr const char* nameNotAccepted = "name_not_accepted";                // the destination's file system does not take a name as planned
inline constexpr const char* commitNotFlushed = "commit_not_flushed";            // the pack is in place; its flush to the storage failed (D-55)
inline constexpr const char* nothingWritten = "nothing_written";                    // every file of the export failed: no pack is written
inline constexpr const char* caseProbeFailed = "case_probe_failed";            // the destination's case behaviour is unknown
} // namespace errc

/** An sv::Error, for `return fail (errc::x, "...")` from functions returning any sv::Result. */
inline Error fail (std::string code, std::string message) { return Error { std::move (code), std::move (message) }; }

/** What a code means, in plain words that follow a file's name ("the source file is missing"): the one table of every
 *  code an export can end with, this module's and those of the reader, the renderer and the recipes. Empty for a code it
 *  does not know (a test looks for codes in the sources and finds none). Manifests and reports keep the code itself. */
std::string errorInWords (const std::string& code);
/** Every code of the table. */
std::vector<std::string> codesWithWords();
/** The words, then the detail (a path, a rate): "the source file is missing: /Volumes/...". */
std::string errorText (const std::string& code, const std::string& detail);

/** The "no problem" value of report fields. */
inline Error none() { return {}; }
inline bool isNone (const Error& e) { return e.code.empty(); }

/** The error of a failed Result, or none() for a success. */
template <typename T>
Error errorOf (const Result<T>& r) { return r.ok() ? Error {} : r.error(); }

} // namespace sv::exp
