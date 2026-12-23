#pragma once
// Helpers shared by the organisation backup (C7) and the portable collection (.svcollection): JSON
// checks, encodings, the node-list validation and the matching of sample references.
#include "sv/virtual/Backup.h"
#include "sv/core/Json.h"
#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace sv::db { class Database; class Statement; }

namespace sv::virt::detail {

/** The name by which siblings count as having the same one: without surrounding spaces, ASCII letters in lower case. */
std::string siblingNameKey (std::string_view name);

std::string base64 (std::string_view in);
std::optional<std::string> unbase64 (std::string_view in);
std::string hexOf (const std::vector<std::uint8_t>& b);
std::optional<std::string> unhex (std::string_view h);
bool isHex (std::string_view s, std::size_t len);
bool hasDuplicateKeys (const json::Value& v, std::string& where);
void pretty (std::string& out, const json::Value& v, int indent);
json::Value optText (const std::optional<std::string>& s);
json::Value optNum (const std::optional<double>& d);
/** SHA-256 of the canonical JSON of doc without its "integrity" member. */
std::string digest (const json::Value& doc);

struct Checker
{
    std::string error;
    bool members (const json::Value& v, const std::string& what, std::initializer_list<const char*> keys);
    bool text (const json::Value& v, const std::string& what, bool nullable = false);
    bool number (const json::Value& v, const std::string& what, bool nullable = false);
    /** A C7 item reference: {"kind":"original",...} or {"kind":"virtual",...}. */
    bool reference (const json::Value& r, const std::string& what);
};

/** A JSON number as a 64-bit integer when it is whole and within +-2^53 (exactly representable), else
    nothing. Casting a larger or non-finite double to an integer is undefined behaviour: found by libFuzzer
    (UBSan float-cast-overflow) on 14 December 2026; every integer read from a backup or a portable
    collection goes through here. */
std::optional<std::int64_t> exactInteger (const json::Value& v);

/** The original-sample reference written into backups (columns from c: content_hash, library uuid,
    rel_path, filename, size_bytes). */
json::Value originalRef (db::Statement& st, int c);

/** Matches a C7 reference (original or virtual) against the catalogue. */
/** `recentlyDeleted`: a virtual sample in Recently deleted matches too, and ItemMatch::recentlyDeletedAt says since
    when (a restore decides whether to put it back). Without it such a sample does not match. */
ItemMatch matchReference (db::Database& db, const json::Value& reference, bool recentlyDeleted = false);

/** Checks a list of nodes in document order (parents first), with their items; counts go into s.
    checkItemReference validates each item's "reference". extraDepth is added to every node's depth
    (a collection imported into a folder). Returns damaged or newerVersion errors with reasons. */
Result<void> validateNodes (const json::Value& nodes, const std::set<std::string>& iconIds, BackupSummary& s,
                            const std::function<bool (const json::Value& reference, const std::string& what, Checker& c)>& checkItemReference,
                            int extraDepth = 0);

} // namespace sv::virt::detail
