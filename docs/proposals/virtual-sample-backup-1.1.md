# Proposal: virtual samples in an organisation backup (backup format 1.1)

Status: **proposal, document only; nothing built.** Stream 1, 22 December 2026 (started from Stream B's checkpoint,
`docs/streams/B-checkpoint-2026-12-22.md`). It depends on the owner's answer to **Q74** ("Should an organisation backup
carry virtual samples?") and on the lead, who owns contract C7 (`modules/sv_contracts/include/sv/contracts/OrganisationBackup.h`).
If Q74 is answered "no", this document is withdrawn.

## 1. What a backup holds today (C7 1.0)

- Folders, collections, projects, smart folders, saved searches, icons and references. A reference to a virtual sample
  carries its UUID, its name and its source file, and nothing else (`modules/sv_virtual/src/Backup.cpp:145` to 155).
- Not carried: the virtual samples themselves, their recipes and saved versions, their own metadata (rating, favourite,
  colour, notes), slice markers, Recently deleted, the undo history (`docs/architecture/INTEGRATION-CONTRACTS.md:182`).
- Consequence, measured by `tests/streams/organisation/test_backup_acceptance.cpp` (implementation-reported): restored
  into another library database, 7 of 7 references to virtual samples are kept as "not found". Within the same database a
  restore finds them, because the samples were never removed.
- So today a backup protects the organisation of a library, and does not protect the edits. The library database's own
  backups (before each migration) do, but they are whole-database copies, not something a person restores selectively.

## 2. What 1.1 would add

One new top-level member, `virtualSamples`, an array with one entry per virtual sample that any item, pending item or
slice marker in the backup refers to, and (owner's choice, section 5) those in Recently deleted:

| Member | Content |
|---|---|
| `uuid`, `name` | as now in the reference |
| `source` | the original's content hash, audio hash and method, library-relative path, size: the same fields a reference to an original carries, so the same matching applies |
| `variationOf` | UUID of the virtual sample it was made from (a slice: the sliced sample), when that one is in the backup too |
| `versions` | every saved version in order: the recipe as canonical JSON (the recipe's own schema), its content hash, the note, the time |
| `current` | which version is the current one |
| `rating`, `favourite`, `colour`, `notes` | the virtual sample's own metadata |
| `sliceMarkers` | start frame, detector, sensitivity, strength, and the UUID of the slice made from it |
| `trashedAt` | when it was moved to Recently deleted, or absent |
| `createdAt`, `updatedAt` | as stored |

No audio is carried. A virtual sample is a recipe applied to an original; the original stays where it is (rule 1).
Rendered audio is a cache and is made again.

## 3. Versions and refusals

- `backupMinor` becomes 1; `canReadBackupVersion` already accepts every minor up to the build's own, so **a 1.1 build
  reads 1.0 files unchanged**.
- `readBackup` refuses unknown members (`Checker::members`, `modules/sv_virtual/src/Internal.cpp`), and a 1.0 build's
  `canReadBackupVersion` refuses minor 1. So **a 1.0 build refuses a 1.1 file as "newer version", whole, and changes
  nothing**. That is the wanted behaviour: never a restore that silently drops the edits.
- The integrity member covers the new member like every other.
- Size: a recipe is a few kilobytes of JSON. The existing bound (`maxBackupBytes`, 1 GiB) stays; a count bound on versions
  per sample is proposed (to be measured on a real library before a number is written down).

## 4. Restoring

All of it inside the one transaction and the one undo step a restore already is.

1. **Match the source** of each virtual sample as originals are matched now (content hash, then path, then "changed").
2. **Source found, audio hash as recorded:** the virtual sample is created with its UUID, recipes, versions, metadata and
   markers. If a virtual sample with that UUID already exists here, it is left as it is and the references link to it
   (what a 1.0 restore does today); nothing of the person's is overwritten (rule 4).
3. **Source found, audio hash different:** if migration 14's `audio_hash_successions` records the change with evidence
   `frames_identical`, the recipe applies unchanged. Otherwise the sample is restored and marked "source changed" for the
   person to check; its recipe is not altered (recipes are immutable).
4. **Source not found:** two options, for the owner (section 5): keep the virtual sample as a pending entry with
   everything it had, to be completed when the source appears (as pending references are today); or leave it out and say
   so in the report.
5. **Recently deleted:** with `trashedAt` carried, the present rule that compares a database's `trashed_at` with the
   backup's time to the millisecond is no longer needed across machines.

## 5. Decisions needed

| # | For | Question | Recommended |
|---|---|---|---|
| 1 | owner (Q74) | Should a backup carry virtual samples at all? | Yes: without it a backup does not protect the edits |
| 2 | owner | A virtual sample whose original is not found when restoring: keep it pending, or leave it out? | Keep it pending, shown as "source not found" |
| 3 | owner | Should those in Recently deleted be in the backup? | Yes, still marked as deleted |
| 4 | owner | The undo history: carried or not? | Not carried: it describes one database's rows |
| 5 | lead | C7 1.1: the member's exact form, `backupMinor`, the contract notes | |
| 6 | lead / Stream 2 | `editor::RecipeStore` needs a way to create a virtual sample with a given UUID, recipe, saved versions and times inside an organisation step; today it has `create`, `save` and the copier only | |
| 7 | reviewer | The undo record of a restore that creates versions and markers must keep to ADR-0032's rules (groups, recipes only as created) | |

## 6. Tests it would need (none written)

- Round trip into an empty second database with the same audio: every table row of `virtual_samples`,
  `virtual_recipe_history`, `recipes`, `virtual_slices` equal by identity; references resolved, none "not found".
- A 1.0 build's reader against a 1.1 file: refused as newer, nothing changed (a stored 1.1 fixture read by the 1.0 rule).
- A 1.1 build reading every committed 1.0 fixture: unchanged results.
- Source missing, source changed with and without a recorded succession, a UUID that already exists here.
- Undo and redo of the restore, table for table (the property test's comparison); no library file changed.
- Damaged and hostile files: the existing fuzz seeds extended with the new member.

## 7. Not known

- How large `versions` gets in real use: no measurement.
- Whether the collection file format (`.svcollection`), which already carries recipes for its own purpose, should share
  this member's form: not examined here.
