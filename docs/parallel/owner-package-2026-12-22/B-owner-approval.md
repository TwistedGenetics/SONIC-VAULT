# B. Owner approval package

Revised 22 December 2026 for D-54. Item numbers are unchanged from the first version (1 to 41 are the consolidated owner
items; 42 to 46 are new since). The items are now in three parts:

- **Part 1: needed before Beta Test 1 (8 items).** Each changes what the beta contains or whether it can be delivered.
- **Part 2: best answered while you test the beta (27 items).** Each is already built on the recommended answer; testing it is the easiest way to decide. None blocks the beta.
- **Part 3: can wait for later stages (11 items, and the release approval itself).** Your time, your Mac, paid licences, or work after the beta.

Reply by number, for example "1 yes, 3 b, 42 b". Nothing is treated as approved until you say so. "Q" numbers are the
15 December package's. Previews are PNG files on the integration branch under `docs/parallel/owner-questions/<stream>/`.

## Part 1. Needed before Beta Test 1

**ANSWERED by the owner, 22 December 2026, 18:37 (D-58): 3 b, 42 b, 43 b, 45 yes, 46 yes, 32 yes, 1 yes, 2 b. Not to be asked again.**

**The current version of these eight is [ESSENTIAL-8.md](ESSENTIAL-8.md)** (D-55, D-56). It differs from the table below in two recommendations:
item 43 is now (b), a 115 % interface setting before the beta, because the rendered comparison showed it needs little layout work;
item 2 is now to keep the repository public until the beta is out, then make it private.

| # | Decision | Recommended, and why | If you choose otherwise | Preview |
|---|---|---|---|---|
| 3 | **Near-duplicate suggestions in the beta (Q50).** They are wrong far too often on tonal one-shots (7 in 100 right on a 10,000-sound generated set). (a) on, labelled experimental; (b) **off by default**, with a switch in the Similar tab to turn them on; (c) no similarity at all. Also: should "Repitched copy / Same sound, other note" (the same kind of unproven method) go under the same switch? | **(b), and yes.** Exact matches ("Identical file", "Same audio") and Find Similar stay on because they are reliable by construction; the unproven suggestions cannot mislead you unless you ask for them. Nothing is ever deleted, moved or changed in any option. | (a): the beta shows many wrong pairs, clearly labelled. (c): you cannot test any similarity work. | `E/similar-tab.png` (on), `E/similar-tab-near-off.png` (off); sent with this package |
| 42 | **Vintage sampler styles while unreviewed (C-18).** SP-1200, MPC60 and S1000 styles work but have not been independently reviewed, and two of their targets were changed after measurement. (a) on, with a tooltip and a known-limitations line (built now); (b) on, with a visible "not reviewed" badge; (c) off until reviewed. | **(b).** A tooltip is easy to miss; a badge keeps them testable and honest. About an hour of work. | (a): no further work. (c): you cannot hear them in this beta. | None yet; a badge preview is drawn if you choose (b) |
| 43 | **Text size (S3-1).** The approved design uses 13.5 to 15 px text and the app follows it; you have said small on-screen text is hard to read. (a) keep the approved sizes for Beta Test 1, add a "Larger text" setting afterwards; (b) add the setting **before** the beta; (c) raise the sizes everywhere. | **(a), unless the current sizes would stop you testing.** Look at the main-window preview at actual size on your Mac's screen to judge. | (b): every screen is laid out again and re-tested; the beta is later (estimate: one to two days). (c): every approved screenshot changes and needs your approval again. | `tests/gui/baselines/macos/main-list.png`; sent with this package |
| 45 | **Mono export unavailable in Beta Test 1 (new).** Channel conversion met every target but one, which failed as written at 19 of 8,820 frames of one test file (floating-point rounding); the reworded target is with ChatGPT. | **Approve as a known limitation.** Stereo and multichannel files export as they are. It is switched on as soon as the reviewer accepts. | Wait for the review before the beta: the beta is later by however long the review takes. | None |
| 46 | **Time stretch and pitch shift that keep length unavailable in Beta Test 1 (new).** No algorithm tested passes the agreed quality criteria (WSOLA, a phase-vocoder variant, Signalsmith Stretch and Bungee were measured). Repitching by resampling, as a sampler does, works. | **Approve as a known limitation.** A wrong-sounding stretcher labelled as working would be worse than none. | No alternative exists today: nothing passes. | None |
| 32 | **Phase 1 screens (Q9, Q75, Q76, Q19).** Two approved screens still say features "arrive in Phase 3", which is now false; the organisation mockups also omit the scope control and draw a different audition bar from the approved Phase 1 design. | **Correct the two texts; keep the scope control; keep the Phase 1 audition bar.** Correcting the texts re-captures all 7 Phase 1 reference screenshots, which you then approve by eye. | Leave the texts: the beta shows two false sentences (listed as a known limitation). | `A/aq3-now-and-proposed.png`, `A/aq9-screen01-rail-and-scope.png`; the first is sent with this package |
| 1 | **Beta branch (Q5).** When you approve a candidate, may the lead create `beta/0.2.0-integrated-test-1` at that commit? | **Yes.** It only names the commit; Phase 1's beta, `develop` and `main` stay untouched. This is not the release approval, which you give separately on the beta gate package. | The beta exists only as a CI artifact, which GitHub deletes after its retention period. | None |
| 2 | **Repository visibility (Q1).** It is public; D-04 and D-21 say private. Only you can change it. **Cost:** GitHub Actions is free while public and billed once private (macOS minutes count ten times). | **Make it private once you have set an Actions budget**, or keep it public knowingly until after the beta. Either way, tell me which. | Public: the source and every record are readable by anyone. Private without a budget: CI can stop mid-beta. | None |

