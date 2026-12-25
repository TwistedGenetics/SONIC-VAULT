# D-63, stream P: packs and destinations

Branch `integration-work/d63-packs`, base `05ec99c9`. Linux, `gui` build, virtual display, generated sounds, 24 December 2026. **Nothing was built or tried on a Mac.**

## Each finding and decision
| | Result |
|---|---|
| R06-03 empty folders left out | Done. Number and names in the check, the report, the manifest and the job's report |
| R06-04 each sample once in a flat pack | Done. Off by default |
| Finding 4 sources checked again | Done, for folder and ZIP, and for a kit |
| Finding 6 more than 64 folders deep | Done. Refused by name, "All in one folder" offered |
| R06-05 no dots in the chooser | Done already: there were none, none were added |
| R06-06 Collections and Pack projects closed | They started closed already. New: opened by the person, they stay open in every editor until the app is quit |
| SV-ENG-031 the divider's menu in a low window | Done |
| Drawing time of the tree | Measured; one plain cause removed. Numbers in section 6 |

## 1. Empty folders
The check had only the number. Names come from the tree (`ExportPlan::emptyFolderNames`), also of folders whose samples were all left out. With "All in one folder" no folder is written, so nothing is said.

## 2. "Write each sample once"
Stands under "All in one folder" only. Identical means the same row of the library: the same original, or the same edited sample at the same recipe (`Planner.cpp`). Sound and name are never looked at.

| Case | What happens |
|---|---|
| One original in three folders | One file, two copies left out |
| One edited sample in two | One file, one copy left out |
| Two edited samples of one source with one name | Both, the second as `_2` |
| Another edited sample with the very same recipe | Both: it is a sample of its own |
| Two files with identical bytes | Both |
| An original, and an edited sample of it with nothing changed | **Both. Decided so:** the person made it a sample of its own, it can be edited later, and to leave it out would mean judging by sound |
| Names that clash after the copies are gone | Only what is written is compared, so a copy never causes a `_2` |

The manifest says for each copy: `'Kick' in 'B/C' is not written again: it is the same sample as 'Kick.wav', from 'A'`. Its schema is unchanged. The file keeps the name and number of its first place, so `{n}` can have gaps.

## 3. A source that goes away or changes
**Wrong before:** the pack was written without the missing file and called "Completed with errors" (`Exporter.cpp`, the item loop went on). A kit was written without its pad. Bytes added to a file while the pack was written were not noticed.

**Now:** every source is looked for, and its length compared, at the press on Export and again just before it is opened; the audio is compared as it is read, as before. The first file that cannot be written ends the export. Nothing is left, the job is recorded as failed, and the report names the file, the reason, and says that the others were not written either. "Back to the settings" runs the checks again; there "Leave it out" is the person's choice, as before.

Tested: 48 combinations (folder or ZIP; last file an original or an edited sample; before the press, while the first is written, before the last; file gone, changed at the same length, longer, library gone). Each time the target folder is compared by hash with what it was. A kit at two moments.

- **Wider than the finding:** any file that cannot be written stops the pack, also when a render fails, not only a missing source. A pack is whole or not there.
- The engine keeps its old behaviour where `ExportRequest::sourceProblem` is not set, so its accepted tests are as they were. The app always sets it.
- A file that goes away after it was read does no harm: its copy was already compared. The export goes on.
- A file changed at the same length is found when its turn comes, not at the press. Reading all of them twice would double the time.

## 4. Depth
64 folders one inside the other, below the pack's own (`maxPackFolders`). Before, 65 was called "a cycle or deeper than 64 levels", three times, and "All in one folder" was refused too. Empty folders that deep do not count. Limits are in `KNOWN-LIMITATIONS.md`. Tested: 64, 65, 65 empty, 65 flat, 255 flat; folder and ZIP.

## 5. Chooser
A section that opens only because the present place is in it is closed again the next time (`DestinationPicker::sectionsOpened`).

## 6. Menu and tree
- **Menu:** 669 points high; in a window of 644 its lines now move closer, 32 to 29 points, never under 26 (`OrgMenu::show`). A menu that is still too long, such as a long "Move to", is not solved by this.
- **Tree:** the plus on every row copied its icon out of the store, under a lock, each time (`Theme::icon`). It is drawn as lines now; the 5,000-row picture is the same in every pixel. Average for one drawing while scrolling through 5,000 folders, same workspace and build type:

| Version | ms, one figure for each run |
|---|---|
| `1c54aa3e` (before D-62), 25 December | 1.6, 1.1, 1.0 |
| This branch, 24 December, evening | 1.8, 1.2, 1.2 |
| This branch, 25 December | 2.0, 1.1, 1.0 |
| `05ec99c9` (D-62), 24 December, one run | 2.1 |

The runs differ by as much as the versions do. The 0.5 ms recorded for `1c54aa3e` on another day did not come again. The limit is 50 ms.

## Tests
| Test | 1920 x 1200 | 1024 x 768, 677 usable |
|---|---|---|
| `--pack-drop-selftest` | 87 of 87 | 87 of 87 |
| `--groups-selftest` | 157 of 157 | 157 of 157 |
| `--export-selftest` | 58 of 58 | 58 of 58 |
| `--save-add-selftest` | 193 of 193 | 153 of 153 (separate window only) |
| Editor gallery (chooser), size does not matter | 162 of 162 | |

These ran on `838cec7d`. Pack and Groups at the large size and the gallery ran again on `eac63a70` (plus as lines, one shorter line in the report); export, Save & Add and the small size did not.

ctest, tests of this stream's modules: 193 selected on `838cec7d` and 347 (a wider selection) on `eac63a70`; none failed, 2 of them skipped.

**Skipped, as before:** 492 "a real read-only destination is refused" and 562 "disk full on a real volume" (they need a user who is not root and a real small volume).
**Not run here:** the whole suite (the lead runs it on the joint tree), the other app self-tests, the comparison with the reference pictures.

Red first: [evidence/packs-red-05ec99c9.txt](evidence/packs-red-05ec99c9.txt), [evidence/packs-red-gui.txt](evidence/packs-red-gui.txt). For "Write each sample once" there is no red run: the choice did not exist, so its test does not compile on the old code. The new steps of the export window were not run on the old window for the same reason.

### Assertions changed, both in `Main.cpp`, `--export-selftest`
The contract makes them untrue:
1. A file removed after the check: was "completed with errors, the others are written"; is "failed, one named, no pack".
2. Thirty files removed: was "completed with errors, 30 not written"; is "failed, 30 named, no pack".

Made stricter: "1 empty folder is not written" must also name it.

## Changes in files of others
- `Organisation.{h,cpp}` (stream I): `OrgMenu` only: `actionHeight`, `show`, `itemHeight`.
- `Main.cpp`: the two assertions above.
- `tests/streams/export/ExportTestSupport.h`: `Faults::onOpenRead`.
- `/tmp/next` was used by stream I and by me at the same time for a few minutes. I took my files out and put them back to the base there; theirs I left alone. Checked afterwards on the lead's request: every edit I meant to make is in `05ec99c9..eac63a70`, and that diff holds only this stream's files and the hooks named here.

## Pictures that would change (none re-captured)
The export window of a node with "All in one folder" (one choice more), its checks, its report (failed: "nothing was written", "Back to the settings"; copies and empty folders), the refusal for depth. Row menus only in a low window. The tree: no pixel (compared with `05ec99c9`, 5,000 rows).
New pictures: `/home/claude/keep/d63/packs/pictures/`, in `small/` at 1024 x 644.

## Not verified
- A Mac, a real drive pulled out (the library's folder was renamed instead), a network drive.
- Windows, sanitizers.
- Very long paths: 64 folders with long names can pass the system's own limit for a path. macOS is not asked beforehand; the export would then fail at that folder and leave nothing. Not tested.

## Owner retest
1. Put one sample into two folders of a divider. Right-click the divider, "Export as sample pack…", "All in one folder", tick "Write each sample once". The check must say which copy is not written. Export: the sample is there once.
2. Open the export window again and wait for the checks. Then rename one of the samples in Finder and press Export. It must stop, name the file, and leave no pack. Rename it back.
3. In the editor, "Add to": open Collections, close the list, open it again. Collections must still be open.

## Questions
1. Reviewer: an unchanged edited sample beside its original is written as well. Agreed?
2. Reviewer: a render that fails stops the whole pack too, not only a missing source. Agreed?
