# B. Owner approval package

22 December 2026. 44 items (41 covering 52 of the 76 questions, and three new on 22 December), grouped so most can be answered in one line each. Reply with the item numbers, for example
"1 yes, 2 yes, 3 b, 7 all as built except Q33". Recommended answers are in **bold**. "Q" numbers are the 15 December package's.
Previews named below are PNG files on the integration branch under `docs/parallel/owner-questions/<stream>/` unless a path is given.

## 1. Beta release and repository (4)

| # | Question | Recommended |
|---|---|---|
| 1 | **Q5.** When you approve a candidate as 0.2.0 Integrated Beta Test 1, may the lead create the branch `beta/0.2.0-integrated-test-1` at that commit? Phase 1's beta branch, `develop` and `main` stay untouched. | **Yes.** This is not the release approval itself; that comes with the beta gate package (D-52 §8). |
| 2 | **Q1.** The repository is public; D-04 and D-21 say private. Only you can change it (GitHub, Settings, Danger Zone). **Cost:** GitHub Actions minutes are free while public and billed once private. | **Make it private, after deciding the Actions budget.** A full run is 5 jobs, about 45 minutes wall time; macOS minutes count ten times on GitHub's price list. Until you decide, nothing changes. |
| 3 | **Q50, revised after D-52.** Near-duplicate suggestions are wrong far too often on tonal one-shots (7 in 100 right on the 10,000-sound generated set). What may the beta show? (a) everything, labelled experimental; (b) exact matches ("Identical file", "Same audio") and Find Similar on, **near-duplicate suggestions off** unless you turn on an "experimental" switch; (c) no similarity at all. | **(b).** Exact matches are reliable by construction; near duplicates stay available for you to test but cannot mislead by default. Nothing is ever deleted or changed automatically in any option. The switch is built (default still on until you answer); previews `E/similar-tab.png` (on) and `E/similar-tab-near-off.png` (off). The "Repitched copy / Same sound, other note" section is the same kind of generated-data-only method: say if it should go under the same switch (**recommended: yes**). |
| 4 | **Q71.** Run the Finder-alias check (testing guide §20) on your Mac as part of the beta test? | **Yes**, at a time you choose. |

## 2. Runs on your Mac and your time (5): nothing runs before you say when

| # | Question | Recommended |
|---|---|---|
| 5 | **Q46.** Model evaluation on your Mac: speed, memory and size only now; full evaluation; or not yet? | **Not yet**: wait until the reference set (item 7) exists. |
| 6 | **Q58.** May the similarity benchmark run on your Mac, outside music production? | **Yes, later**, after the near-duplicate method is revised; a date is yours to pick. |
| 7 | **Q45.** Approve the reference-set plan (about 500 confirmed items, at most 5 per pack, everything stays on your Mac, commercial items never train a shipped model), and when to start? | **Approve; start after Beta Test 1**, using the Review tab. Stream D is writing the exact procedure for the reviewer first. |
| 8 | **Q54.** Will you judge a set of sample pairs from your own library (same / not the same) so near duplicates can be measured on real material? | **Yes, after Beta Test 1**; file names never leave your Mac unless you choose. |
| 9 | **Q27.** Which time-stretch libraries may be evaluated: SoundTouch (LGPL, evaluation only, never linked into the app), zplane élastique's evaluation SDK, Rubber Band's commercial licence (**paid**), or none? | **Decide after Stream C's comparison** (quality, performance, licence and cost class), due in this round. No paid licence is requested now. |

## 3. Approve as built (11): each is in the build you will test; previews exist

Answer "all as built" or name exceptions.

| # | Built feature | Recommended |
|---|---|---|
| 10 | **Q7.** Marks for virtual samples (the "Virtual" tag, offline badge, "Put them in", tile drag into the sidebar). | **Approve.** |
| 11 | **Q8.** The virtual sample's Info tab (name, rating, favourite, colour, notes). | **Approve.** |
| 12 | **Q30.** Spectrogram view. | **Approve.** |
| 13 | **Q31.** Parameter panels for fades, gain, EQ bands and width. | **Approve**; fade handles on the waveform later. |
| 14 | **Q32.** Slices made into virtual samples; new slices go in no collection by default. | **Approve.** |
| 15 | **Q34.** Six differences inside the editor (I-1 to I-6); "load" for versions rather than an A/B view. | **Approve**; A/B view later. |
| 16 | **Q21.** Portable collections (`.svcollection`), plus a sidebar right-click entry. | **Approve.** |
| 17 | **Q51.** The inspector's Similar tab in place of a separate "Similar sounds" window for the beta. | **Approve for the beta.** |
| 18 | **Q67.** Export screens 01, 02, 03, 05 and now 04 (previews with A/B), plus F's proposals beyond the approved design. | **Approve 01 to 05**; 06 when built. |
| 19 | **Q20.** The five organisation defaults still open from the earlier approval package (its questions 1, 2, 6, 9, 12), each built as stated. | **Confirm all five.** |
| 20 | **Q39.** Earlier appearance items A-1 to A-4 and A-7 in the editor. | **As C proposes.** |

## 4. Choices in how the app behaves (16)

