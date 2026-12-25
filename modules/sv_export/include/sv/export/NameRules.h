#pragma once
// File and folder name rules per target file system and device (architecture §5.2, §5.3). All functions
// are pure. The defaults per file system are the author's knowledge and marked "to verify" in the
// architecture document; device profiles can tighten them.
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace sv::exp {

enum class TargetFs { apfs, hfsPlus, exfat, fat32, ntfs, ext4 };
enum class Charset { unicode, ascii };

const char* targetFsName (TargetFs);
bool parseTargetFs (std::string_view, TargetFs&);

struct NameRules
{
    TargetFs fs = TargetFs::apfs;
    Charset charset = Charset::unicode;
    std::size_t maxNameUtf8Bytes = 255;   // 0 = no limit in this unit
    std::size_t maxNameUtf16Units = 0;
    std::size_t maxNameChars = 0;         // device display or name limit, in code points (after NFC)
    bool charLimitIncludesExtension = true;   // conservative default; a profile can say otherwise
    std::size_t maxPathUtf16Units = 0;    // whole relative path inside the export; 0 = none
    bool caseInsensitive = true;
    std::u32string forbidden;             // characters replaced
    bool stripTrailingDotsAndSpaces = false;
    bool windowsReservedNames = false;
    bool noLeadingDot = true;
    char replacement = '_';
    bool spacesToUnderscores = false;     // some devices handle spaces badly (profile option)

    /** Defaults for a file system. */
    static NameRules forFs (TargetFs);
};

/** Result of cleaning one name component. */
struct CleanName
{
    std::string text;                 // NFC UTF-8, never empty, never "." or ".."
    std::vector<std::string> notes;   // what was changed, for the plan's issues
};

/** Steps 2 to 4 of the name pipeline: NFC, transliteration (ascii charset), sanitising. */
CleanName sanitiseComponent (std::string_view utf8, const NameRules&);

/** Step 5: shorten `stem` (at code-point boundaries, keeping combining marks with their base) so that
 *  stem + suffix + extension fits every limit in `rules`. Returns stem + suffix + extension. `extension`
 *  includes its dot (or is empty). Never shortens the suffix or the extension; if they alone exceed the
 *  limit, returns them anyway and sets `fits` to false. */
std::string fitComponent (std::string_view stem, std::string_view suffix, std::string_view extension,
                          const NameRules&, bool* fits = nullptr);

/** True if `name` (a full component) is within every length limit of `rules`. */
bool componentFits (std::string_view name, const NameRules&);

/** Key under which two names are the same on the target: NFD, plus full case folding when the target
 *  is case-insensitive (conservative: architecture §5.3). */
std::string collisionKey (std::string_view name, const NameRules&);

/** True if Windows reads `component` (a file or folder name) as a device: CON, PRN, AUX, NUL, COM1 to COM9, LPT1 to
 *  LPT9, in any case, alone or before a first dot ("con.wav", "NUL.tar.gz"), with trailing spaces ignored. */
bool isWindowsDeviceName (std::string_view component);

/** Length of a relative path in UTF-16 units (the unit of Windows and FAT path limits). */
std::size_t pathUtf16Units (std::string_view relativePath);

} // namespace sv::exp
