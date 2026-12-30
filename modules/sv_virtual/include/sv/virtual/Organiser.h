#pragma once
// The organisation model (Stream B): groups and subgroups, nested folders, collections, smart folders,
// saved searches, song and pack project shells; colours, icons, collapsed state and user order; items
// (references to original or virtual samples). Built on schema 1's collection_nodes, collection_items
// and saved_queries and schema 2's icons; the proposed organisation migration
// (schema/proposed/B-organisation.sql) adds the 'collection' kind, an order for saved searches and
// pending items, and is detected at run time (Capabilities).
//
// Rules:
//  * Nothing here reads, writes, moves or deletes an audio file. Deleting a node removes the node, its
//    descendants and their references only.
//  * Every change is one transaction and one undo step (ChangeSet). The step is written to the
//    app-wide undo journal (schema 1's command_journal, command "organisation.change") in the same
//    transaction, so undo and redo work across sessions and across Organiser instances on one
//    database. undo()/redo() refuse, changing nothing, if the rows were changed by something else in
//    the meantime.
//  * A node can never be moved into itself or a descendant; nesting is limited to maxDepth levels.
//  * Kind rules: groups sit at the top level or in a group; collections and smart folders have no child
//    nodes; items go in folders, collections and song or pack projects, never in a group or smart folder.
//
// Not thread-safe: one Organiser per database connection, used from one thread at a time.
#include "sv/virtual/ChangeSet.h"
#include "sv/virtual/CollectionStore.h"
#include "sv/virtual/Result.h"
#include "sv/virtual/VirtualSamples.h"
#include "sv/search/SmartQuery.h"
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sv::db { class Database; class Statement; }

namespace sv::virt {

/** Deepest nesting: a top-level node is at depth 1. Not a limit anyone should meet; it bounds what a damaged file or
    database can cost. SQLite removes a folder with everything in it one level inside the other and stops at 1,000 levels
    (SQLITE_MAX_TRIGGER_DEPTH), so a tree deeper than that could not be deleted; a quarter of it is kept as the limit (D-59).
    No code here calls itself for each level. The build 3e40c8d6 and earlier stop at 16. */
inline constexpr int maxDepth = 256;
inline constexpr std::size_t maxNameLength = 200;
inline constexpr std::size_t maxDescriptionLength = 4000;
/** Undo steps kept in the journal (the same bound as the Phase 1 metadata undo, E-49); older steps are
    removed from the journal when new ones are recorded. */
inline constexpr std::size_t undoLimit = 200;
/** Undo storage is also bounded by bytes (Review 02, E-115). Retention:
    - the organisation steps in the journal hold at most undoJournalByteLimit bytes of change sets
      (payload_json) as well as at most undoLimit steps; the oldest steps go first when either is passed;
    - a single step whose change set is larger than undoStepByteLimit (for example replacing a very large
      organisation from a backup) is applied without an undo step, and the older organisation steps are
      dropped with it, so Undo never skips over a change it cannot undo. Such a restore stays recoverable
      from the safety backup that replacing always writes first (Backup.h); lastStepUndoable() tells the
      interface whether to say "Undo undoes this". */
inline constexpr std::size_t undoJournalByteLimit = 64u * 1024u * 1024u;
inline constexpr std::size_t undoStepByteLimit = 16u * 1024u * 1024u;
/** command_journal.command for organisation change sets. */
inline constexpr const char* journalCommand = "organisation.change";

/** How a node is named to people where its place in the sidebar is not visible: pickers ("Move to",
    "Put it in"), menus and search results (Review 02, E-115: duplicate sibling names). The identity is
    the node's UUID; names beside each other may repeat. */
struct NodeLabel
{
    std::string uuid;               // the identity (stable across backup and restore)
    std::string name;               // as the person typed it
    /** "(2)" when other nodes beside this one (same parent) have the same name, ignoring case (ASCII
        letters) and surrounding spaces: its place among them in sidebar order, counted from 1. Empty
        when the name is unique there. */
    std::string qualifier;
    /** The containing nodes, top level first, each as display() shows it. */
    std::vector<std::string> path;
    std::string display() const { return qualifier.empty() ? name : name + " " + qualifier; }
    /** "My projects › Dark Jungle Track 001 › Drums" (empty at the top level). */
    std::string pathText() const;
};

/** What the database's schema supports (the proposed organisation migration adds the last three). */
struct Capabilities
{
    bool collectionKind = false;      // collection_nodes.kind accepts 'collection'
    bool savedSearchOrder = false;    // saved_queries.sort_key
    bool pendingItems = false;        // collection_pending_items
};
Capabilities probeCapabilities (db::Database& db);

/** Whether a node of kind child may be placed under parent (no parent = the top level). */
bool childAllowed (std::optional<NodeKind> parent, NodeKind child);
/** Whether a node of this kind holds items of its own. */
bool holdsItems (NodeKind k);
/** "#RRGGBB" (upper case) from "#rrggbb" or "#RRGGBB"; nothing for anything else. */
std::optional<std::string> normaliseColour (std::string_view colour);
/** Built-in icon keys: "ui.", "category." or "genre." followed by lower-case words, digits, dots and dashes. */
bool validBuiltinIconKey (std::string_view key);

struct ItemInfo
{
    std::int64_t itemId = 0;
    NodeId node;
    ItemRef ref;
    std::string sortKey;
    std::optional<std::string> displayName;
    std::string addedAt;
    /** Virtual samples: how many items, in all folders, reference the same virtual sample (D-09: more
        than 1 = a linked reference, shown with the link badge). Always 1 for original samples. */
    int links = 1;
};

struct PendingItem
{
    std::int64_t id = 0;
    NodeId node;
    std::string sortKey;
    std::string referenceJson;     // the item as it was in the backup
    std::string reason;
};

struct SavedSearch
{
    std::int64_t id = 0;
    std::string name;
    search::SmartQuery query;
    std::string sortKey;           // empty without the proposed migration (then ordered by name)
};

struct NewNode
{
    NodeKind kind = NodeKind::folder;
    std::string name;
    std::optional<NodeId> parent;
    std::optional<std::size_t> position;       // index among the new siblings; nothing = at the end
    std::optional<std::string> colour;
    std::optional<std::int64_t> iconId;
    std::optional<std::string> description;
    std::optional<double> tempoBpm;            // song projects
    std::optional<std::string> keyText;
};

struct AddItemsReport
{
    std::vector<std::int64_t> added;           // new collection_items ids, in order
    std::vector<ItemRef> alreadyPresent;       // skipped: the node already holds them
};

class Organiser
{
public:
    explicit Organiser (db::Database& database);
    const Capabilities& capabilities() const { return caps; }
    db::Database& database() const { return db; }

