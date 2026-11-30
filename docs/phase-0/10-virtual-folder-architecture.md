# 10 — Virtual sample and virtual folder architecture

## 1. Three kinds of thing the user can put in a folder

| Kind | What it is | Audio | Created by |
|---|---|---|---|
| **Original reference** | A pointer to a file in a registered library | The file itself, read-only | Dragging a sample from the browser into a folder |
| **Virtual sample** | Source sample + recipe (+ name, rating, notes, label/tag overrides) | Rendered on demand | Dragging the editor's virtual-WAV tile into a folder; "Save as variation"; batch pitched variations |
| **Smart folder** | A saved query | The query's results, live | "Save search as smart folder" |

```mermaid
flowchart LR
  subgraph DB
    SF["sample_files #1<br/>Dark_Jungle_Reese_Bass_F#_174.wav"]
    R1["recipe 6da9… (F#)"]; R2["recipe 3615… (F)"]; R3["recipe 19c9… (G)"]; R4["recipe 6ece… (distorted)"]
    V1["virtual Reese_Fsharp"]; V2["virtual Reese_F"]; V3["virtual Reese_G"]; V4["virtual Reese_Distorted"]
    N1["Sample Pack Projects / TG Jungle Vol. 1 / Reese Bass"]
    N2["My Projects / Dark Jungle Track 001 / Bass"]
  end
  V1 --> R1 & SF
  V2 --> R2 & SF
  V3 --> R3 & SF
  V4 --> R4 & SF
  N1 -- items --> V1 & V2 & V3 & V4
  N2 -- items --> SF
  N2 -- items --> V4
```

## 2. Operations and their exact effect

| Operation | Database effect | Audio effect |
|---|---|---|
| Drag original → folder | `collection_items(original, sample_id)` | none |
| Drag editor tile → folder | new `recipes` row (if hash is new), new `virtual_samples` row, `collection_items(virtual)` | none |
| Drag items between folders | move = update `node_id` + `sort_key`; Option-drag = copy item rows | none |
| **Copy a virtual sample to another collection** (A-01) | default: second `collection_items` row pointing at the *same* virtual sample (shown with a link badge and a "used in 2 places" count); "Duplicate as independent copy": new `virtual_samples` row with the same recipe hash | none |
| Edit a virtual sample referenced in > 1 place | editor asks: *update everywhere* (new recipe on the same virtual sample) or *save as new variation here* (new virtual sample, the item in this folder re-points to it) | none |
| Reopen in editor | load recipe → restore editor state exactly; UI state from the virtual sample's side record | none |
| Save | new recipe row; `virtual_samples.recipe_id` updated; previous recipe appended to `virtual_recipe_history` | none |
| Reorder | rewrite one `sort_key` (fractional indexing) | none |
| Rename / colour / describe folder | update `collection_nodes` | none |
| Duplicate collection | deep copy of nodes and items; virtual samples referenced, not cloned (Option = clone virtual samples too) | none |
| Delete virtual folder | node + descendants + their items removed (cascade). Virtual samples are not deleted: any that are no longer referenced anywhere move to **Recently deleted** (`trashed_at`) for 30 days | **never touches audio files** |
| Delete virtual sample | `trashed_at` set; restorable; items hidden | none |
| Physical delete of an original (file menu, §22) | separate command with impact report (virtual samples, collections, packs affected); file goes to macOS Trash; row status `trashed`; dependants shown as "source missing" | moves file to Trash |

All of the above are commands in the undo journal.

## 3. Rendering only when needed
A virtual sample is rendered only for: playback that cannot be done in real time (preview cache), export, drag-out to another application, and pack QA. Renders are cached by key `hash(source audio_hash, recipe hash, render_version, output format)`; any change to one of those produces a new key, so a stale render can never be played or exported by mistake.

| Render purpose | Location | Lifetime |
|---|---|---|
| Preview (heavy recipes) | cache `Previews/` | LRU within the cache budget |
| Drag-out to a DAW | user-visible `~/Music/Sonic Vault/Rendered/` (configurable) | **pinned** — kept until the user runs "Clean up renders", which lists each file and where it was dragged (B-04) |
| Export | the chosen destination | user's files |

## 4. Song projects and pack projects
- **Song project** = folder with tempo, key and notes; its tempo drives BPM-synced audition when you browse inside it.
- **Pack project** = folder with a `pack_projects` row: name, manufacturer, version, description, genre, artwork, naming template, numbering, export settings (§18). Its sub-folders are the pack's category folders. The builder can generate pitched variations in bulk: one recipe × a note range (e.g. C1–C3 chromatic) → N virtual samples whose recipes differ only in `target_note`/`transpose_semitones`.

## 5. Portability (§28)
- **Portable collection export** (`.svcollection`, a ZIP): JSON of the node tree, items, virtual samples, recipes, user metadata, and *source references* (UUID, filename, size, audio hash, original path). Importing on another machine relinks sources by audio hash/size/name, reporting anything not found.
- **Self-contained project archive**: the same plus the source audio files (explicit option; size shown first).
- Both are clearly labelled "metadata only" vs. "includes audio" in the UI.

## 6. Missing sources
If a source goes offline, its virtual samples stay listed with an "offline" badge; audition and export are disabled for them with the reason; recipes are untouched. When the drive returns, everything resumes. If the source changed (audio hash differs), virtual samples are flagged "source changed" — the user can accept (recipes re-validated against the new frame count) or relink.
