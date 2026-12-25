# Stream A — Core stability and Phase 1 closeout

**Branch:** `phase-1/final-closeout` (from `phase-1/core-library`; PR into `phase-1/core-library`, so PR #2 carries the closeout). **Owner of:** Phase 1 code (fixes only), CI, schema and migrations (as the lead), registers. **Agent:** the lead.

## Scope this cycle
- Final acceptance registers; the closeout review package.
- Waveform screenshot baselines replaced from the closeout build's renderings once the owner confirms them (D-28; they also carry D-24's V-1 to V-4).
- Final CI validation, including the Linux report self-test restored at the closeout.
- Internal/external audition reporting reconciliation (SV-R38 closeout; the owner's 21:06:48 report decides which explanation applied).
- SV-R35 monitoring; KI-66 (hosted Windows timing) monitoring.
- SV-R44 (files found through a Finder alias cannot be opened): corrected only if the owner approves (migration 8 reserved).
- A reproducible Phase 1 beta: `beta/0.1.0-phase1` at a build with a verified DMG.

**Not in scope:** feature additions.

## Acceptance criteria
Phase 1 exit criteria in the [acceptance register](../registers/phase-1-acceptance.md); independent engineering acceptance; owner sign-off. No acceptance threshold weakened.

## Known limitations
See the [known issues](../registers/known-issues.md) (KI-66, KI-67, KI-68).

## Integration dependencies
None upstream. Every other stream depends on Phase 1 being stable; Stream A takes no feature work.

## Integration item: polyphonic keyboard voices with velocity (14 December 2026)

**Branch:** `integration-work/A-voices` from the integration head `a727640b`. **Authorised by** the lead for the
integrated beta; removes GUI-DEVIATIONS K-1 (monophonic keys) and K-2 (velocity shown, not applied).
**Commits:** `798d3c6a` (sv_engine and its tests), `1edb60b4` (app: AppModel, EditorHost, `--editor-selftest`).

**Engine (`sv/engine/Audition.h`).** `AuditionEngine` gains a second, pre-allocated voice pool beside the
single sound, whose `play`/`stop`/`setLoop`/`isPlaying`/position behaviour is unchanged (the existing
`[engine]` tests pass unchanged): `noteOn (key, clip, gain, loop)`, `noteOff (key)`, `allNotesOff()`,
`notesSounding()`, `noteSounding (key)`, `noteGain (key)`, counters `notesStarted/Stolen/Cut`.
- `maxNotes` = 16 held notes; a 17th steals the note started longest ago. `noteSlots` = 32, so a
  stolen, released or retriggered voice fades in its own slot; only when all 32 are busy (more than 16
  fades started within 5 ms) is the quietest fading voice cut, and counted (`notesCut`).
- `noteFadeMs` = 5 ms (`declickMs`; the single sound's equal-power curve) for note-off, steal, retrigger
  and all-notes-off, then exact silence. A note starts at its clip's first frame without a fade.
- One voice per key (a retriggered key or slice key fades its previous voice). Master volume applies.
- Velocity (provisional, owner): `velocityGain (v)` = (v/127)², i.e. 40·log10(v/127) dB (127: 0 dB,
  100: −4.2 dB, 64: −11.9 dB, 1: −84.2 dB). Linear is the alternative.
- Rule 3: clips must be complete (`noteOn` refuses null, empty or still-loading clips on the calling
  thread); a voice's reference goes back through the existing retire queue and is dropped in
  `collectGarbage` (message thread). The command queue grew from 64 to 255 entries.

**App.** `AppModel::playEditorNote/releaseEditorNote/editorNotesSounding/editorNoteSounding/editorNoteGain`.
`EditorHost` tracks the keys held (note → velocity) and the notes waiting for a clip per note, gives
each window its own engine keys, and plays each note at `velocityGain` of the velocity the window reports
(MIDI's; the computer keys' fixed 100; the on-screen keys' by where the key is pressed, 13 to 127, which
Stream C's window already shows). A key still takes over from Play; Play, Stop and closing release the keys.

**Tests (all at `1edb60b4`, cloud workspace, Linux, GCC, RelWithDebInfo; through svbuild/svtest).**
- libs, `-L notes`: 8/8 passed (assertions: curve 261, chord 19, velocities 12, release 2,119, steal and
  retrigger 53, cut 39, independence 21, real-time 14). The chord equals the analytic sum of its clips within
  1e-6; each velocity's output equals clip × (v/127)² within 1e-7; release reaches exact zero after
  241 frames at 48 kHz; steal and retrigger steps stay within the analytic bound (a cut would step 0.5).
- Rule 3 (`[engine][rt][notes]`, the hooks first proven to count an allocation, free, lock and file
  open in that binary): 112 audio blocks, 114 notes started, 12 stolen, 0 cut, up to 16 at once; on the
  audio thread 0 allocations, 0 frees, 0 locks, 0 waits, 0 file I/O. Each test checks that every clip's
  reference returned (use_count 1 after `collectGarbage`).
- libs, `-L "engine|keyboard"`: 32/32 passed (the existing engine tests and Stream C's 4 keyboard tests).
- tsan, `-L "engine|editor|keyboard"`: 119/121 passed, 0 ThreadSanitizer reports; failed: the intended
  S-5 harness, and "A long MP3 starts playing before it finishes decoding" (its 30 s wait for a 13-minute
  MP3 to finish loading ran out under TSan with the S-5 harness in parallel; ClipLoader is unchanged and the
  test uses no AuditionEngine). Run alone (`-R`), it fails the same way (no report): CI's macos-tsan job excludes exactly this test
  (KI-44, TSan slows code 5 to 15 times); it passes in the normal libs run below.
- gui build; `--editor-selftest`: 49 checks, 0 failed (6 new: the computer key's gain at velocity 100, the
  MIDI note's at 90, a two-note MIDI chord sounding as two engine voices, its gains 1.0000 and 0.0992 for
  velocities 127 and 40, one released while the other plays on, then none); `--integration-selftest`: 35
  checks, 0 failed (tools/integration/gui_sanitizer_runs.sh on the plain gui build, xvfb).
- libs whole suite: 590 tests: 585 passed, 2 skipped (the two export tests that need a real
  read-only or full volume), 3 failed: exactly the intended key/0.3.0, editor S-5 harness and
  ai_dsp_port_validation_report.

**Open (for the owner or Stream C).** The velocity curve is provisional. The on-screen keyboard lights, and
the information line names, only the last key pressed (`EditorWindowA::playNote` keeps `keysOn = { note }`,
Stream C's window). The brief asked for a fixed default velocity for the on-screen keys; they already send a
velocity by click height, which the window displays, so the host applies it rather than override a shown
value (a fixed value would need a change in Stream C's window). Note clips cached at one device rate are not
remade if the device rate changes (Stream C's cache, unchanged).

## Integration item: virtual samples in folders and collections (14 December 2026)

**Branch:** `integration-work/A-virtual` from `a28d83f0`. **Asked by** the lead: slices and edited versions could
be made but not used. The approved design covers their use inside collections (screen 07: "16 originals, 2
virtual"; doc 10: drag the editor's tile into a folder, virtual samples rendered on demand, an offline badge when
their source is offline). Where virtual samples appear outside collections is the owner's question; nothing of
that is built. **Commits:** `aa5d9881` (hook in Stream C's window), `e5dc0e65` (app), `22632dbe` ("Put them in"), `68842f67`
(merge of `origin/integration/2026-12-14` at `04dfa964`, the Spectrogram tab), `620152a7` (What Works text).

**What works now.**
- **Listing** (Stream B already listed them in a saved order, with their own name, `out_*` length, root and tempo
  and the source's category and library state). Added: the virtual marker, the offline badge in the grid, and no
  "Review" on virtual rows.
- **Audition** (click, arrow keys, Space; `AppModel::auditionVirtual`):
  - refused first, with the reason in the status, when the recipe does not render (`render::checkRenderable`'s
    message), the source's library is offline, the file is missing or behind an absent alias target, or the
    catalogue's PCM hash differs from the recipe's;
  - otherwise rendered on a worker (`startWorker`): the source is decoded through C1, or the one decoded last is
    reused (at most 64 MB); `EditorDocument::processedClip` renders, verifies the PCM against the recipe and
    resamples to the device rate; the clip is played by the engine's single sound;
  - **cache: in memory, not C6.** The C6 render store is in Stream F's `sv_export`, which the app does not link.
    Up to 256 MB, least recently used first, keyed by the C4 render key (`FileRenderer::keyFor` on the recipe's own
    source description, default settings) and the device rate.
  - Rule 3: the engine is unchanged. The audio thread only reads clips and returns them through its retire queue;
    an evicted clip that is sounding keeps the engine's own reference.
- **Opening:** ⌘E or a double-click on a virtual row opens the editor on that virtual sample's current version
  (`EditorHost::openAsync (…, virtualId)`); ⌘E again brings it forward.
- **Adding:**
  - The editor's tile is available. Dragging it onto a sidebar folder or collection is an in-app JUCE drag
    (EditorHost is a `DragAndDropContainer`; the Sidebar a `DragAndDropTarget`, with the refusals it gives samples).
    It adds the editor's virtual sample as one organisation step (`AppModel::addVirtualSamples`). With unsaved
    changes, or before the first save, it asks "Save before adding?" and saves as the window's Save does.
  - "Make slices?" offers **Put them in**: no folder or collection by default (as before), or any folder,
    collection or project; the slices made are added there as one more step. Without it, a slice could not
    reach a collection: the tile needs the slice open in the editor, which needs it in a collection.
- `startWorker` drops finished jobs before adding one.

**Hooks in other streams' code (recorded).** Stream C: `WavTile::internalDrag` and `EditorWindowA::tileDrag` (two
members, three lines; nothing changes when the host does not set them). Stream B's sidebar code in `app/gui/Panels.cpp`:
the four `DragAndDropTarget` methods, `planVirtualDrop` and `onEditorTileDropped`; the `tag` lambda accepts no icon.

**GUI deviations for the owner (no mockup draws these).**

| # | Where | In the app | Why |
|---|---|---|---|
| AV-1 | Browser, a virtual row | List view (saved order): a text-only "Virtual" tag in the sky outline of B's "Linked" tag, in the rating's place when the row is narrow. Grid and cards: "Virtual" in sky where catalogue rows show "Review". Compact and waveform views: no marker (they have no tag slot) | The marker the lead asked for, kept minimal; a linked one keeps B's "Linked · in N places" |
| AV-2 | Browser, a virtual row whose source is offline | List: B's amber "<library> offline" tag; grid and cards: "Source offline" in the warning ink; the name dimmed as for any offline row | doc 10's offline badge |
| AV-3 | Grid and cards | A virtual row never shows "Review" | It carries its source's category without a confidence, so it read "Review"; the Review queue holds catalogue samples |
| AV-4 | "Make slices?" | A "Put them in" box: "Not in a folder or collection" (default) and every folder, collection and project with its path | The only way for a slice to reach a collection (above) |
| AV-5 | The editor's tile ("Drop on a sidebar collection") | Drags into the main window's sidebar only. Dragging out to a DAW or the Finder still needs a rendered WAV in the render store (C6, Stream F) | Stream C's GUI-DEVIATIONS I-2 still says the tile is unavailable (Stream C's file, not changed here) |
| AV-6 | Double-click | Opens the editor on a virtual row only; a catalogue row keeps Phase 1's behaviour (its click auditioned it) | — |
| AV-7 | Inspector | Selecting a virtual row shows no Sample tabs (B's behaviour, unchanged); a refusal or a render in progress is in the top bar's status | — |

**Tests (cloud workspace, Linux, GCC, RelWithDebInfo; through svbuild, svtest and svrun).**
- `--integration-selftest`: 66 checks, 0 failed, 19 of them new. In order:
  - the tile dropped through the sidebar's real drop handler: refused on a smart folder; on the collection,
    with an unsaved change, "Save before adding?", then Save and Add (a version saved, the item added);
  - "Make slices?" with "Put them in" the collection: the new slice is in it;
  - two slices added; a recipe the renderer refuses added; the browser's five virtual rows with their fields;
  - audition: the length equals an independent render of the slice (0.7062 s against 0.7062 s); again from the
    cache (1 render made, 1 kept); the refused recipe and an offline source play nothing and say why;
  - ⌘E opens the slice's current version, and again brings it forward;
  - Edit › Undo removes the additions newest first; the source is unchanged (xxh3-128 7f466558ab8a247bafae098d98cd1457).
- `--editor-selftest`: 53 checks, 0 failed at `22632dbe` (unchanged; its Make Slices step keeps the default);
  54 after the merge (Stream C's Spectrogram check).
- At `22632dbe`, before the merge: gui suite 592 tests, 3 failed (exactly the intended key/0.3.0, editor S-5
  harness and ai_dsp_port_validation_report), 2 skipped (the real-volume export tests). Under **gui-asan**
  (ASan and UBSan): editor 53/0, integration 66/0, evidence exit 0, 0 sanitizer reports.
- At `620152a7`, after the merge: gui suite 598 tests, 3 failed (the same three), 2 skipped. Editor 54/0,
  integration 66/0, evidence exit 0 (plain gui build). Under **gui-tsan**: editor 54/0,
  integration 66/0, evidence exit 0, 0 ThreadSanitizer reports (the audition render worker and its hand-over
  are new threading in the app; the engine is unchanged).

**Open.** Where virtual samples appear outside collections (owner's question; virtual sample discoverability is in
Stream A's scope since D-51, 15 December; nothing of it is built here). The tile's drag out to a DAW (C6, Stream F).
GUI-DEVIATIONS I-2 (Stream C's file) to be reworded: "the WAV drag tile drags the virtual sample into a sidebar
folder or collection; dragging a rendered WAV out waits for the render store". A double-click is not exercised
by the self-test; it calls the same path as ⌘E.

## D-51 item: SONIC-VAULT 0.2.0 Integrated Beta Test 1 (15 December 2026)

**Branch:** `integration-work/A-beta` from `98750919` (the integration head with SQLite 3.55.0, ADR-0029).

**Owner questions** (`docs/parallel/owner-questions/A.md`, first pushed at `6a504697`): A-Q1 to A-Q8, with images
in `docs/parallel/owner-questions/A/`.

**Version** (`7307cfa4`).
- Project version 0.2.0; `SV_BUILD_NAME` "Integrated Beta Test 1" (`cmake/SvBranding.cmake`), shown in About This
  Build and What Works in This Build.
- The disk image `SONIC-VAULT-0.2.0-Integrated-Beta-Test-1-<commit>-macOS.dmg`: CI reads the version and the name
  from the CMake files, and the step fails if either is missing.
- The read-me is rewritten for the beta test. The owner guide is renamed.
- Nothing else assumed 0.1.0 (`--build-info` prints the version; `check_packaged_app.sh` reads only the commit and
  the schema).
- The Collections tab's and the Recipe tab's stale "Phase 2/3" texts are corrected (not in any baseline).
- `beta/0.1.0-phase1` and the Phase 1 guide are untouched.

**SQLite 3.55.0 evidence package** (`docs/parallel/SQLITE-3.55.0-ACCEPTANCE.md`).
- KI-73's facts and affected versions.
- **No test reproduces the race** (a timing race). A guard test is new (`1f7ef1ae`): 3.51.3 or later in pinned builds,
  skipped with the system SQLite.
- PR #14's run 49201733924, read from its job logs.
- Integration run 17 (49446656675, `e1db3339`), read from its job logs: the guard test passed on macOS, macOS TSan,
  Linux ASan and Windows, all on "SQLite 3.55.0". Each job failed only the three intended tests.
- Not run: a local build on 3.55.0, and so the downgrade check. The local asan build was dropped under the
  throughput rule; the procedure is in the package's section 6.

**KI-72** (`ea7a89ee`).
- The second failure was `hdiutil create` while other disk-image tests ran `hdiutil` in parallel.
- Now: one `hdiutil` call at a time across test processes; `hdiutil`'s message kept; create and attach tried again
  only on transient system errors (as `make_dmg.sh`); detach rule unchanged. A new test of the rule runs on Linux too.
- Run 17 (49446656675): both KI-72 tests and all five disk-image tests passed in both macOS jobs: SV-R38's two (APFS
  volume; external-drive audition), SV-R42's and SV-R44's two mounted-alias tests. No create or attach was retried (no `[KI-72] hdiutil …
  attempt` line in either log). One clean run is not yet evidence of a fix.

**D-42** (`de3f5d67`, the note's section 9).
- Eight hosted macOS runs with the diagnostics: interface write waits at most 13.8 to 44.4 ms; no interface
  checkpoint.
- Platform stalls seen: 375.7 ms of scheduling; 39.7 ms of file calls inside a scanner transaction. This is the
  long-wait mechanism at a smaller scale.
- The cause of the 1,092.92 ms is still not established. The limit is unchanged.

**Candidate screenshots for A-Q3** (`f7e9ba67`). `--candidate-texts` draws the proposed texts in the screenshot mode
only; the default drawing is unchanged.
- Rendered on 15 December at `38a54b92` (Linux, xvfb, CI's screenshot command). Without the switch, all 7 main
  renders are pixel for pixel the Linux baselines. With it, only the two texts change.
- CI's comparison still passes the candidate renders: mean 0.18, 0.15 % of pixels; `main-grid-search.png` 0.10,
  0.07 %; limits 1.5 and 0.5 %. So a text change of this size is not caught by the screenshot check alone. Reported
  in A-Q3 and to the lead; the tolerance is unchanged.
- Images: `docs/parallel/owner-questions/A/aq3-now-and-proposed.png`, `aq3-proposed-main-list.png`.

## INV-01's macOS abort in integration run 20 (found 15 December, reproduced 22 December 2026)

**What happened.** Run 20 (49467193172), macOS arm64 job 152278893955: test 37, "Scanning a library: discovery, analysis,
resolution, search text, peaks, and originals untouched (INV-01)", ended "Subprocess aborted" with
`libc++abi: terminating due to uncaught exception of type std::__1::system_error: mutex lock failed: Invalid argument`,
reported after `test_library.cpp:190` with 32 assertions passed. It passed in run 19 and, in run 20, on Windows and Linux.

**Cause: a defect in the test, not in the scanner or the app.**
- The test's audition block declared its `ClipLoader` first and the mutex, condition variable and counter its callbacks use
  after it. It made three requests, waited for one callback and left the block, so those three were destroyed before the
  loader.
- A request still loading at that moment calls back from the loader's thread (the early hand-over at `ClipLoader.cpp:165`, or
  inside `~ClipLoader` when the destructor stops the load). That callback locked the destroyed mutex. macOS's mutex refuses
  that (`EINVAL`, then the abort); Linux's and Windows's do not, so they passed silently.
- The app is not affected: its loader callbacks capture only the model's shared `alive` flag and post to the message thread.

**Fix** (`7a837899`; in the integration branch from `1a58ba3b`, 22 December, not before). The callback state is declared before the loader in INV-01
and in every other loader test with that order (`test_discovery.cpp`, `test_engine.cpp`). No check changed. Regression
test: "ClipLoader: a request still loading when the loader is destroyed calls back inside the destructor, never after it"
(`test_engine.cpp`; deterministic, slow reads).

**Reproduced and verified locally** (22 December; cloud VM, 2 cores, GCC 13.3, `tsan` kind, libraries only, system SQLite
3.45.1; `ctest -R "Scanning a library: discovery" --repeat until-fail:N` beside one busy-loop process; `svbuild`/`svrun`):
- **Before the fix** (`test_library.cpp` as at `0b3bd827`, everything else at `7a837899`): 200 repeats asked, stopped at the
  168th: `WARNING: ThreadSanitizer: data race`. The loader thread's callback (`test_library.cpp:261`, from
  `ClipLoader.cpp:165`, holding the test's mutex) used the condition variable that the main thread had destroyed at the
  block's end (`test_library.cpp:264`). 167 passed first: about 1 in 170 here.
- **With the fix** (`7a837899`): 100 of 100 passed, 0 ThreadSanitizer reports.
- gui build (no sanitizer), 15 December: the regression test 20 of 20, INV-01 20 of 20, the 33 engine, audition, alias and
  INV-01 tests all passed.
- The macOS abort itself was not reproduced here (it needs macOS's mutex check).
- **Correction (22 December).** An earlier version of this record said the fix was in integration runs 21 and 22. It was
  not: `git merge-base --is-ancestor 7a837899 0d4aeed0` fails. Those runs ran the old test and passed by chance (about 1 in
  170 here). They say nothing about the fix. The evidence is the TSan report on the old test and its absence on the new.
- **State: fixed in the tests; the macOS abort itself not reproduced.** Not closed until macOS CI has run the fixed test
  repeatedly.

**Proposed known-issue entry (for the lead to number):** "INV-01 (`test_library.cpp`) aborted once on macOS (run 20, job
152278893955, `mutex lock failed: Invalid argument`). Test defect: loader callback state declared after the `ClipLoader`.
Reproduced under TSan on the old test (1 in 168); fixed in the tests in `7a837899` with a regression test; app unaffected; the macOS abort itself not reproduced. Open
until macOS CI has run the fixed test repeatedly."

## Worker callbacks and what they outlive: search after the INV-01 abort (22 December 2026)

**Tests** (whole tree searched: every `ClipLoader::request`, `OrganisationWorker` call, `SmartEvaluator::start`,
`ThreadPool::submit`, raw `std::thread` and `std::async`, and the global test hooks). Fixed, with no check changed:
- `tests/unit/test_engine.cpp`, "Unwritten frames never reach the output": the flag its loader callback sets was declared
  after the loader.
- Stream B's `tests/streams/organisation/test_worker.cpp` (7 places) and `test_slices.cpp` (1): the promise a worker's
  done callback fulfils was a local captured by reference; the scope could end (a wait that timed out, or straight after
  `set_value`) while the worker thread was still in the callback. It is now shared and captured by value, as
  `test_slices.cpp` already did for its check.
- Already fixed in `7a837899`: INV-01, `test_discovery.cpp` (2), `test_engine.cpp` (6).

**Found correct:** `test_organiser.cpp`'s two `SmartEvaluator` uses (state declared outside the evaluator's block); the
scanner's test hooks (set in `ScanOptions` before the scanner exists, so what they capture is older than the scanner); the
volume, link and migration hooks (called on the calling thread and cleared in the same test).

**Left, recorded:** in `test_worker.cpp` the progress callbacks of one check and two restores still capture locals by
reference. They are called only before the done callback, which the test waits for, so they are safe unless that
five-minute wait times out (the test has then failed anyway). Raw `std::thread`s in tests are joined at the end of their
test; a `REQUIRE` that throws before the join ends the process (a failing test becomes an abort), in 17 places.

**The app: every callback run on a worker thread that captures `this` or a reference** (all judged safe; the rule that
makes them safe is `AppModel::~AppModel`'s: every job is waited for before any member is destroyed, checked by
`TeardownCheck`):

| Where | Captures | On the worker thread it touches | Why safe |
|---|---|---|---|
| `AppModel.cpp:134` waveform service's ready callback | `this`, `pending`, `flag` | only `pending` (shared) | `this` is used only on the message thread after `flag` is checked |
| `AppModel.cpp:177` simulated audio output thread | `this` | `engine`, `simulatedRunning` | joined in the destructor (`:232`) before members go |
| `AppModel.cpp:543` interface counts | `this`, `flag` | its own connection, `flag` | `this` only on the message thread after `flag` |
| `AppModel.cpp:633` result count | `this`, `flag` | its own connection and search engine | as above |
| `AppModel.cpp:1315` smart folder evaluation | `this`, `flag` | nothing of the model | as above; the evaluator is reset first in the destructor |
| `AppModel.cpp:2073`, `:2102` organisation backup and undo | `this`, `flag` | nothing of the model | as above |
| `AppModel.cpp:2292` library check | `this`, `flag` | its own connection | as above |
| `AppModel.cpp:2665` revalidate a path | `this`, `flag` | its own connection | as above |
| `AppModel.cpp:2820`, `:2881` audition loader callbacks | `this`, `flag` | nothing of the model | `this` only on the message thread after `flag`; the loader is a member, destroyed (and its thread joined) with the model |
| `AppModel.cpp:3026` virtual sample render | `this`, `flag` | copies only | as above |
| `Evidence.cpp:85`, `:141` performance checks | `this`, `flag` | a local result, its own connection | `perfThread` is joined in the destructor; `this` only after `flag` |
| `Evidence.cpp:978` report | `this`, `flag` | its own connection | waited for with `background` |
| `LibraryHealth.cpp:676`, `:701` | `[=]` (copies, and `this`) | its own connection, copies | waited for with `background` |
| `EditorHost.cpp:91` decode for the editor | `&model`, `alive` | `EditorDocument::decode` only | `model` is used only on the message thread after `alive`; a model job, waited for |
| `EditorHost.cpp:153` spectrogram jobs | `this` | (called on the message thread) starts a model job | the window is a member of the host |

Callbacks that capture no `this` on the worker (safe pointers or copies): `EditorHost.cpp:288, 327, 469, 486`,
`ExportSheets.cpp:442, 492, 584, 652, 1942`, `SimilarPanel.cpp:455`, `AppModel.cpp:1285, 2543, 2598, 2640`.
One fragile point, not a defect today: these all depend on the destructor's waits staying first; a new member with its own
thread must be added to them.

## Organisation screens 01 (deviations 7 to 9) and 07 (deviation 4) in Stream A's components (22 December 2026)

Branch `integration-work/A-beta5`. Record: `design/organisation/compare/README.md` (rows updated).
- **01/7 rail and 07/4 tab: built.** The rail's highlight and the highlighted tab follow what is browsed
  (`MainComponent::syncChromeToSource`; no database work). Integration self-test: 4 new checks (94 ok, 0 failed).
- **01/8 scope control: not changed.** It is SV-R43's; the organisation mockups omit it. Candidate render behind
  `--candidate-no-scope` (off by default); owner question A-Q9.
- **01/9 audition bar: nothing to build.** The key labels differ only by the note-naming setting; the text is A-Q3; the
  volume and tempo button are the approved Phase 1 bar's. Owner question A-Q10.
- **Screenshot baselines** (Linux, this branch, CI's command): all 7 Phase 1 baselines are pixel for pixel unchanged, so
  none needs re-capturing for what was built. Under A-Q9 a or b: none. Under A-Q3: all 7 (6 for the keyboard text). Under
  A-Q10's alternative: all 7. The organisation comparison images (`design/organisation/compare/*`, not baselines) would
  change for screens 01 and 07 when Stream B next regenerates them; they were not regenerated here.
- Renders for the owner: `docs/parallel/owner-questions/A/aq9-screen01-rail-and-scope.png`, `screen07-tab-highlight-now.png`.

## Review of Stream B's and F's hooks in Stream A's files; the exit rule's guard (22 December 2026, `integration-work/A-beta6`)

**Reviewed:** `AppModel::buildManualOrder`, `manualRow`, `moveManualItem`, `Browser::paintItem`, `previewReorder`,
`endReorderPreview`, `reorderChipBounds` (Stream B); `AppModel::playEditorClip (startFrame)`, `Sidebar::onExportNode`,
`onExportLibraryFolder` (Stream F). All run on the message thread; none starts a thread.

**Defects found and fixed** (`43581aea`):
1. **The selection jumped to the first row after any organisation change in a folder or collection** (a rename or a rating
   in a virtual sample's Info tab, an undo): `afterOrganisationChange` lists the source again and `runQuery` selects row 0.
   With Stream B's sorted view a renamed row also moves. The inspector then showed another row, and the next edit would
   change that one. Found by reading the code; not shown on the old build. Now the selection stays on the same row, matched
   by id and kind together, in `afterOrganisationChange`, `refresh`, `afterEdit` and `moveManualItem`.
2. **Row ids are not unique in a saved order:** a virtual sample is listed as minus its id and a reference not found as
   minus its own id, so two rows can share an id. Selection was matched by id alone; it is matched by id and kind now.
3. **A stale list:** when the browsed node stopped listing its own items (it was removed, or gained a sub-folder), `refresh`
   and `afterEdit` kept the old rows. They list the source again now.
4. **The highlighted Collections tab depended on the sidebar's visible rows** (my own, of 22 December): with the
   collection's group folded it fell back to Browse. The model answers now (`AppModel::sourceIsCollection`, asked of the
   Organiser once when the source is set).

**Found correct:** `moveManualItem` refuses in the sorted view and for a reference not found; `previewReorder` checks its
indices; `playEditorClip`'s start frame is clamped on the audio thread (`AuditionEngine::startVoice`; unit test added); the
sidebar's export actions run from the sidebar's own menu, like its other actions.

**Left, recorded:** a row drag in the saved order keeps row indices from mouse-down to mouse-up; if the list is made again
during the drag (a scan finishing, an edit elsewhere) the drop is applied to whatever rows are at those indices then.
`moveManualItem` checks the bounds, so nothing is corrupted, but another row could move. Not reproduced; Stream B's to
decide (end the drag when the list changes).

**The exit rule's guard.** A job still running after the destructor's waits, or when the members are destroyed, is logged
as an error always and stops the process in self-test, measurement and screenshot modes
(`AppModel::abortOnTeardownViolation`). `tests/unit/test_layout.cpp` ("AppModel's exit rule…") reads the source: the
destructor's eleven steps in order, every thread and future member waited for and counted, the teardown check the last
member. It cannot see a new member that hides its thread inside another class.

**Raw threads in the tests:** 27 found (not 17: my earlier count missed 10). One had a `REQUIRE` between start and join
(Stream E's `test_library_similarity.cpp`, three reader threads): the condition is now evaluated before the joins and
required after them. The other 26 join before any `REQUIRE`.

**Checks** (gui build at `43581aea`, Linux, system SQLite 3.45.1): integration self-test 100 ok, 0 failed (6 new checks);
editor 60, 0; evidence exit 0; 39 of 39 touched ctest cases (engine, audition, layout, similarity service, the exit rule).
The whole suite was not rerun locally.

## KI-74: the ClipLoader lifetime test failed once on macOS (run 50962910116); cause and fix (22 December 2026)

**What happened.** Integration run 50962910116 (head `9b458182`), macOS app job 157329454161: test 78, "ClipLoader: a request
still loading when the loader is destroyed calls back inside the destructor, never after it", failed at
`tests/unit/test_engine.cpp:1173`: `REQUIRE( calls == 1 )`, "2 == 1". It passed on macOS in runs 23 and 24 and on Windows
and Linux in that run.

**Cause: the test's assumption, not the loader.** The test started a long file's load with 0.1 s added to each block
read, slept 60 ms and required that this request had not called back. A request calls back when enough is loaded to start
playing (the early hand-over, `ClipLoader.cpp` `publish`): here after the first block, about 0.1 s after the load begins.
On a loaded runner the 60 ms sleep took longer than that. The second callback was that request's one legitimate callback,
not a duplicate. From the code a request calls back at most once: `publish` sets `handedOver`, and `run()` calls back at
the end only when `handedOver` is false; a cached hit calls back once and loads nothing.
- **AppModel is not affected.** It gets no duplicate callback and none after its loader is destroyed. (Its callbacks hold
  only the shared `alive` flag and post to the message thread; see the table above.)
- This also sharpens the INV-01 record: the callback that reached the destroyed mutex there was this early hand-over (the
  TSan trace shows `ClipLoader.cpp:165`), from a request still loading when the test's block ended.

**Reproduced.** Not by load alone on Linux: 150 of 150 passed beside 12 busy-loop processes (gui build, 2 cores). With the
test's sleep lengthened from 60 to 150 ms (an experiment, not committed) it failed 1 of 1 with the same message,
`REQUIRE( calls == 1 )` … `2 == 1`. So the failure is what a sleep longer than about 0.1 s gives; that the macOS runner's
sleep was that long is inferred, not measured.

**Fix** (`2e024686`, `integration-work/A-beta7`). Nothing depends on a sleep now. The test waits until the load has begun
(a new test-only counter, `ClipLoader::loadsBegunForTests`), and each block takes 1.5 s, so the destructor arrives during
the first block. It is stricter: callbacks are counted for each request (exactly one each), the second must come inside the
destructor, none after it. A second test: a request handed over early is not called again when its load is stopped.
Not covered by a deterministic test: a request the loader had not begun at destruction (dropped without a callback).

**Verified locally** (Linux, cloud VM, 2 cores, GCC 13.3): both tests 60 times each beside 8 busy loops, gui build: 120 of
120; under ThreadSanitizer (`tsan` kind, 40 times each beside 4 busy loops): 80 of 80, no report; the 21 engine, audition
and INV-01 tests: 21 of 21. The tsan build is deleted. **Not verified on macOS:** anything; the next integration run's
macOS jobs are the check, and one pass will not be proof (the old test passed there in runs 23 and 24).