    // ---- reading ------------------------------------------------------------------------------------
    Result<NodeInfo> node (NodeId id) const;
    Result<std::vector<NodeId>> children (std::optional<NodeId> parent) const;
    /** 1 for a top-level node. */
    Result<int> depth (NodeId id) const;
    /** The node's label for pickers, menus and search results (see NodeLabel). */
    Result<NodeLabel> label (NodeId id) const;
    Result<std::vector<ItemInfo>> items (NodeId id) const;
    Result<std::vector<PendingItem>> pendingItems (NodeId id) const;
    Result<search::SmartQuery> smartQuery (NodeId id) const;
    Result<std::vector<SavedSearch>> savedSearches() const;
    std::optional<NodeId> findByUuid (std::string_view uuid) const;

    // ---- nodes --------------------------------------------------------------------------------------
    Result<NodeId> create (const NewNode& n);
    Result<void> rename (NodeId id, std::string_view name);
    /** D-62: the name a person types for a node just made belongs to making it: the name goes into the step that
        made the node, so that one Undo takes both back. Once, for the node made last, and only while that step is the one undo() would
        revert and nothing can be redone; else an ordinary rename, a step of its own. Through UndoSession::nameNew where there are other
        steps than the organisation's: only it knows whether one of those came between. */
    Result<void> nameNew (NodeId id, std::string_view name);
    Result<void> setDescription (NodeId id, std::optional<std::string> description);
    Result<void> setColour (NodeId id, std::optional<std::string> colour);
    Result<void> setIcon (NodeId id, std::optional<std::int64_t> iconId);
    // ---- collapsed state: the single entry point for the sidebar ------------------------------------
    // Groups, folders, projects and library folders all go through these, so collapse state has one
    // writer and one undo policy. Collapsing and expanding stay OUT of the editing undo history (owner
    // decision D-39; Review 02): plain writes that neither add an undo step nor clear the redo steps.
    // setCollapseUndoable (true) makes each one an undo step instead (kept for tests and a possible setting).
    Result<void> setCollapsed (NodeId id, bool collapsed);
    /** The node and every node inside it. */
    Result<void> setCollapsedRecursive (NodeId id, bool collapsed);
    /** A folder of a library's physical tree (Phase 1 folders.collapsed). */
    Result<void> setFolderCollapsed (std::int64_t folderId, bool collapsed);
    /** A library's own row in the sidebar (the root folder's collapsed state, as Phase 1 stores it). */
    Result<void> setLibraryCollapsed (std::int64_t libraryId, bool collapsed);
    /** A sidebar row, as the interface sees it, for toggling its collapsed state. */
    struct CollapseTarget { enum class Kind { node, folder, library } kind = Kind::node; std::int64_t id = 0; };
    /** Flips the row's collapsed state through the entry points above; returns the new state. */
    Result<bool> toggleCollapsed (CollapseTarget target);
    Result<bool> folderCollapsed (std::int64_t folderId) const;
    Result<bool> libraryCollapsed (std::int64_t libraryId) const;
    void setCollapseUndoable (bool undoable) { collapseUndoable = undoable; }
    /** The byte bounds of the undo history (see undoJournalByteLimit); a step bound larger than the total
        bound is lowered to it. For tests and for a future setting. */
    void setUndoByteLimits (std::size_t journalBytes, std::size_t stepBytes)
    {
        journalByteLimit = journalBytes;
        stepByteLimit = stepBytes < journalBytes ? stepBytes : journalBytes;
    }
    /** Whether the most recent operation that changed something can be undone: false when its change set
        was larger than the step bound and was therefore not kept (see undoJournalByteLimit). */
    bool lastStepUndoable() const { return lastUndoable; }
    bool collapseIsUndoable() const { return collapseUndoable; }
    /** Nest and reorder: moves the node (with everything inside it) under parent so that it becomes the
        child at index position (nothing, or past the end = last). */
    Result<void> move (NodeId id, std::optional<NodeId> parent, std::optional<std::size_t> position);
    /** Deletes the node, its descendants and their references. Never touches audio. The virtual samples that only
        these references used move to Recently deleted in the same step (doc 10 §2; VirtualSamples.h), except a
        slice its marker still points at. */
    Result<void> remove (NodeId id);
    /** Deep copy next to the original: nodes, items, smart queries; new UUIDs. Virtual samples are
        copied independently by default (D-09; references between items inside the copy stay shared),
        or referenced (linked) when asked. Doc 10 says "referenced, not cloned"; D-09 is followed here
        and the difference is reported for the lead. */
    Result<NodeId> duplicate (NodeId id, VirtualCopy virtualSamples = VirtualCopy::independent);

