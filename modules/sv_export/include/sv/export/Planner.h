#pragma once
// Export planner (architecture §3): turns a collection tree (C3, through the CollectionStore port) into a
// target folder hierarchy, file names and per-item methods. Pure and deterministic: no I/O, no clock.
#include "sv/export/NameRules.h"
#include "sv/export/NamingTemplate.h"
#include "sv/export/Ports.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace sv::exp {

/** The manifest's file name at the export root; the planner keeps it free. */
inline constexpr const char* manifestFileName = "sonic-vault-manifest.json";
inline constexpr const char* manifestVersion = "export-manifest/1.1";   // schema: modules/sv_export/schema/export-manifest.schema.json

struct AudioTarget
{
    enum class Mode { keepOriginal, convert };
    Mode mode = Mode::keepOriginal;
    std::string container = "wav";                // output container of renders
    std::vector<std::string> acceptedContainers;   // originals copied as they are if in this list (empty: `container` only)
    double sampleRate = 0;                         // 0 = keep the source's
    int bitDepth = 0;                              // 0 = keep
    bool floatOutput = false;
    int channels = 0;                              // 0 = keep
    std::string ditherMode = "tpdf";
};

enum class Hierarchy { tree, flat, sections };
/** How many folders a pack can have one inside the other, below its own (D-63). Groups goes deeper (virt::maxDepth, 256): a plan that would
 *  write a file deeper is refused and names the folder; Hierarchy::flat writes it, as it makes no folders. */
inline constexpr int maxPackFolders = 64;
inline constexpr const char* tooDeepIssueCode = "too-deep";
inline constexpr const char* writtenOnceIssueCode = "written-once";       // a further place of a sample, not written again
inline constexpr const char* emptyFolderIssueCode = "empty-folder";       // folders not written because they are empty
/** Where the manifest goes: inside the pack (default), beside it (devices that list every file), or not
 *  written (the job report still holds it). */
enum class ManifestPlacement { inside, beside, none };
const char* manifestPlacementName (ManifestPlacement);
enum class CollisionPolicy { suffix, skip, fail };

const char* hierarchyName (Hierarchy);
const char* collisionPolicyName (CollisionPolicy);

struct PackMetadata
{
    std::string name;            // also the export's root folder (or ZIP) name; empty: the root node's name
    std::string shortName;
    std::string manufacturer;
    std::string version;
    std::string description;
    std::string genre;
};

struct ExportSettings
{
    PackMetadata pack;
    std::string fileTemplate = "{name}";
    NameRules rules = NameRules::forFs (TargetFs::apfs);
    TemplateOptions templateOptions;
    Hierarchy hierarchy = Hierarchy::tree;
    bool keepEmptyFolders = false;
    /** D-63 (R06-04): with Hierarchy::flat, a sample that is in several folders is written once: the same original, or the same edited sample
     *  at the same recipe. Never by sound or by name, and never two edited samples. Off by default; the other layouts ignore it. */
    bool identicalOnce = false;
    CollisionPolicy collisions = CollisionPolicy::suffix;
    std::string collisionSeparator = "_";
    bool strictTemplate = false;   // a missing token value is an error instead of a warning
    AudioTarget audio;
    ManifestPlacement manifest = ManifestPlacement::inside;
    std::vector<std::string> programFormats;   // programs written with the export: "sfz", "dspreset"
    std::string profileId;         // device profile used, if any (schema/export-profiles)
    std::string profileVersion;
};

struct PlannedItem
{
    enum class Method { copy, render };
    std::size_t index = 0;                  // position in the export (0-based)
    ItemInfo info;                          // snapshot pinned at plan time
    std::vector<std::string> nodePath;      // names of the nodes from the root's child to the item's node
    std::string folder;                     // relative output folder, '/'-separated, may be empty
    std::string fileName;
    std::string relativePath;               // folder + '/' + fileName (relative to the export root)
    Method method = Method::copy;
    int outputChannels = 0;
    bool skipped = false;
    std::string skipReason;
    std::optional<std::size_t> sameAs;      // skipped because this item is the same sample and is written (identicalOnce)
    std::vector<std::string> notes;         // name changes, conversions
    std::uint64_t estimatedBytes = 0;
};

