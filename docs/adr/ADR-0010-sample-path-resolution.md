# ADR-0010 — Central sample-path resolution and recorded Finder aliases

Status: **Proposed** 2026-12-02 (SV-R44, decision D-30). Implemented on `phase-1/final-closeout` with migration 0008; accepted when the owner and the independent reviewer accept SV-R44.

## Context

Since SV-R42, discovery follows Finder aliases and folder links. It records each file under its library-relative path as the walk reached it, so a file found through an alias to a folder is catalogued as `Breaks alias/Apache.wav`.

The scan analyses the file through the resolved path. Every later use rebuilt the path itself, as *volume mount path / library root / relative path*, in about a dozen places: audition and its prefetch, waveform requests, the inspector's path, drag-and-drop, Reveal in Finder, Library Health, the report's storage attribution (`locateSampleFiles`) and Change Location. For a file found through an alias, that path runs through the alias file, which the system cannot open. For an alias to one file, it is the alias file itself, which is not audio.

D-30 asked for:
- one place that resolves file paths;
- auditioning, waveforms, rendering, drag-and-drop and Reveal in Finder to work for these files;
- targets that move, are renamed, are unavailable or whose volume is remounted to be handled;
- no loops and no duplicate traversal;
- audio and user metadata kept;
- the schema change to be backed up and tested for rollback and recovery.

Constraints:
- Resolution is used on the interface thread, so it must not wait for a drive (SV-R26).
- Nothing waits on a drive while the write lock is held (SV-R26, E-87).
- The library folder is read only.
- Stream B's migration 0009 must stay compatible.

## Decision

**One resolver, database only.** `library::SamplePaths` (`modules/sv_library/include/sv/library/SamplePaths.h`) turns a sample id, or a library and relative path, into a `SamplePath`, which holds:
- the path to open;
- an access state: available, library offline, target unavailable (its drive is not connected), or target broken (not found, or the alias is gone);
- a reason in plain words, which may name a drive but never a path;
- the alias or link involved, and the alias file's own place in the library (where Reveal goes when the target is away);
- the recorded volume.

It reads only the database. Every place that built a path now uses it: `AppModel::absolutePath`, `samplePath`, `detail`, audition and prefetch, waveform requests, Reveal and drag in `Panels`, every Library Health path, `locateSampleFiles` and `relocateLibrary`. The future renderer (Stream C) and exporter (Stream F) use the same header. `resolveSamplePath(db, id)` is the single-use form.

Change verification (`verifyChanges`) still joins the library folder and an event's relative path. An event path is the real path of an item inside the library folder, never a path through an alias, so that path is correct.

**Recorded aliases and links (migration 0008).** Each scan records, per library, every Finder alias and folder link its walk followed in `library_links`:
- the alias's or link's library-relative path;
- its kind and the target's kind (folder or file);
- the alias's bookmark data;
- the target's absolute path and volume;
- a state and reason;
- timestamps.

Resolution replaces the part of a path reached through the **innermost** alias with that alias's recorded target. Folder links stay in the path, because the system follows them, so nothing changes for them. They are recorded so that their files can be reported as unavailable with a reason too.

Each record holds an absolute target and a path is rewritten once, so resolution cannot loop. Nested aliases each record their own target.

**Keeping records current, off the interface thread, with no I/O inside transactions:**
- `updateLibraryLinks` runs after each scan's walk. It adds or refreshes the aliases and links that were followed. It marks those found but not followed as unavailable (the target volume is recorded as not connected) or broken. It removes records of aliases and links that are gone, or now left out, where the walk read everything. Their files then follow the normal rules for missing files and keep their metadata.
- `refreshLibraryLinks` resolves each alias's bookmark again, without user interface and without mounting. A target that was moved or renamed on its volume is followed, a drive that is connected again makes its files available, and a drive remounted at another mount point is found there.
- The app runs `refreshVolumeStates` and then `refreshLibraryLinks` on a worker:
  - at launch;
  - whenever the system's list of mounted volumes changes (`platform::mountedVolumesSignature`, checked every 2 s, never during a scan);
  - before each report.

  When something changed, the results are refreshed. **Ejecting and reconnecting a drive needs no rescan.**
- A target that now leads into its own library, or to the same place as another of the library's aliases, is not used: its state is broken, with the reason. The next scan applies the same rule.

**Discovery guards** (`discovery/3`). Folders were already walked once each, by canonical path. Finder aliases to **files** are now taken only after every folder has been read. Each is taken only if its target:
- is not inside the library;
- is not in a folder the walk read;
- was not reached through another alias.

So no file is catalogued twice through aliases, whatever the order in which folders are listed. File symbolic links are unchanged (E-74's behaviour, kept by an existing test).

**Availability in the interface.** The search row gains `linkAvailable`. A row whose alias or link target is away is shown as not available, like a file on an offline drive, never as missing:
- no waveform is requested for it;
- no audition load is attempted (the report records the reason, with no names);
- it is not offered for dragging;
- Reveal shows the alias.

Library Health lists such aliases under *Offline drives*, with the number of files and what to do. The health report counts them (`behind_unavailable_links` in the report).

**Why a table, and not a column on `sample_files`.**
- One record covers every file under a folder alias, so a remount or a moved target updates one row, not thousands.
- There is no per-file state to drift.
- Nothing in `sample_files` changes, so the migration only adds objects.
- `sample_files.bookmark` (Phase 0) stays reserved for per-file security-scoped bookmarks of collected files.

**Platform.** `finderAliasBookmark` and `resolveBookmark` split the existing resolution into two steps: read an alias's bookmark data, and resolve bookmark data without user interface and without mounting. A test hook (`setFinderAliasHooksForTests`) replaces the system's alias handling, so the logic is tested on Linux and Windows, where aliases cannot be made. Real aliases and disk images are tested on macOS.

## Consequences

- A library scanned before schema 8 has no records until its next scan (Library › Rescan New and Changed Files; a full rescan is not needed). Until then, its alias-reached files open as before (they fail), exactly as in schema 7.
- Changes inside an alias's or folder link's target folder (files added there) are not noticed by the file watcher, which watches the library folders only. A rescan finds them. Adding or removing an alias file is not noticed by the watcher either. This is a known limitation (KI-69).
- An alias that is renamed in the library is a new path: its files are catalogued again under the new name, and the old rows become missing with their metadata kept. This is the same as renaming a folder (relinking is later work).
- A file found through a folder link whose target's drive is away is now reported as unavailable instead of being attempted and failing.
- Link target volumes can appear in the `volumes` table, so the report's Volumes table can show a volume with no library. A library's own volume row is never rewritten by link upkeep, because its recorded mount point is the base of the library's folder.

## Alternatives considered

- **A nullable resolved-path column on `sample_files`, set by each scan** (the first proposal in SV-R44). Rejected:
  - per-file state that every scan must rewrite;
  - an eject or a moved target would leave thousands of stale paths until a rescan;
  - no place for the alias's bookmark or for a state and reason.
- **Resolving the alias file at every use.** Rejected: it asks the drive on the interface thread, wakes sleeping drives, and can wait on a disconnected network volume (SV-R26).
- **Recording files under the target's path instead of the alias's name.** Rejected:
  - it changes the identity (`rel_path`) of existing rows, losing their metadata on upgrade;
  - the files would no longer be under their library's folder;
  - Change Location and overlap checks would break.