    /** The icons row for a built-in icon key, created when first used. */
    Result<std::int64_t> builtinIcon (std::string_view key);

    // ---- items --------------------------------------------------------------------------------------
    /** Adds references at position (nothing = the end). Items the node already holds are skipped and
        reported. Samples and virtual samples must exist. */
    Result<AddItemsReport> addItems (NodeId node, const std::vector<ItemRef>& refs, std::optional<std::size_t> position = {});
    Result<void> removeItems (const std::vector<std::int64_t>& itemIds);
    /** Removes references from a restored backup that were never matched (collection_pending_items): the
        person's decision for a reference that stays unmatched (Backup.h, resolvePending). One undo step. */
    Result<void> removePendingItems (const std::vector<std::int64_t>& pendingIds);
    /** Moves (or with copy, copies) items into target, in the order given, so that the first one becomes
        the target's item at index position (nothing = at the end). Items the target already holds are
        not duplicated (a move then just takes them out of their source). */
    Result<void> moveItems (const std::vector<std::int64_t>& itemIds, NodeId target, std::optional<std::size_t> position, bool copy = false,
                            VirtualCopy virtualSamples = VirtualCopy::independent);
    /** D-09 "convert to independent": the item, a reference to a virtual sample that other items also
        reference (linked), is given its own independent copy (through the copier); the other places keep the
        original. One undo step. not_allowed when the item is not a linked virtual sample. */
    Result<void> makeIndependent (std::int64_t itemId);
    /** How many items reference the virtual sample (0 = none). */
    Result<int> virtualReferences (std::int64_t virtualId) const;
    /** Stream C's recipe store, for independent copies (D-09). Without it, copying a virtual sample
        independently is refused with a reason and nothing changes; linked references still work. */
    void setVirtualSampleCopier (VirtualSampleCopier* copier) { virtualCopier = copier; }
    Result<void> setItemDisplayName (std::int64_t itemId, std::optional<std::string> name);

