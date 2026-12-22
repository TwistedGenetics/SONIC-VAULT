#pragma once
// The pack builder's model, without any screen (D-51 §2; owner question F-13: the screens are proposals
// until approved). Three pure, deterministic parts:
//  - pack details (`pack-details/1.0`): the pack's metadata and naming template as one document that can be
//    checked and stored as JSON. Where it is stored is not decided here (no schema change).
//  - naming-template editing: what a template editor shows. The tokens of naming-template/1.0 with their
//    meaning, and a preview of the names a template gives for some items under a target's name rules.
//    The names an export really writes come from the planner (planExport); the preview uses the same
//    template, sanitising and length fitting, and reports clashes instead of resolving them.
//  - pitched variations (`pack-variations/1.0`): from one source sound, the list of notes to make and the
//    name of each. Making the recipes needs sv_recipe and is in ExportService.h (variationRecipe).
#include "sv/export/Errors.h"
#include "sv/export/NameRules.h"
#include "sv/export/NamingTemplate.h"
#include "sv/export/Planner.h"

#include <string>
#include <string_view>
#include <vector>

namespace sv::exp {

// ---- pack details -------------------------------------------------------------------------------------------

inline constexpr const char* packDetailsVersion = "pack-details/1.0";

struct PackDetails
{
    PackMetadata pack;
    std::string fileTemplate = "{name}";
    bool operator== (const PackDetails& o) const
    {
        return pack.name == o.pack.name && pack.shortName == o.pack.shortName && pack.manufacturer == o.pack.manufacturer
            && pack.version == o.pack.version && pack.description == o.pack.description && pack.genre == o.pack.genre
            && fileTemplate == o.fileTemplate;
    }
};

struct DetailIssue
{
    enum class Severity { warning, error };
    Severity severity = Severity::error;
    std::string field;     // "name", "short_name", "manufacturer", "version", "description", "genre", "file_template"
    std::string code;      // lower-kebab-case, stable
    std::string message;   // for people
};

inline constexpr std::size_t packNameMaxChars = 120;
inline constexpr std::size_t packShortNameMaxChars = 16;
inline constexpr std::size_t packDescriptionMaxChars = 2000;

/** Checks the details. Errors: a control character in any field; a field over its length; a version that is
 *  not one to three numbers separated by dots; a template that does not parse. Warnings: an empty name (the
 *  export then uses the project's), a short name the target's name rules would change. Never changes them. */
std::vector<DetailIssue> checkPackDetails (const PackDetails&, const NameRules& rules);
bool hasErrors (const std::vector<DetailIssue>&);

/** Canonical JSON of the details, and back. Reading refuses another format, a missing or mistyped member
 *  (missing data is an error, never a default) and anything that is not an object. */
std::string packDetailsToJson (const PackDetails&);
Result<PackDetails> packDetailsFromJson (std::string_view json);

/** The details applied to export settings: the metadata and the template; nothing else is touched. */
ExportSettings withPackDetails (ExportSettings base, const PackDetails&);

// ---- naming-template editing --------------------------------------------------------------------------------

struct TokenInfo
{
    std::string token;                 // as written between braces
    TemplateValue::Kind kind = TemplateValue::Kind::text;
    std::string meaning;               // one line, for people
    std::string example;               // a field using it, for example "{n:03}"
};

/** Every token of naming-template/1.0, in the order an editor offers them. Agrees with NamingTemplate::tokens(). */
const std::vector<TokenInfo>& templateTokens();

struct PreviewItem
{
    TemplateValues values;
    std::string extension = ".wav";    // with its dot
};

struct PreviewName
{
    std::string rendered;              // the template's text, before the target's rules
    std::string fileName;              // cleaned and fitted for the target, with the extension
    std::vector<std::string> missing;  // tokens without a value
    std::vector<std::string> notes;    // what the target's rules changed
    bool fits = true;                  // within the target's length limits
    std::size_t clashes = 0;           // other names in the list that are the same name on the target
};

/** The names `templateText` gives for `items` on a target with `rules`. An unparsable template is an error
 *  (invalid_template, with the position). Clashes are counted with the target's own comparison (collisionKey);
 *  the planner resolves them when the export is planned. */
Result<std::vector<PreviewName>> previewNames (std::string_view templateText, const std::vector<PreviewItem>& items,
                                               const NameRules& rules, const TemplateOptions& options = {});

// ---- pitched variations -------------------------------------------------------------------------------------

inline constexpr const char* packVariationsVersion = "pack-variations/1.0";
inline constexpr int variationMaxSemitones = 48;      // the recipe's own limit for transpose_semitones (doc 09)
inline constexpr std::size_t variationMaxCount = 128;

struct VariationSpec
{
    enum class Steps { chromatic, scale, pick };
    int sourceRootMidi = 60;               // the note the source sound plays
    int lowMidi = 48, highMidi = 72;       // chromatic and scale: the range, both ends included
    Steps steps = Steps::chromatic;
    std::vector<int> pitchClasses;         // scale: pitch classes kept, 0 = C ... 11 = B
    std::vector<int> notes;                // pick: the MIDI notes wanted
    bool includeSource = true;             // false: the source's own note is left out
    bool keepLength = false;               // false: repitch (length changes); true: pitch shift (length kept)
    std::string nameTemplate = "{name}_{root}";   // tokens: name, root, root_midi, n, count
};

struct Variation
{
    int midi = 60;
    int semitones = 0;                     // from the source's root
    std::string name;                      // the virtual sample's name
};

/** The variations of `sourceName`, lowest note first. Errors (invalid_argument unless said): a note outside
 *  0..127; a range the wrong way round; a scale without pitch classes or a pick without notes; a note further
 *  than variationMaxSemitones from the source; more than variationMaxCount; nothing to make; a name template
 *  that does not parse (invalid_template) or uses another token; two variations with the same name
 *  (name_collision). Notes asked for twice are made once. */
Result<std::vector<Variation>> planVariations (std::string_view sourceName, const VariationSpec&, const TemplateOptions& = {});

} // namespace sv::exp
