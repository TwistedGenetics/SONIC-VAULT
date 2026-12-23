# Development checkpoint (the one live recovery file)

Rewritten by the lead at every meaningful checkpoint (D-56 §9). After any interruption, read this first, then act on
"Exact next actions". History is in `SESSION-2026-12-14.md`; the model is in `ADAPTIVE-MODEL.md`.

**Updated:** 23 December 2026, 22:20 UTC. **State: RUNNING**, cycle D-59. Groups model finished (`d4d47b9d`), merged with the present state of the other three streams on `integration-work/d59-lead` (`991a4ff3`, `sv-wt/m`; no conflicts, not built). Width: cause proven and corrected on `d59-width` (`05d7b15f`, 127 of 127 rows, suite clean), sent back so that a sweep without a pause is heard too (15 steps in 2 s, first run); the engine's 5 ms cross-fade swells the unchanged middle by 3 dB at each exchange: equal-gain curve for the same sound in place approved by the lead, ADR-0038 to be reviewed. Export and folders: `b74a3962`, small follow-ups running. Groups model: full suite of 847 with only the 4 intended failures (`c13d8ef4`), sanitizer and rollback runs left. Proof of concept with the owner; four workers active. Width: cause found (a drag is heard only after the mouse is released; B plays processed slices), being corrected. SV-ENG-013: refused stages missing from the check before an export, being corrected.

**Baseline (never lose it):** `3e40c8d6` on `integration/2026-12-14`, owner-tested, 48 of 49 (ACCEPTANCE-REGISTER.md). Build page: run 280 (id 51250512302).
**Direction:** [D-59](owner-instructions/2026-12-23-acceptance-groups-and-save-and-add.md). **Contract for all streams:**
[GROUPS-SAVE-ADD-CONTRACT.md](../architecture/GROUPS-SAVE-ADD-CONTRACT.md).

| Stream | Agent id | Branch (base `3e40c8d6`) | Worktree | Now |
|---|---|---|---|---|
| Width, DSP-Lab | `a823e6527c0ebd85f` | `integration-work/d59-width` | `sv-wt/int-D` | the whole chain to the device's channels |
| Groups model | `ad80b60a42e472843` | `integration-work/d59-groups` | `sv-wt/int-B` | area, destinations, depth, icons, preservation |
| Save & Add model | `a4fe2ea96f8cbeb6b` | `integration-work/d59-save-add` | `sv-wt/int-C` | service, undo, end-to-end test |
| Pack name, then Finder folders | `ac3b4d4e73e99aa48` | `integration-work/d59-export` | `sv-wt/int-F` | pack name, mixed packs |
| Proof of concept, integration | lead | `develop` (records), `design/groups-poc` | `sonic-vault`, `sv-wt/m` | the interactive page |

**Gate:** no new visible GUI in the app before the owner approves the proof of concept. **Critical path:** proof of concept, owner's approval, Groups panel and
Save & Add sheet, integration, one CI run, owner's retest. One build at a time (`/home/claude/lead/svbuild.sh`, 2 cores).

**Proof of concept:** versions 1 and 2 not approved. **Version 3 APPROVED by the owner at 17:28 UTC (D-61); the screens are being built as in `docs/architecture/GROUPS-SAVE-ADD-GUI.md`** (two halves, one bar; contract section 8): `docs/beta/0.2.0-test-1/poc/` (`build.sh`, `walkthrough.py`: 0 of 41 failed), sent to the owner as "Libraries and Groups, version 3". The export stream has finished (`d0dc10f6`). Save & Add below the window has finished (`704a633c`; 861 of 865, only the four intended failures). The Collections tab stays (owner, 17:26 UTC). Joint branch `integration-work/d59-lead` = `4fbac8e6`: built; all seven app self-tests without a failure at 17:57 UTC, pictures differ only in the two known ones; full suite 883 of 887, only the four intended failures; the five streams were resumed after a server restart at 18:13 UTC, nothing lost; **22:20: layout finished and merged** (`cf1d0a4f`: 65 of 65, all 15 times under 50 ms, suite 891 of 895 with only the four intended, raw results in `/home/claude/keep/lists`); `d59-lead` `2ce06a26` (names before ratings in narrow lists, new self-tests in CI); joint run: `/tmp/int3-d61b.log`, then `/tmp/int3-d61c.log` (small screens, existing library, DSP-Lab); only the waveforms of edited samples are still in work; **22:08: Save & Add finished and merged** (tested `242ea69c`: 65 of 65, suite 891 of 895 with only the four intended, raw results in `/home/claude/keep/save-add`); `d59-lead` `7c9b302a` holds everything but the layout's last round (`d59-gui-lists` `cf1d0a4f`: 65 of 65, info panel to follow every clicked sample) and the waveforms of edited samples (`d59-gui-edited-waves`, int-C), both in work; then the joint run of all self-tests, CI and the Mac build; second server restart at 22:07, nothing lost; **21:08: Pack Name and Finder drop finished** (`03201ab1`: 50 of 50; suite at `8b394293` the four intended failures and one of its own, corrected; raw results in `/home/claude/keep/export`), merged: `d59-lead` `d004bad6`, joint build queued; open: layout (last round), Save & Add (old integration checks being adapted to the docked editor); **20:38: Groups stream finished** (`c1c620c5`: 99 of 99, suite 889 of 893 with only the four intended, raw results in `/home/claude/keep/groups`), merged with width into `d59-lead` `57b7ac0a`, where the new window is the default (not yet built); layout 60 of 61 and all 23 times, Pack Name and Finder drop 50 of 50, Save & Add without a failure at 20:16, each in its last round; width stream finished (`126c3fc7`: 0 of 127 rows and 0 of 6 sweeps fail, suite only the four intended) and merged into `d59-lead` `e189f2e6`, not yet built together; first runs of the screens: Save & Add 152 ok and 3 failures (the check opened the original; corrected, to be confirmed), the Pack Name and Finder-drop self-test crashes (being traced), Groups and layout under test; the editor docks from 1220 x 748, i.e. a main window of 1530 x 920, else its own window; the width stream's last corrections are still to come.

**Decided for the streams:** `NewFolder` is a list of names (a new divider needs a folder below it); one home for each node by `areaOf`; PNGs up to 8192 pixels and 20 MB,
interlaced too, stored at 1024 at most; unused icons are listed, not deleted; ChangeSet stays.

**Estimate:** the last cycle took 11 hours from the directive to the delivered DMG (22 Dec 18:25 to 23 Dec 05:30), 4 of them for merging, checks and three CI runs. This one:
about the same from the owner's approval, because the parts below the GUI go on meanwhile.

**Waiting on the owner:** the proof of concept; the new reference pictures of two screens. **On ChatGPT:** Review 04, short-loop tempo, slice
sensitivity, similarity length rule, DSP-Lab report, ADR-0034 to 0036.

**To resume after any stop:** read this file, then each branch's last commit and `/home/claude/lead/queue`; message the agent ids above, never re-create them.
Send this to the session: **"Continue from docs/parallel/CHECKPOINT.md"**.
