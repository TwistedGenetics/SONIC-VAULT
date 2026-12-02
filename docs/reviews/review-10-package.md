# Independent engineering review, round 10: library discovery and global search

This package is for ChatGPT, the independent reviewer of SONIC-VAULT. It answers the owner's testing of build `8a1adc45b0ef` (schema 6): SV-R42 (a library on an external SSD shows three of its files), SV-R43 (global search) and a follow-up to SV-R38 (44 auditions with storage "unknown").

The work is on branch `phase-1/core-library`, pull request #2, stacked on #1. Earlier rounds: [rounds 7 and 8](review-7-8-package.md), [round 6](review-6-package.md), [round 5](review-5-package.md).

**The build.**
- **Commit.** The commit that adds this package carries `[print-dmg]`, and its CI run builds the DMG. Its commit ID, CI run, and DMG name and SHA-256 are in the pull request description, because they exist only once this commit is built.
- **Database schema:** 7 (migration `0007_discovery_record.sql`: `scan_jobs.discovery_json`).
- **Identity.** Help › About This Build shows the commit and the schema; `SonicVault --build-info` prints both.

**Evidence.** Everything below is **implementation-generated evidence** unless it is marked "owner": SONIC-VAULT's own tests, CI runs, sandbox runs and renderings. Nothing here is independently verified.
- **Phase 1 is not accepted and is on hold** pending the owner's confirmation of SV-R42 and independent engineering acceptance.
- **Phase 2 has not started.**
- **Neither pull request is merged.** Neither will be without the owner's approval.

The project is private, personal-use and local-first. There is no telemetry, cloud service, activation or licensing. Paula's Revenge and DSP-Lab were not touched. No sample collection, file name or library metadata of the owner's left the owner's Mac: the discovery reproduction uses a generated library, and the owner's folder was not examined.

## 1. The owner's results for `8a1adc45b0ef`

Report of 1 December 2026, 14:52:33 UTC, recorded in the [acceptance register](../registers/phase-1-acceptance.md):

| Item | Owner's result | Register |
|---|---|---|
| Auditions | 52, **0 underruns** | A-05 |
| Interface intervals over 83 ms | **0** | A-02 (SV-R35 had two outside scanning in the previous session) |
| Waveform generations | 327, **0 failures** | A-17 |
| Waveform disk reads or decodes on the message thread | **0** | A-17 (SV-R37) |
| Waveform memory cache | 43.8 MB | A-17 |
| Audition storage | 8 external, **44 unknown**, 0 internal | A-05, SV-R38 follow-up (section 5) |
| External-SSD library | 3 files shown; rescan 0 new, 0 failures, 3 unchanged, about 0 s | A-18, SV-R42 (section 3) |

These are encouraging results, produced by the app's own instrumentation on the reference Mac.

## 2. What to review first

| Priority | Item | Where |
|---|---|---|
| 1 | SV-R42: the walk | `modules/sv_library/src/Discovery.cpp` (`Walker::walk`, `Walker::file`, `strongContainer`, `DiscoveryReport::underUnreadable`); `Discovery.h` |
| 2 | SV-R42: the scanner's use of it, missing files, warnings, the record | `modules/sv_library/src/Scanner.cpp` (`Scanner::run`, stage 1); `schema/migrations/0007_discovery_record.sql` |
| 3 | SV-R42: reproduction against the owner's build | `tools/repro/sv_r42_discovery_repro.py`; [results](round-10/sv-r42-reproduction.json) |
| 4 | SV-R42: tests | `tests/unit/test_discovery.cpp` |
| 5 | SV-R38 follow-up | `modules/sv_library/src/Libraries.cpp` (`refreshVolumeStates`) |
| 6 | SV-R43 | `app/gui/AppModel.cpp` (`tree`, `allSamplesCount`, `scopeLabel`, `scopeChoices`, `resultSummary`); `app/gui/Panels.cpp` (`Sidebar`, `TopBar::showScopeMenu`); `tests/unit/test_search.cpp` (`[scope]`) |
| 7 | Diagnostics and privacy | `app/gui/LibraryHealth.cpp` (Folder walk; `withoutLibraryNames`); `app/gui/Evidence.cpp` (`folder_walks`, `volumes`) |
| 8 | Data preservation across 0007 | `tests/fixtures/legacy/library-8a1adc4-schema6.sqlite`; `tools/repro/fixture_user_data_schema6.sql`; `tests/unit/test_upgrade.cpp`; `tools/package/check_packaged_app.sh` |

