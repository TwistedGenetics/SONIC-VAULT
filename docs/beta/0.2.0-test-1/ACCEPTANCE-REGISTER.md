# Acceptance register, 0.2.0 Integrated Beta Test 1

Four states, kept apart: **planned**, **implemented** (code and tests here), **automatically verified** (passes in CI on macOS), **owner-accepted** (the
owner tested it on the reference Mac). Nothing moves to the last state without the owner's own result.

## Owner acceptance of `3e40c8d6`, 23 December 2026 (D-59)

| Test area | Result |
|---|---|
| Search and selection | 8 of 8 |
| Categories, root notes and duplicates | 9 of 9 |
| Sample editor and processing | 13 of 14 |
| Ableton, Finder and MIDI | 8 of 8 |
| Collections, pack builder and interface | 10 of 10 |
| **Total** | **48 of 49** |

**Not confirmed:** stereo width (SV-BETA-002). The owner hears no significant difference between narrow and wide.

**Owner-accepted:** exact filename and tag searches; tempo range searches; Shift and Command selection; multiple sample operations; double-click opens the
editor; generic FX categorisation; searchable category menus; manual root note; accepting a conflicting root note; Analyse Selected Samples; exact
duplicates and their review; editor playback and looping; start and end markers; slices (create, edit, remove, undo); independent Save As variations;
export of unsaved processing; dragging processed audio into Finder and Ableton; Ableton and SONIC-VAULT playing together; MIDI hot-plugging and
velocity; collections kept after a restart; multi-sample pack export; ZIP export; originals protected in the tested workflows; larger interface; the old Phase 3
messages gone; stability during the session.

**Not accepted by this result** (not tested or excluded): short-loop tempo (007, off), length-preserving stretch and formants, mono export, near-duplicate
suggestions (off by default), vintage styles as reviewed models, AI suggestions beyond their stated state, commercial release readiness, the new reference
pictures of two screens (the question is open).

## This cycle (D-59 to D-61)

"Implemented" means built and tested in the cloud workspace on Linux, with generated sounds. The macOS column is filled from the CI run of the candidate
([DELIVERY-D61.md](DELIVERY-D61.md)); the last column only by the owner.

| Work | Planned | Implemented | Verified on macOS | Owner-accepted |
|---|---|---|---|---|
| Stereo width through the whole chain, heard while dragging | yes | yes; formula accepted by ChatGPT | simulated device only | **FAILED, 24 December: 0 %, 200 % and live change.** No clicks: pass |
| Finder folders dropped on Libraries | yes | yes, with simulated drops | yes, with simulated drops | yes, 24 December |
| Libraries above, Groups below, one bar, one information panel | yes | yes | yes | yes, 24 December |
| Dividers, nested folders, moving, copying, order, colours | yes | yes | yes | yes, 24 December; folders opening by themselves during a drag **not tested** |
| Own PNG icons on every divider and folder | yes | yes | yes | yes, 24 December |
| Save & Add, new destination folder, tile, recent places | yes | yes, the mandatory scenario included | yes, over two runs; docked editor not testable there | yes, 24 December |
| Edited samples marked, with their own waveform and recipe | yes | yes | yes | reopening: yes, 24 December; the marking itself was not reported separately |
| Pack name in the export window | yes | yes | yes | yes, 24 December, folder and ZIP |
| Clear way to edit an original (SV-ENG-007) | yes | yes, the owner's choice 4 | yes | **no** |
| The 48 accepted checks | | their self-tests pass in the new window | yes | accepted on `3e40c8d6`; focused retest open |

**Owner's retest of `1c54aa3e`, 24 December 2026:** 20 of 24 passed, 3 failed (all stereo width, SV-BETA-002 stays open), 1 not tested. Recorded by ChatGPT in [Review 05](../../parallel/review-05/INDEPENDENT-REVIEW-D61-OWNER-RETEST.md); the owner points to that review in D-62.

## Since then: D-62 and D-63, on `integration-work/d62-lead` (no Mac build yet)

| Function | Built | Tested on Linux | On GitHub's Mac | Owner |
|---|---|---|---|---|
| + on dividers and folders; pack export of a divider or folder | yes | yes | no | design approved 24 December; app **no** |
| Empty folders left out; identical samples once (choice); missing files stop the export; 64 levels | yes | yes | no | decisions R06-03, R06-04; app **no** |
| Save & Add tree, planned folders, sections closed at first | yes | yes | no | decisions R06-05, R06-06; app **no** |
| Open, Locate, Reveal Original; storage; "verified at opening" | yes | yes | no | design approved; app **no** |
| Editor opens silent; Space; Window menu | yes | yes | no | decisions R06-01, R06-02; app **no** |
| Question about unsaved changes on every way out | yes | yes | no | Review 07: pass on Linux evidence; app **no** |
| A newer version saved elsewhere is asked about, both kept (D-64) | yes | yes, two editors | no | **no** |
| Stereo width | formula unchanged; what is heard corrected | simulated device only | no | **FAILED on `1c54aa3e`; retest needed** |
| Notice for little or no stereo; mono output | yes | yes | no | decision R06-07; Review 07: accepted provisionally, new words; the owner looks at it in the app |

## Owner's results for `44b401ff`, 28 December 2026 (D-66)

13 pass, 1 fail, 3 manual checks deferred ([his words](../../parallel/owner-instructions/2026-12-28-d65-owner-results.md)). This replaces the "app **no**" above for the lines named here, and only for these.

| Work | Owner |
|---|---|
| Stereo width: five tests, with live adjustment, A/B and Ableton export (SV-BETA-002) | **accepted** |
| Window menu | **accepted** |
| Groups, folders opening by themselves during a drag, pack export, library after a restart | **accepted** |
| Undo, then Command-Q at once | **FAILED**: SV-ENG-047, corrected on `6cfc4223`, not yet on a Mac |
| Conflicting versions; protection of a deleted edited sample; warning when the source changed | **deferred by the owner: not owner-verified.** Automated evidence stays: Linux, and Mac run 285 |
| SV-ENG-045 (no sound once) | not reproduced; stays open |

Everything not named in his message keeps the state it had. Accepted functions are not given to the owner to test again without a demonstrated regression risk (his testing policy).