    // ---- smart folders and saved searches ------------------------------------------------------------
    Result<NodeId> createSmartFolder (std::string_view name, std::optional<NodeId> parent, const search::SmartQuery& q,
                                      std::optional<std::size_t> position = {});
    Result<void> setSmartQuery (NodeId id, const search::SmartQuery& q);
    Result<std::int64_t> saveSearch (std::string_view name, const search::SmartQuery& q, std::optional<std::size_t> position = {});
    Result<void> renameSavedSearch (std::int64_t id, std::string_view name);
    Result<void> setSavedSearchQuery (std::int64_t id, const search::SmartQuery& q);
    /** Makes the saved search the one at index position. Needs the proposed migration (saved_queries.sort_key). */
    Result<void> moveSavedSearch (std::int64_t id, std::size_t position);
    Result<void> deleteSavedSearch (std::int64_t id);

    // ---- undo (persistent: command_journal) ----------------------------------------------------------
    bool canUndo() const;
    bool canRedo() const;
    std::string undoLabel() const;
    std::string redoLabel() const;
    /** Steps that can be undone, oldest first (at most undoLimit). */
    std::size_t undoCount() const;
    Result<void> undo();
    Result<void> redo();
    /** The step undo() would revert. */
    Result<ChangeSet> lastChange() const;
    /** Removes the step undo() would revert from the history without applying it, for a step that can
        no longer be undone (its rows were changed elsewhere). Nothing else changes. */
    Result<void> discardLastUndo();
    /** command_journal ids of the step undo() would revert and the step redo() would reapply. */
    std::optional<std::int64_t> undoTopId() const;
    /** The change set of one step of the journal, done or undone. */
    Result<ChangeSet> step (std::int64_t journalId) const;
    std::optional<std::int64_t> redoTopId() const;
    /** Drops every redoable organisation step (a newer change of another kind ends the redo history). */
    Result<void> clearRedo();
    /** This instance's session id, written with every step it records. */
    const std::string& session() const { return sessionUuid; }

    /** Runs fn in one transaction recorded as one undo step (for restore and import in this module).
        An error from fn rolls everything back and records nothing. Inside batch(), it joins the batch's step. */
    Result<void> record (std::string label, const std::function<Result<void> (ChangeRecorder&)>& fn);
    /** Runs fn, which calls operations of this Organiser, as ONE undo step named `label`: for example
        editing a smart folder's name, rules, place and colour (screen 05), or placing an ⌥-dragged copy
        (screen 04). Each operation inside records into the batch instead of its own step. An error returned by
        fn rolls everything back and records nothing; an operation that fails inside is rolled back alone
        (its own savepoint), and fn decides whether to go on. A batch inside a batch joins the outer one. */
    Result<void> batch (std::string label, const std::function<Result<void>()>& fn);
    /** A node, folder or virtual sample name: 1 to maxNameLength characters of valid UTF-8, not only spaces.
        invalid_argument with the reason otherwise. */
    Result<void> checkName (std::string_view name) const;
    /** Inside record(): a sort key for a new node at position under parent (rebalancing siblings when
        needed, recorded in rec). For operations in this module. */
    Result<std::string> sortKeyAt (std::optional<NodeId> parent, std::optional<std::size_t> position, ChangeRecorder& rec)
    { return keyForPosition (parent, position, std::nullopt, rec); }

private:
    Result<NodeInfo> nodeUnchecked (NodeId id) const;
    Result<std::string> keyForPosition (std::optional<NodeId> parent, std::optional<std::size_t> position, std::optional<NodeId> moving, ChangeRecorder& rec);
    Result<std::string> itemKeyForPosition (NodeId node, std::optional<std::size_t> position, const std::vector<std::int64_t>& moving, ChangeRecorder& rec);
    Result<int> subtreeHeight (NodeId id) const;
    Result<void> updateNode (NodeId id, std::string label, const std::function<void (db::Statement&)>& bind, const char* setSql);

    db::Database& db;
    Result<void> writeCollapsed (const char* table, const std::vector<std::int64_t>& ids, bool collapsed, std::string label);

    Result<std::int64_t> copyVirtual (ChangeRecorder& rec, std::int64_t virtualId);

    Capabilities caps;
    std::string sessionUuid;
    VirtualSampleCopier* virtualCopier = nullptr;
    bool collapseUndoable = false;   // D4: see setCollapsed
    std::size_t journalByteLimit = undoJournalByteLimit, stepByteLimit = undoStepByteLimit;
    bool lastUndoable = true;
    ChangeRecorder* batchRecorder = nullptr;   // set while batch() runs
    std::optional<NodeId> unnamed;             // made by the last change here, its name not typed yet (nameNew)
};

} // namespace sv::virt