## Part 2. Best answered while you test the beta (none blocks it)

**Correction, 22 December 12:23:** this part first said every item was already built on the recommended answer. Checked in the
code, that is wrong for four: 21, 22, 25 and part of 34, now marked. The others are built as recommended. If you change one, it is
changed after the beta.

| # | Decision (as built) | Recommended | If you choose otherwise |
|---|---|---|---|
| 10 | **Q7.** Marks for virtual samples: "Virtual" tag, offline badge, "Put them in", tile drag into the sidebar. | Approve. | Reworked to your notes. |
| 11 | **Q8.** Virtual sample Info tab: name, rating, favourite, colour, notes. | Approve. | Reworked. |
| 12 | **Q30.** Spectrogram view. | Approve. | Reworked. |
| 13 | **Q31.** Panels for fades, gain, EQ bands and width. | Approve; fade handles on the waveform later. | Reworked. |
| 14 | **Q32.** Slices become virtual samples; new slices go in no collection by default. | Approve. | A default collection is added. |
| 15 | **Q34.** Six editor differences from the mockup; "load" for versions. | Approve; an A/B view later. | An A/B view is built first. |
| 16 | **Q21.** Portable collections (`.svcollection`). | Approve. | Removed from menus until redesigned. |
| 17 | **Q51.** The Similar tab instead of a separate window. | Approve for the beta. | The separate window is built later. |
| 18 | **Q67.** Export screens 01 to 05 and F's additions. | Approve 01 to 05. | Reworked. |
| 19 | **Q20.** Five organisation defaults from the earlier package. | Confirm all five. | Changed individually. |
| 20 | **Q39.** Editor appearance items A-1 to A-4, A-7. | As built. | Reworked. |
| 21 | **Q6.** Edited samples and slices appear under an "Edited samples" sidebar entry. | (b). **Not built:** today they show only in the folders and collections you put them in. | (a) under their original, or (c) mixed into All Samples. |
| 22 | **Q10.** The editor opens by double-click, right-click menu and ⌘E. | All three. **Partly built:** ⌘E and the Edit menu for any sample; double-click only for edited samples and slices. | Fewer ways to open it. |
| 23 | **Q11, Q13.** Names: "<name> edit", slices "<name> S01"; a marker you move becomes yours. | Yes. | Other naming. |
| 24 | **Q12.** Keyboard velocity: square law (softer at low velocities). | Square law. | Linear. |
| 25 | **Q33.** A Root note field for the keyboard, no zone control yet. | Yes. **Not built:** the root is shown, not editable there. | Zone control added later. |
| 26 | **Q14.** Row command wording. (Dragging rows onto sidebar folders is in Part 3.) | Approve the wording. | Reworded. |
| 27 | **Q15.** Deleted virtual samples go to "Recently deleted" and are never removed for good except by "Delete Now". | Yes. | Automatic final deletion after a period. |
| 28 | **Q16.** An independent copy keeps name, rating, favourite, colour, notes and lineage. | Yes. | " copy" added to the name. |
| 29 | **Q17, Q18.** Smart folders: All / Any inside the sentence; saved searches from the magnifier. | As built. | A separate switch or button. |
| 34 | **Q42, Q43, Q72.** Relative keys shown as a pair; a "Use suggestion" button, nothing filled automatically; existing libraries are measured only when you choose Library › Measure Suggestions. | Yes to all three. **Partly built:** only the last; there is no "Use suggestion" button and no paired keys yet. | (Q72) automatic measuring means about an hour of background work per 100,000 files after installing. |
| 36 | **Q62, Q69.** Pack-QA errors block an export; MPC programs are written only when you tick the box. | Yes to both. | Errors become warnings; programs written by default while unverified. |
| 38 | **Q59, Q60.** Kept renders are deleted after a two-step confirmation; one still used by a pack project cannot be chosen. | Yes. | Moved to the Trash instead. |
| 39, 40, 41 | **Q63 to Q66.** Manifest inside generic packs and beside device packs; kit builder as a sheet with 16 pads; preview A/B level-matched. | Yes to all. | Reworked. |
| 44 | **S3-2.** SFZ and Decent Sampler packs are labelled "Untested in a player". | Keep the wording. | Reworded. |

