#pragma once
// Contract C7, organisation-backup/1.0: the constants of the organisation backup document. Provider:
// Stream B (sv_virtual: makeBackup, readBackup, planRestore, restore). Consumers: the lead (snapshots,
// F-42), Stream F. The functions stay with the provider; these constants let a consumer recognise and
// check a backup without linking it.
//
// The document (one JSON object; Stream B's Backup.h describes every member):
// - "format" is backupFormat; "version" is "<major>.<minor>" (backupVersionText);
// - "integrity" is { "algorithm": "sha256", "value": <64 lower-case hex digits> }, the SHA-256 of the
//   rest of the document (every member except "integrity") as canonical JSON: keys sorted, no
//   whitespace;
// - items are referenced by sample content hash (32 lower-case hex digits, the bare form of the C1 hash
//   text) plus library UUID and library-relative path, and virtual samples by UUID, so a backup
//   survives relinking.
//
// Guarantees:
// - Reading checks, in this order, before anything else happens: JSON; format; version (a newer major,
//   or the same major with a newer minor, is refused: newer_version); integrity (a damaged or edited
//   document is refused); structure.
// - Restore never reads, writes or moves audio, and never drops an item it cannot match: unmatched items
//   are kept as pending items, or reported and refused unless the person accepts the list.
// - Backup files are never written inside a registered library, and files larger than maxBackupBytes
//   are refused before they are read.
//
// Header-only; depends only on the standard library.
#include <cstdint>

namespace sv::contracts {

inline constexpr const char* organisationBackupContractVersion = "organisation-backup/1.0";
inline constexpr const char* backupFormat = "sonic-vault/organisation-backup";
inline constexpr int backupMajor = 1;
inline constexpr int backupMinor = 0;
inline constexpr const char* backupVersionText = "1.0";
inline constexpr const char* backupIntegrityMember = "integrity";
inline constexpr const char* backupIntegrityAlgorithm = "sha256";
inline constexpr std::uintmax_t maxBackupBytes = 1024ull * 1024ull * 1024ull;

/** True when this build can read a backup of version major.minor (never a newer one). */
constexpr bool canReadBackupVersion (int major, int minor) noexcept
{
    return major == backupMajor && minor >= 0 && minor <= backupMinor;
}

} // namespace sv::contracts
