#pragma once
// Portable collections, .svcollection (doc 10 §5): one node of the organisation with everything inside
// it, taken to another library database or another computer. "Metadata only": the archive carries
// the tree, items, smart folder rules, icons, and a source reference for every sample (sample UUID,
// file name, size, content hash, audio hash, library and path, original path, and optionally the
// user's rating, favourite and notes), plus the records of virtual samples and their recipes. It never
// carries audio.
//
// Archive: a stored-only ZIP (Zip.h) with manifest.json (format, version, the SHA-256 and size of every
// other entry, and its own SHA-256 over canonical JSON), collection.json and icons/<sha256>.png.
// Reading checks the container, then the manifest's version (newer is refused first), its checksum,
// every entry's hash, and the content's structure, each refusal with a reason.
//
// Import adds a copy of the tree (new identities) under a chosen parent, as one undo step, matching
// every source by content hash, then audio hash, then library and path, then a unique file name and
// size. Unmatched samples are kept as pending items (with the proposed migration) or the import is
// refused unless the person accepts them, exactly as for C7. Virtual samples are matched by UUID only:
// creating virtual samples and recipes belongs to Stream C's recipe store, so an unknown one is kept
// pending (its recipe stays in the archive). User metadata in the archive is reported, not applied.
// Nothing is ever written inside a library.
#include "sv/virtual/Backup.h"
#include <filesystem>
#include <map>
#include <string>

namespace sv::virt {

inline constexpr const char* collectionFormat = "sonic-vault/collection";
inline constexpr const char* collectionContentFormat = "sonic-vault/collection-content";
inline constexpr int collectionMajor = 1, collectionMinor = 0;
inline constexpr const char* collectionExtension = ".svcollection";

struct CollectionExportOptions
{
    bool embedCustomIcons = true;
    std::filesystem::path iconFolder;
    bool includeUserMetadata = true;         // rating, favourite and notes of each source sample
    std::string createdBy = "Sonic Vault";
};

/** The archive bytes for root and everything inside it. */
Result<std::string> exportCollection (Organiser& organiser, NodeId root, const CollectionExportOptions& options);
/** Writes the archive atomically; refuses a destination inside a sample library. */
Result<void> writeCollectionFile (Organiser& organiser, NodeId root, const std::filesystem::path& file, const CollectionExportOptions& options);

struct CollectionSummary
{
    std::string version, createdAt, createdBy, rootName;
    NodeKind rootKind = NodeKind::folder;
    BackupSummary nodes;                      // node and item counts, depth (root at depth 1)
    int sources = 0, virtualSamples = 0, recipes = 0, withUserMetadata = 0;
};

struct VerifiedCollection
{
    json::Value document;                             // collection.json
    std::map<std::string, std::string> iconFiles;     // sha256 -> PNG bytes
    CollectionSummary summary;
};

Result<VerifiedCollection> readCollection (std::string_view archive);
Result<VerifiedCollection> readCollectionFile (const std::filesystem::path& file);

struct CollectionImportPlan
{
    VerifiedCollection collection;
    std::vector<ItemMatch> items;             // every item and pending item, in document order
    int byContent = 0, byAudio = 0, byPath = 0, changed = 0, byNameAndSize = 0, virtualSamples = 0, unresolved = 0;
    int linkedVirtual = 0;                    // matched virtual samples already used here: the import links to them (D-09)
    std::vector<std::string> warnings;
};
/** Matches every item against this database. Changes nothing. */
Result<CollectionImportPlan> planCollectionImport (Organiser& organiser, const VerifiedCollection& collection);

struct CollectionImportOptions
{
    std::optional<NodeId> parent;             // nothing = the top level
    std::optional<std::size_t> position;      // nothing = at the end
    bool acceptUnresolved = false;            // as RestoreOptions::acceptUnresolved
    std::filesystem::path iconFolder;
    png::Limits iconLimits;
};

/** A rating, favourite or note in the archive that differs from the person's own for the matched sample.
    Imported user metadata is never applied (Review 02, E-115: it must not silently overwrite existing
    user metadata); the dialogue lists these so the person sees that theirs were kept. */
struct UserMetadataDifference
{
    std::int64_t sampleId = 0;
    std::string field;                        // "rating", "favourite" or "notes"
    std::string yours, imported;              // as text; "" for none
};

struct CollectionImportReport
{
    NodeId root;
    int nodes = 0, items = 0, pending = 0, iconsStored = 0, userMetadataNotApplied = 0;
    std::vector<UserMetadataDifference> userMetadataDifferences;   // one per sample and field, in item order
    std::vector<ItemMatch> unresolved;
    std::vector<std::string> warnings;
};
Result<CollectionImportReport> importCollection (Organiser& organiser, const CollectionImportPlan& plan, const CollectionImportOptions& options);

} // namespace sv::virt