| # | Question | Recommended |
|---|---|---|
| 21 | **Q6.** Where do edited samples and slices appear outside folders and collections? (a) under their original, (b) an "Edited samples" sidebar entry, (c) mixed into All Samples with a "Virtual" mark. | **(b).** |
| 22 | **Q10.** How does the sample editor open? | **Double-click, a right-click "Open in Sample Editor", and ⌘E.** |
| 23 | **Q11 and Q13 (names).** New edited sample: "<name> edit", "<name> edit 2"…; slices: "<name> S01"; a slice marker you move becomes your marker. | **Yes to all three.** |
| 24 | **Q12.** Keyboard velocity feel: square law (softer at low velocities) or linear? | **Square law.** |
| 25 | **Q33.** A Root note field for the keyboard, with or without a zone control? | **A Root field, no zone control yet.** |
| 26 | **Q14.** Row commands wording in folders and collections; dragging rows onto a sidebar folder to move them (⌥ to copy)? | **Approve the wording; add the drag after the beta.** |
| 27 | **Q15.** Deleted virtual samples: a "Recently deleted" row with Put Back; never deleted for good except by "Delete Now"? | **Yes: nothing is deleted for good automatically** (built provisionally). |
| 28 | **Q16.** An independent copy keeps the same name, rating, favourite, colour, notes and lineage? | **Yes.** |
| 29 | **Q17 and Q18.** Smart folders: All / Any inside the sentence; saved searches open from the magnifier. | **Both as built.** |
| 30 | **Q22.** Remember the last eight searches between sessions (in app settings, never in a library)? | **Yes.** |
| 31 | **Q74.** Should an organisation backup carry virtual samples (recipes, versions, metadata, slice markers)? | **Yes (option b).** Stream B is writing the full proposal for you and the reviewer; today the backup dialogue says plainly what is not carried. |
| 32 | **Q9, Q75, Q76 and Q19 (Phase 1 screens).** Two approved screenshots still say features "arrive in Phase 3" (now false); the organisation mockups omit the scope control and draw a different audition bar from the approved Phase 1 design. | **Correct the two texts (all 7 Phase 1 baselines are re-captured for your approval); keep the scope control; keep the Phase 1 audition bar.** Preview: `A/aq9-screen01-rail-and-scope.png`. |
| 33 | **Q41.** Tempo range: fixed 88 to 176 BPM (a 174 BPM break can read 87), a per-library range with a drum & bass and jungle preset, or none? | **Per-library range with a jungle / drum & bass preset**, half and double tempo always offered. Stream D is testing jungle-specific cases now. |
| 34 | **Q42, Q43, Q72.** Show relative keys as a pair ("C major / A minor") and match a search for either; a "Use suggestion" button, nothing filled in automatically; an existing library gets suggestions only when you choose Library › Measure Suggestions. | **Yes to all three** (the last is built provisionally). |
| 35 | **Q44 and Q47.** Genre from the audio: loops only, as weak labelled evidence; personal learning starts only from your button, with a before/after report. | **Yes to both.** |
| 36 | **Q62, Q69.** Pack-QA errors block an export until fixed (warnings do not); the MPC profile writes MPC programs only when you tick it. | **Yes to both.** |

## 5. Export and packs (5)

| # | Question | Recommended |
|---|---|---|
| 37 | **Q73.** The pack builder's remaining screens (pack details and naming template; variations). Previews sent 22 December: `F/proposal-07-pack-details-names.png`, `F/proposal-08-variations.png`. | **Approve both**, with no cover artwork in 0.2.0, "keep length" unavailable until validated, details stored with the pack project. |
| 38 | **Q59 and Q60.** Kept renders: deleted after the two-step confirmation (each can be made again bit for bit), or moved to the Trash; a render still used by a pack project cannot be chosen. | **Deleted; and no, as drawn.** |
| 39 | **Q63.** The manifest goes inside generic and format packs, beside the pack for device profiles. | **Yes, as drawn.** |
| 40 | **Q64 and Q65.** Kit builder as a sheet (not a tab); a 16-pad grid with each device's limits shown "to verify". | **Yes to both.** |
| 41 | **Q66.** Preview A/B level-matched by default. | **Yes.** |

## 6. New since the 76 (3)

| # | Question | Recommended |
|---|---|---|
| 42 | **C-18 (new, 22 December).** The vintage sampler styles (SP-1200, MPC60, S1000 style) work in the beta but have not been independently reviewed, and two of their targets were changed after measurement. How should the beta show them? (a) on, with a tooltip and a known-limitations line saying they are not independently reviewed (built now); (b) on, with a visible "not reviewed" badge beside the style control; (c) off until reviewed. | **(b).** A tooltip is easy to miss; a badge keeps the feature testable and honest. |
| 43 | **S3-1 (new).** Text size. The approved Modular Dark design uses 15, 14 and 13.5 px text, and the app follows it; you have said small on-screen text is hard to read. (a) keep the approved sizes for Beta Test 1 and add a "Larger text" setting afterwards; (b) add the "Larger text" setting before Beta Test 1 (it re-lays-out every screen and delays the beta); (c) raise the design's sizes everywhere (changes every approved screenshot). | **(a)**, unless the current sizes would stop you testing; say so and it becomes (b). |
| 44 | **S3-2 (new).** SFZ and Decent Sampler packs had no "unverified" label; they now say "Untested in a player" (built provisionally). Keep that wording? | **Yes.** |