## Part 3. Can wait for later stages

| # | Decision | Recommended | Stage | Depends on |
|---|---|---|---|---|
| 4 | **Q71.** Run the Finder-alias check on your Mac. | Yes, during your beta testing, at a time you choose. | Beta testing | Your permission on the day |
| 5 | **Q46.** Model evaluation on your Mac. | Not yet. | After the reference set | Item 7 |
| 6 | **Q58.** Similarity benchmark on your Mac. | Yes, later. | After the near-duplicate method is revised | ChatGPT's review |
| 7 | **Q45.** The reference-set plan (about 500 confirmed items, nothing leaves your Mac). | Approve; start after the beta. | After the beta | Stream 2's procedure, reviewed |
| 8 | **Q54.** Judging sample pairs from your own library. | Yes, after the beta. | After the beta | Your time |
| 9 | **Q27.** Which time-stretch libraries may be evaluated (one option is a **paid** licence). | Decide after the comparison is completed. | After the beta | No cost is requested now |
| 30 | **Q22.** Remember the last eight searches between sessions. | Yes. | After the beta | |
| 31 | **Q74.** Backups that carry virtual samples (recipes, versions, slice markers). | Yes. Today the backup dialogue says what is not carried. | After the beta | Proposal, reviewed |
| 33 | **Q41.** Tempo range with a jungle / drum & bass preset (a 174 BPM break can read as 87 today). | A per-library range with the preset; half and double tempo always offered. | After the beta | Stream 2's jungle test cases |
| 35 | **Q44, Q47.** Genre from audio for loops only; personal learning only from your button. | Yes to both. | Later phases | |
| 37 | **Q73.** Pack builder screens for details, naming and variations (previews sent 22 December). | Approve both designs; no cover artwork in 0.2.0. | After the beta unless you approve now | A schema change (the lead's) |
| 26 (part) | **Q14.** Dragging rows onto a sidebar folder to move them. | Add after the beta. | After the beta | Changes a Phase 1 drag |
| Release | **Formal approval of Beta Test 1.** | Asked once, with the beta gate package (commit, test report, review findings, limitations, DMG, checksum, checklist). | At the gate | P0 items and the CI run |