struct PlanIssue
{
    enum class Severity { warning, error };
    Severity severity = Severity::warning;
    std::string code;                       // e.g. missing-value, name-changed, collision, path-too-long, source-offline
    std::string detail;
    std::optional<std::size_t> item;
    std::string technical = {};             // the technical text, when `detail` says it in plain words (for logs)
};

struct ExportPlan
{
    std::string rootName;                   // sanitised export root (folder name, or ZIP name without .zip)
    std::vector<std::string> folders;       // relative folders to create, parents first
    std::vector<PlannedItem> items;
    std::vector<PlanIssue> issues;
    ExportSettings settings;
    std::uint64_t estimatedBytes = 0;
    std::size_t emptyFolders = 0;           // folders of the tree that are not written because no file goes into them (D-62)
    std::vector<std::string> emptyFolderNames;   // those folders, '/'-separated, as they are called in the tree (D-63)
    bool hasErrors() const;
};

/** A pack's name made safe for the target: the name rules, then shortened so that the folder and the archive
 *  (name + ".zip") can share it. The planner and the preview of the name both use this, so they cannot differ. */
struct PackRootName
{
    std::string text;                       // the folder's name, and the archive's without ".zip"
    std::vector<std::string> notes;         // what was changed, for people
    bool nothingLeft = false;               // no character of the name could be used (text is then "untitled")
    bool fits = true;                       // false: the target's limits leave no room for a name
};
PackRootName packRootName (std::string_view name, const NameRules&);

Result<ExportPlan> planExport (const CollectionStore&, const ItemCatalogue&, NodeId root, const ExportSettings&);

/** The format an item is written in. Copies keep the source's container, rate, depth, channels and
 *  metadata unchanged; only a render (a virtual sample, or an original the target explicitly requires
 *  converted) takes the target's values, each left at 0 meaning "keep the source's". */
struct OutputFormat
{
    std::string container;
    double sampleRate = 0;
    int bitDepth = 0;
    bool isFloat = false;
    int channels = 0;
    std::string dither;   // what is applied to this file: the target's mode where reducesWordLength(), "none" otherwise
};
OutputFormat outputFormatFor (const PlannedItem&, const AudioTarget&);

/** The word length a new file gets when it keeps its source's and that cannot be written (D-59, lead 23 December): the
 *  next longer one that can, so nothing of the source is lost: 16 for up to 16 bits (8-bit sampler sounds), 24 for up
 *  to 24. A source without a word length of its own (MP3, OGG, ADPCM: 0) gives 24. What can be written stays. Never
 *  used for a copy, nor where the target states a word length. */
int writableWordLength (int sourceBits, bool isFloat);
/** "8-bit source, written as 16-bit", "MP3 source, written as 24-bit"; empty when the rule above changed nothing. */
std::string wordLengthNote (const PlannedItem&, const AudioTarget&);
inline constexpr const char* wordLengthIssueCode = "word-length-chosen";   // the manifest's issue of such an item

/** True when writing this item in `f` quantises sample values that are not already on `f`'s integer steps
 *  (dither policy, D-55, proposed): never for a copy or float output; always for a virtual sample (its
 *  render is float64), a float, lossy or longer-than-24-bit source, a sample-rate or channel change, and
 *  a shorter word. False for the same samples at the same or a longer word (16 -> 24, WAV <-> AIFF/FLAC),
 *  which the renderer writes exactly. Dither is applied only where this is true, by the last step. */
bool reducesWordLength (const PlannedItem&, const OutputFormat&);

} // namespace sv::exp