## 3. SV-R42: external SSD library discovery

Full eight-part entry: [engineering issue register](../registers/engineering-issues.md#sv-r42-external-ssd-library-discovery).

**Root cause (code).** The walk was one `std::filesystem::recursive_directory_iterator` with `skip_permission_denied`:
- **Any folder error other than "permission denied" ended the whole walk.** That includes EPERM, EIO, EMFILE, ENAMETOOLONG and a drive going away. The files already passed were kept and the rest never seen. One log line was written, the scan reported "finished", and the missing-file step was skipped. Every rescan stops at the same folder, which gives exactly the owner's numbers: **a few files, 0 new, 0 failures, the rest unchanged, in about no time.**
- **Folders refused with "permission denied" were skipped silently.**
- **One open folder per level of depth.**
- **Extension only:** files with no extension (classic Mac AIFF) were never seen.
- **Folder links and Finder aliases** were not followed.

Checked and not a cause: extension case, hidden-file filtering, incremental filtering, overlap detection, volume identity and remount.

**Reproduction against `8a1adc45b0ef`.** `sv_r42_discovery_repro.py` was run in the sandbox (Linux), with a generated library of 13 visible audio files at depths 0 to 5, a first scan and an incremental rescan:

| Scenario | `8a1adc45b0ef` | This branch |
|---|---|---|
| A. Every folder readable | 8 indexed; no message | 13; walk complete; 3 by content, 1 folder link |
| B. One folder without permission (non-root user) | 8; folder skipped **without any message** | 13; warning naming the error; recorded |
| C. One folder that cannot be opened ("Too many open files", open-file limit 12) | **2 in every scan**; "finished, failed 0"; rescan "skipped 2, failed 0"; one log line | 13; walk complete |

**The owner's folder has not been examined**, so which error stops the walk there is **not established** (KI-55). The new build names it: after one rescan, Library Health › Folder walk lists each folder that could not be read, with macOS's message.

**Correction.**
- **Every folder is read on its own**, one open at a time. A folder that cannot be opened, or is read only part-way, is recorded with the system's error and the walk continues.
- **Every file not taken is counted under a reason**, with up to ten examples (14 reasons).
- **Files with no or an unknown extension** are taken when their first 64 bytes are an unambiguous audio container. A file that cannot be opened to look at is "could not be examined", never "not audio". Scenario C first found exactly that defect in the new code: 3 files were lost silently at an open-file limit of 10.
- **Links and aliases.** Folder links outside the library are followed once each. Finder aliases are resolved on macOS without interface or mounting.
- **Nothing that was not checked is marked missing.**
- **Read errors are retried.** A file that could not be read from the disk keeps the system's reason and is tried again by every scan (E-80); it was a "known failure" until Retry All Failed. This was found while reproducing, and was not the owner's case (0 failures).
- **Every scan stores its walk record** (migration 0007). The status line says when folders could not be read. Library Health › Folder walk shows the record, and the report's `folder_walks` gives counts and error codes without names.
- **No database deletion or rebuild is needed**: the next rescan finds what earlier walks missed.

**Tests.** The `[discovery]` tests cover:
- the multi-depth library;
- errors injected at three depths and at the root;
- permissions on a folder and on a file (non-root);
- scan integration: the record, the warning, nothing marked missing, an unreachable link target, sources unchanged;
- a file that could not be read is retried by the next scan, with the system's reason (non-root);
- an exFAT disk image made with `hdiutil` (macOS);
- Finder aliases (macOS);
- open files left unchanged after scanning, decoding, audition loading and waveform making, including their failure paths (POSIX).

The disk-image test now fails instead of skipping if `hdiutil` cannot make or mount the image, so a green macOS run means the volume was really tested. The checks fail without their corrections where that applies.

**Status.** The defects are corrected. **SV-R42 remains a potential Phase 1 blocker until the owner's rescan** shows the files or names a reason this build cannot overcome (for example macOS privacy settings, which the walk would report as "Operation not permitted").

## 4. SV-R43: global search

**Did it already exist? Yes, but hidden.** The "all" source searches every enabled library and is the launch default. It was reachable only through the Browse tab, or by clicking the selected sidebar item again. Neither was documented, and nothing named the active scope.

**Implementation.**
- **All Samples** is the first sidebar entry, with the combined indexed count of every enabled library. Selecting it searches every library on every drive.
- **A scope selector** sits immediately left of the search field and always names the scope: "All libraries", "Library: …", "Folder: …", or the collection or smart folder. Its menu offers All libraries / This library / This folder, from the sidebar or from the selected sample. A choice with nothing in context says what to select.
- The results line starts with the scope ("in all libraries: …").
- **Library › Show All Samples (search every library).** No keyboard shortcut was added.
- **Unchanged across scopes:** filters, the music rule, sorting, auditioning and metadata editing. The scope only sets which libraries and folders a search covers. Individual library and folder search are kept.
- **Style:** Concept 2 Modular Dark palette, fonts and controls.
- **Baselines:** unchanged (KI-34, KI-54).

**Test.** `[search][scope]`: two libraries in different folders searched in all three scopes, with a music file left out in each and a disabled library left out.

**Renderings** (Linux development build, KI-50):
- [All Samples and the scope in a search](round-10/renderings/all-samples-search.png);
- [folder scope](round-10/renderings/scope-this-folder.png);
- [Library Health › Folder walk](round-10/renderings/health-folder-walk.png).

## 5. SV-R38 follow-up: 44 unknown auditions

**Root cause (code).** `refreshVolumeStates` refreshed storage only when a checked mount point reported the identity recorded for the volume. A row recorded under an identity no mount point reports again was never refreshed. It kept migration 0006's "unknown", and could even be marked offline while its library was reachable. On macOS this is the likely case for a library in the home folder: the folder lives on the Data volume, whose identity differs from "/". The 8 external auditions came from the SSD, which is found under /Volumes. This is the most likely explanation of the 44 unknowns; the report's new `volumes` table will confirm or refute it.

**Correction.** After the mount points are matched, each reachable library's volume is refreshed from the library's own folder. The evidence states any identity mismatch. Unknown is still never shown as internal (E-68).

**Tests.** The SV-R38 refresh test and the schema 6 upgrade test. **Both fail on `8a1adc45b0ef`'s code.**

## 6. SV-R39 to SV-R41

The round 10 instructions ask for these to continue, but their definitions have not reached this workstream. Nothing is assumed about them (KI-59), and they will be taken up when forwarded. The traceability row R-SV39 (the metadata menu) uses a different numbering and is not SV-R39.

## 7. Owner data

- **The upgrade.** Migration 0007 adds one nullable column. The library is backed up first, and nothing is re-analysed.
- **New fixture.** `library-8a1adc4-schema6.sqlite` was written by `8a1adc45b0ef`'s own svault from the schema 5 fixture, so it carries cleared fields, acknowledgement history, a type set by the user, collections and a locked root note. It also has the SV-R38 volume state, a constructed state that is documented as such.
- **What the tests check.** The fixture opens at schema 7 with a v6 backup. The next scan records a complete walk and identifies the storage. Nothing is marked missing, and every user value is kept.
- **Other checks.** The every-build upgrade loop now covers schemas 2 to 6, and the packaged-app check upgrades the schema 6 fixture too.
- **No rebuild.** The owner deletes or rebuilds nothing.
- **Source audio** is only read. The scan tests hash the sources before and after.

## 8. Tests and CI

- **Local (Linux sandbox):**
  - 125 of 125 ctest cases pass.
  - The interaction self-test passes on a generated 3,000-file library.
  - The evidence self-test passes.
- **ThreadSanitizer (sandbox):** the `[discovery]`, `[scope]`, `[storage]` and schema 6 upgrade tests report 0 races.
- **Non-root:** the two permission tests were run as a non-root user in the sandbox (as root they are skipped, and say so).
- **CI on `ec2386d`** (the first push of this round, before the open-file test):
  - macOS: 128 of 128 tests pass, including the exFAT disk image (13.6 s), Finder alias and storage tests.
  - Linux with sanitizers and Windows: pass.
  - The macOS **evidence self-test failed its privacy check.** The new Folder walk summary named the library in the privacy-safe Library Health export. Corrected in `24744b6`: without "Include file names and paths", libraries appear as "library #id", the status line included.
- **The screenshot comparison** fails by design (KI-34, KI-54).
- **The round's build, `cd65325d166b`, CI run 46683011080:**
  - macOS: 130 of 130 tests pass, including the exFAT disk image (14.8 s; it fails rather than skips), Finder alias, read-error retry and storage tests.
  - Linux with ASan and UBSan: 125; Windows: 121.
  - Evidence self-test: passes, with the privacy check.
  - Interaction self-test on the hosted Mac: 0 waveform disk reads or decodes on the interface thread (4,989 lookups); 0 foreground intervals over 83 ms outside scanning.
  - Packaged-app check: the app taken out of the DMG is `cd65325d166b`, schema 7; schemas 2 to 6 upgrade with a backup; a newer library is refused unchanged.
  - DMG: `SONIC-VAULT-0.1.0-cd65325d-macOS.dmg`, 6,508,919 bytes, SHA-256 `7efb1d49280ad8b928cd99c068fa7def3f4236d809fa626a60b5e956f1e12f3f`. Its decompressed image contains commit `cd65325d166b`, migration 0007, `discovery/2` and "Show All Samples" (checked outside a Mac).
  - Later commits change only documents and the packaged-app check's summary line.

## 9. Decisions

- **Engineering decisions E-73 to E-80** are in the [decision register](../registers/decision-register.md): discovery, links and aliases, missing files, the walk record and its privacy, the storage refresh, global search, and the schema 6 fixture.
- **SV-R43 is a user-interface addition the owner asked for**, in the approved style; the baselines are unchanged.
- **No owner decision is newly pending.** D-28 (waveform style) still is.

## 10. The owner's checks

The [testing guide §17](../phase-1/TESTING-ON-YOUR-MAC.md#17-round-10-build-the-external-ssd-library-and-searching-every-library) takes about 15 minutes, plus analysing the newly found files. It needs no Terminal, no full rescan and no benchmark:
- rescan the external-SSD library;
- read Library Health › Folder walk;
- try All Samples and the scope selector;
- audition from both drives;
- export the report.

Optionally, the earlier build's log names the error it hit ("stopped early: …"); only the words after that need to be sent.

## 11. Known limitations added this round

- **KI-55:** the cause on the owner's drive is not yet established.
- **KI-56:** Finder aliases are resolved on macOS only.
- **KI-57:** paths over 1,024 bytes are reported, not read.
- **KI-58:** the open-file limit is not raised; this is proposed, not done.
- **KI-59:** the definitions of SV-R39 to SV-R41 have not been received.
- **KI-60:** a raw MPEG stream with no extension and no ID3 tag is not recognised.

All are in [known issues](../registers/known-issues.md).
