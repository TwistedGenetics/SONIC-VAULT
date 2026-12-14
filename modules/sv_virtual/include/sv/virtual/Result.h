#pragma once
// Results of the organisation model (Stream B) are the shared sv::Result and sv::Error (sv_core,
// docs/architecture/INTEGRATION-CONTRACTS.md): an operation succeeds with a value or returns an Error
// with a stable lower_snake_case `code` for programs and a `message` for people. Expected refusals (a
// cycle, a damaged backup) are errors, never exceptions; database failures are caught at the module
// boundary and returned as `database`. Misuse (value() on an error, error() on a success) aborts.
#include "sv/core/Result.h"
#include <string>
#include <string_view>
#include <utility>

namespace sv::virt {

using sv::Result;
using sv::Error;

/** The error codes the organisation model returns. */
namespace errc {
inline constexpr const char* notFound = "not_found";                    // no such node, item, icon or saved search
inline constexpr const char* invalidArgument = "invalid_argument";      // empty name, bad colour, bad position, negative paging
inline constexpr const char* notAllowed = "not_allowed";                // kind rules (items in a group, a group in a folder, ...)
inline constexpr const char* cycle = "cycle";                           // a node moved into itself or its own descendant
inline constexpr const char* depthLimit = "depth_limit";                // nesting deeper than maxDepth
inline constexpr const char* conflict = "conflict";                     // undo/redo refused: the rows changed since (nothing applied)
inline constexpr const char* nothingToUndo = "nothing_to_undo";
inline constexpr const char* schemaUnsupported = "schema_unsupported";  // needs migration 9 (collections, saved-search order, pending items)
inline constexpr const char* io = "io";                                 // reading or writing a file failed
inline constexpr const char* damaged = "damaged";                       // a backup, archive or PNG that fails its checks
inline constexpr const char* newerVersion = "newer_version";            // a backup, archive or stored query from a newer format version
inline constexpr const char* unsupported = "unsupported";               // valid but not handled here (interlaced PNG, compressed ZIP entry)
inline constexpr const char* tooLarge = "too_large";
inline constexpr const char* tooSmall = "too_small";
inline constexpr const char* notPng = "not_png";
inline constexpr const char* unresolved = "unresolved";                 // restore/import refused: unmatched samples not accepted
inline constexpr const char* database = "database";                     // SQLite reported an error
inline constexpr const char* cancelled = "cancelled";                   // stopped on request before anything changed
} // namespace errc

inline Error fail (std::string_view code, std::string message) { return Error { std::string (code), std::move (message) }; }

} // namespace sv::virt
