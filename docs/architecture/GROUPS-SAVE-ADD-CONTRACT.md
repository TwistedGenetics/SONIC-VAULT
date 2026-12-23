# Shared contract: Groups, Save & Add, destinations, pack name (D-59)

Agreed by the lead before the streams write code. Base for all branches: `3e40c8d6` (the owner-tested build). What the person sees waits for the
owner's approval of the interactive proof of concept; everything below the GUI may go ahead. A change to this page goes through the lead.

## 1. What exists and is reused

`collection_nodes` (kinds group, folder, collection, smart_folder, song_project, pack_project; parent, colour, icon, collapsed, order),
`collection_items` (a reference to an original or a virtual sample), `icons` with PNG files kept by content hash in the app's data folder, the Organiser
(create, rename, move, copy, duplicate, remove, one undo step each, undo across restarts) and organisation backup. **No second database, no copies of
sample rows. Schema stays 14 unless a stream shows the lead that it cannot.** A migration, if any, is number 15 and the lead's.

## 2. Areas

| Area | Which nodes |
|---|---|
| Libraries | `libraries` and `folders`: the disk |
| Groups | every tree whose top node is a **group**. A group at the top is a **divider** |
| Collections | collections, smart folders, folders and song projects that are not below a divider; also every collection that is below one, named with its path, so that nothing the person made disappears from where it was |
| Pack Builder | pack projects, wherever they are |

- The area is derived from the tree (`areaOf(node)`), not stored: nothing to migrate, and the build `3e40c8d6` can still open the library.
- A divider holds folders and further dividers. **It holds no samples itself.** A drop on a divider offers a new folder inside it.
- Folders nest up to `maxDepth = 256` (was 16): SQLite cannot delete a chain of more than 1,000 levels; a quarter of that is kept.
- Nothing is made by itself: no example names, no default dividers.

## 3. Destinations

```
struct Destination { std::optional<NodeId> node; std::optional<NewFolder> create; };   // exactly one
struct NewFolder   { std::optional<NodeId> parent; std::vector<std::string> names; };   // each inside the one before; no parent: the first is a new divider, at least two names
struct DestinationRow { NodeId id; NodeKind kind; Area area; std::string name, pathText; bool holdsItems; std::optional<IconRef> icon; };
Result<std::vector<DestinationRow>> destinations (std::string_view search, std::size_t limit) const;
```

- In `sv_virtual` (Groups stream). Search matches any part of the path, words in any order, accents and case ignored. Smart folders are never offered.
- Recently used: at most 8 node uuids in `app_meta` (`recent_destinations`), newest first; a removed node drops out. The last one is preselected in the
  editor, and **nothing is ever added without a press of Save & Add**.

## 4. Save & Add (editor stream)

`saveAndAdd (recipe, sourceSampleId, name, Destination) -> { VirtualSampleRecord, itemId, NodeId }`

- Makes a **new, independent** virtual sample (`RecipeStore::create`, no `variation_of_id` link that changes anything), the folder if one is to be made,
  and the reference: **one transaction, one undo step**. All or nothing. Undo removes the reference and the folder, and puts the variation in Recently
  deleted; redo brings the same ones back.
- A recipe with a stage that cannot be rendered is refused by name. An untouched recipe adds the original's reference, not an empty variation, and says so.
- Name: prefilled from the variation or the source; the same name twice in one folder is allowed only with a number added, shown before saving.
- Save, Save As and Export Audio keep their meaning. Independent and linked: **Copy makes an independent copy (D-09), "Add linked reference" shares one**;
  a linked one says how many places use it.
- Opening: a variation opens with its recipe. An original opens as a new edit of the original (proposal, waits for the owner); its variations are offered by name.

## 5. Pack name and mixed packs (export stream)

- `ExportRequest` gets the pack name; folder or ZIP name = the name made safe for the target (existing name rules and limits), shown before the
  export; the manifest carries the name as typed. Prefill: pack project's name, else the collection's or folder's, else empty and asked for.
- An existing target is never replaced silently (as today). Cancel before the start leaves nothing.
- Originals are copied or converted by the profile, virtual samples rendered from their recipe with the variation's name. A missing source or a stage
  that cannot be rendered is a row in the check before the export, never a silent bypass.

## 6. Files and owners in this cycle

| Stream | Owns |
|---|---|
| Width | measurements, tests, evidence; `sv_dsp/StereoWidth`, `EditorHost` playback path if a fault is proven |
| Groups | `modules/sv_virtual/*`; later the Groups panel in new files `app/gui/GroupsPanel.*` |
| Editor | new `modules/sv_editor` Save & Add service; later the sheet in new files `app/gui/SaveAndAddSheet.*` |
| Export | `modules/sv_export/*`; later `ExportSheets.*` |
| Folders from Finder | `sv_library` registration rules (overlap, duplicates); later the Libraries part of `Panels.cpp` |
| Lead | this page, schema, `AppModel.*`, `Main.cpp` wiring, the proof of concept, integration |

## 7. Found while building (23 December 2026)

- **Going back to `3e40c8d6` with folders deeper than 16 levels:** the library opens and no row changes; that build cannot make or move folders into them, shows no
  path from level 18, and **cannot write its organisation backup** while they exist. For KNOWN-LIMITATIONS.md of the next build.
- `AppModel::buildOrganisationTree` takes 29 ms at 5,000 open nodes (a timing program with its loop, not the app); the lead replaces it by `areaTree` (4 to 5 ms)
  when the Groups panel is built.
- NewFolder is a list of names; without a parent the first is a new divider and at least two are needed.
- C4 becomes render/1.4: the source's established root travels in the render settings (SV-ENG-014).
- Program layout "automatic" (drum kit or multisample) is decided by the roots **before** the repitch, so that repitched drum hits stay a drum kit; zones, file and name
  use the moved root. The export window shows neither the layout nor a choice today: a visible line is proposed to the owner with the pack name.

## 8. Two halves, one bar (owner, 23 December 2026, 17:17 UTC; replaces the panel of version 2)

- **Upper half:** Libraries (left) and its samples (right). **Lower half:** Groups (left) and the samples of the folder chosen there (right). All four are in view at once;
  Groups is no longer a tab, and nothing in Groups closes or replaces Libraries or its samples.
- **One horizontal bar across both sides** shares the height between the halves; moving it on either side moves both. What does not fit scrolls, each of the
  four areas by itself. The width of the two folder lists is shared too. Sizes are kept across restarts.
- The samples of the lower half are the same component as the library's: selection, menu, double-click to edit, dragging, columns, export.
- **The info panel does not change** and follows the sample chosen last in either half. One selection at a time across the halves.
- Library folders are gone into and out of in the tree, by the folder buttons, the path and Up.
- Collections and Pack builder change only the upper samples; Libraries and Groups stay.
- **The Collections tab stays** (owner, 23 December 2026, 17:26 UTC). Merging it into Groups was considered and not taken; nothing is converted or moved.
- Groups can be closed to its heading; it opens by itself while something is dragged onto it, as closed dividers and folders do, and closes again.
- Dropping on the lower samples adds to the folder shown there.
- Large trees: only visible rows are drawn, the divider in view stays at the top, "Find in Groups". To be measured with 5,000 folders.
- While a sample is edited the two folder lists stay in view (approved with the mock-up, D-61).
