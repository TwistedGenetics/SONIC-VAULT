#pragma once
// Pack quality checks (F-21, first part: integrity and target checks; architecture §10). Headless and
// read-only: the checks list, stat and read through ExportFs, and never write, rename or delete anything.
// Every finding names its check, the target it applies to, the path, the other paths involved and a
// reason a person can act on. Nothing is fixed automatically (F-21: warnings and suggestions only).
//
// Two entry points:
//  - checkPlan: an export plan before anything is written (names, sources, formats, duplicates);
//  - checkPack: a pack folder after it was written (names, files against the manifest, formats read from
//    the files' own headers, duplicates by content).
// A target is a file system's name rules, or a device profile: its name rules and the format limits taken
// from its facts. A format finding that rests on a profile fact still marked to verify is a warning that
// says so; it is an error only when the facts it uses are verified.
#include "sv/export/ExportFs.h"
#include "sv/export/NameRules.h"
#include "sv/export/Planner.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sv::exp {

inline constexpr const char* packQaVersion = "pack-qa/0.1";

/** One limit of a target: the allowed values (empty: not known, not checked) and whether the fact they
 *  come from is verified. */
template <class T>
struct Limit
{
    std::vector<T> allowed;
    bool verified = false;
    bool known() const { return ! allowed.empty(); }
};

struct FormatLimits
{
    Limit<std::string> containers;     // lower case, no dot ("wav")
    Limit<double> sampleRates;
    Limit<int> bitDepths;              // integer word lengths; 32-bit float is accepted only if floatAllowed
    bool floatAllowed = false;
    Limit<int> channels;
    std::optional<double> maxSeconds;
    bool maxSecondsVerified = false;
};

struct QaTarget
{
    std::string name;                  // shown in findings: "fat32", "akai-mpc-standalone 0.1 (draft)"
    NameRules rules;
    FormatLimits formats;
};

/** Name rules of a file system, no format limits. */
QaTarget qaTargetForFs (TargetFs);
/** A device or format profile (export-profile/1.0): name rules from its export block, format limits from
 *  its facts (audio.containers, audio.sample_rates, audio.bit_depths, audio.channels,
 *  audio.max_length_seconds), each with its fact's verification status. */
Result<QaTarget> qaTargetFromProfile (std::string_view profileJson);

enum class QaCheck
{
    nameCollision,       // two names that are one name on the target
    nameInvalid,         // a name the target does not allow as it is (characters, reserved names, charset)
    nameTooLong,         // a name over the target's limit
    pathTooLong,         // a path over the target's limit
    missingSource,       // a source that is offline or gone, or an item the export could not write
    sourceChanged,       // a source whose size or content differs from what the catalogue pinned
    formatNotAccepted,   // container, rate, depth, channels or length the target does not take
    duplicateContent,    // the same audio twice in one pack
    missingFile,         // a file the manifest lists as written is not in the pack
    changedFile,         // a file whose size or SHA-256 differs from the manifest
    unlistedFile,        // a file in the pack the manifest does not list
    unreadableFile,      // an audio file whose header cannot be read
};
const char* qaCheckName (QaCheck);

struct QaFinding
{
    enum class Severity { warning, error };
    QaCheck check = QaCheck::nameInvalid;
    Severity severity = Severity::error;
    std::string target;                  // empty when the check does not depend on a target
    std::string path;                    // relative to the export destination: "<pack>/<folder>/<file>"
    std::vector<std::string> related;    // the other paths (collisions, duplicates)
    std::string reason;
};

struct QaReport
{
    std::string version = packQaVersion;
    std::vector<QaFinding> findings;
    std::size_t itemsChecked = 0;        // plan items or pack files
    std::size_t count (QaCheck) const;
    bool hasErrors() const;
};

struct QaOptions
{
    bool verifySourceHashes = false;     // checkPlan: read every copy's source and compare its content hash
};

QaReport checkPlan (const ExportPlan&, const std::vector<QaTarget>&, ExportFs&, const QaOptions& = {});
/** `packFolder` is the pack's own folder (destination/<pack>). Its manifest is read from inside it, or from
 *  beside it (<pack>.sonic-vault-manifest.json); without a manifest the file checks are skipped and said so. */
QaReport checkPack (const std::filesystem::path& packFolder, const std::vector<QaTarget>&, ExportFs&);

} // namespace sv::exp
