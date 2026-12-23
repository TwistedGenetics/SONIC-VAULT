# Development checkpoint (the one live recovery file)

Rewritten by the lead at every meaningful checkpoint (D-56 §9). After any interruption, read this first, then act on
"Exact next actions". History is in `SESSION-2026-12-14.md`; the model is in `ADAPTIVE-MODEL.md`.

**Updated:** 23 December 2026, 14:40 UTC. **State: RUNNING**, cycle D-59.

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

**Waiting on the owner:** the proof of concept (when sent); the new reference pictures of two screens. **On ChatGPT:** Review 04, short-loop tempo, slice
sensitivity, similarity length rule, DSP-Lab report, ADR-0034 to 0036.

**To resume after any stop:** read this file, then each branch's last commit and `/home/claude/lead/queue`; message the agent ids above, never re-create them.
Send this to the session: **"Continue from docs/parallel/CHECKPOINT.md"**.
