# Owner questions: one consolidated package (D-51)

**Version 1, 15 December 2026, 02:38 UTC; updated 05:35 and 22 December 01:31 (Q73 added: pack builder design, F-13; Q74 added: virtual samples in backups; Q75 and Q76 added: scope control and audition bar; Q72 added; built-provisional notes; Q50 precision; F's screens and E's same-note preview).** It brings together every open owner question from the lead and the six streams, with a
recommended answer for each. Questions already decided in the decision register (D-01 to D-51) are not asked again. Where two streams asked
the same thing, it appears here once.

**How to answer.** One line is enough, for example:
> Accept all recommendations, except Q6: c, and Q27: d.

Or answer any question in your own words. Every recommended answer is either already built as a provisional default that is easy to change,
or is the smallest safe choice. **Nothing else waits for these answers.** Only the items in the "Paused" column are held. Development of
everything else continues (D-51).

**Detail and previews.** Each stream's full write-up is in this folder (`A-questions.md` to `F-questions.md`, copied from their branches with
their preview images in `previews/`). Each table row names its source, for example "A-Q1".

Sources (branch heads at the time of copying): A `afe68c80`, B `5ce6f3ba`, C `b108d656`, D `cbf6fe42`, E `5e51c23b`, F `5c421d0c`.

---

## 1. Records, repository and the beta (lead)

| Q | Question | Recommended | Paused until answered |
|---|---|---|---|
| Q1 | The repository is **public**, but the recorded instruction (30 November) is private and closed-source. Make it private? | **Yes, make it private now** (GitHub › Settings › Danger Zone; only you can). Cost: Actions minutes, free while public, are billed once private, with macOS at a premium. The lead would then run the full matrix only on integration pushes. | Nothing |
| Q2 | Accept the proposed ADRs already implemented and tested: **0028** (export renders in the render cache), **0030** (export at another rate: render at the source rate, then convert), **0031** (slice markers, migration 13), **0032** (undo records version 2)? | **Accept all four.** Each is in the integration branch with its tests passing on every platform (runs 6–16). | Nothing (a rejection means rework before the beta) |
| Q3 | Independent acceptance of the **SQLite corruption fix** (ADR-0029, KI-73: the pinned 3.50.4 has SQLite's WAL-reset bug). Who reviews it, and may the beta ship with it meanwhile? | **Send `docs/parallel/SQLITE-3.55.0-ACCEPTANCE.md` (Stream A's evidence package, on the integration branch) to your independent reviewer, and ship the beta with the fix.** It is already in the integration branch: run 16 passed on every platform, and the third-party UBSan reports (KI-71) are gone. Keeping the affected version is the riskier choice. | Formal acceptance of ADR-0029 only |
| Q4 | The text of the **13 December independent review** is not in the repository. | **Paste it (or its open points)** so it can be recorded word for word and checked against the work. | Checking its findings |
| Q5 | When you approve the 0.2.0 Integrated Beta Test 1 candidate, should the lead create branch `beta/0.2.0-integrated-test-1` at that commit? | **Yes.** `beta/0.1.0-phase1`, the Phase 1 build, `develop` and `main` stay untouched. | The beta branch itself |

## 2. The app and virtual samples (A, with B and C)

| Q | Question | Recommended | Paused until answered |
|---|---|---|---|
| Q6 | Where should **edited samples and slices** appear outside folders and collections? (a) under their original, expandable; (b) an "Edited samples" sidebar entry; (c) mixed into All Samples and search with a "Virtual" mark. (A-Q1) | **b now**, with a's count on the original's row later. | Any listing of virtual samples outside folders and collections |
| Q7 | Approve the marks for virtual samples as built (AV-1 to AV-6: the "Virtual" tag, offline badge, no "Review", "Put them in", tile drag into the sidebar only, double-click)? (A-Q2) | **Approve AV-1 to AV-5; decide AV-6 with Q10.** | Nothing |
| Q8 | The virtual sample's **Info tab** (AV-7: name, rating, favourite, colour, notes in the inspector). (B-2) | **Approve as built**; colour in browser rows would be a separate change to every row. | Nothing (in use) |
| Q9 | Two texts in approved screenshots still say features "arrive in Phase 3". Change them to the proposed wording and accept the new screenshots? (A-Q3) | **Yes.** The current texts are now false. Note: CI's screenshot check would not catch a change this small (A's finding), so it is checked by eye. | The two texts and their baselines |
| Q10 | **How should the sample editor open?** ⌘E only, double-click, or a right-click menu item. (A-Q5, C's A-7) | **Double-click on any row, plus "Open in Sample Editor" in the row's right-click menu, plus ⌘E.** | Double-click on original rows; the menu item |
| Q11 | Default name of a **new edited sample**. (A-Q7) | **"<name> edit", then "<name> edit 2"…**, renamable. | Nothing |
| Q12 | The keyboard's **velocity curve**: square law (100 → −4.2 dB, 64 → −11.9 dB) or linear (64 → −6 dB)? (A-Q6, C-11) | **Keep the square law**, and the on-screen key's velocity from where it is clicked. | Nothing |

Previews: [option a](previews/A-aq1-option-a-sketch.png), [option b](previews/A-aq1-option-b-sketch.png),
[option c](previews/A-aq1-option-c-sketch.png) (sketches, not the app); [virtual rows, list](previews/A-virtual-rows-list-now.png) and
[grid](previews/A-virtual-rows-grid-now.png) (the app now); [Info tab](previews/B-virtual-info.png);
[the two texts, now and proposed](previews/A-aq3-now-and-proposed.png), [proposed main window](previews/A-aq3-proposed-main-list.png).

## 3. Library organisation (B)

| Q | Question | Recommended | Paused until answered |
|---|---|---|---|
| Q13 | **Slice defaults** (provisional, in use): names "<name> S01" (or "<name>_s01", "<name> slice 1"); a moved slice marker becomes your marker (or keeps its detector); at most 4,096 markers per sample (or 16,384, or none). (B-1, C-10) | **"<name> S01"; a moved marker becomes your marker; 4,096.** | Nothing |
| Q14 | Commands on a row in a folder or collection: approve the wording; also allow dragging rows onto a sidebar folder to move them (⌥ to copy, doc 10)? (B-3) | **Approve the wording now; add the drag later** (it changes a Phase 1 drag, so confirm first). | Dragging rows between folders |
| Q15 | **Deleting virtual samples**: a "Recently deleted" row with Put Back, and (a) automatic final deletion later, or (b) never deleted for good except by "Delete Now"? (B-4) | **(b): nothing is deleted for good automatically.** Built provisionally on this answer (B, 04:10). | Nothing now (a different answer means a change) |
| Q16 | What an **independent copy** keeps: the same name, rating, favourite, colour, notes and lineage (or add " copy", or record it as made from the original)? (B-5) | **The same name and fields, the same lineage.** | Nothing (in use) |
| Q17 | Smart folders: the All / Any choice inside the sentence (as built), or a separate switch? (B-6) | **As built.** | Nothing |
| Q18 | Saved searches open from the **magnifier** (as built), a "Saved" button, or a menu item? (B-7) | **The magnifier.** | Nothing |
| Q19 | Keep Phase 1's elements in the organisation screens (screen 01, deviations 7–9), or follow the organisation mockups exactly? (B-8) | **Keep Phase 1's elements.** | Nothing |
| Q20 | Confirm the five organisation defaults still open from the approval package (its questions 1, 2, 6, 9, 12)? (B-9) | **Confirm all five** (each built and tested as stated). | Nothing |
| Q21 | **Portable collections** (`.svcollection`): approve as built; also offer them in the sidebar's right-click menu? (B-10) | **Approve; add the menu entries as a small follow-up.** | Nothing |
| Q22 | Remember the **last eight searches** between sessions (in the app's settings, never in a library), or this session only? (B-11) | **Remember the last eight.** | Remembering them |
| Q74 | Should an **organisation backup carry virtual samples**? Today (contract C7 1.0) it carries folders, collections, smart folders, saved searches and references; it does not carry the virtual samples themselves, their recipes and versions, slice markers, Recently deleted or undo history, so restoring into a new library shows those references as "Not found after restore". (a) Keep as is and say so in the backup dialogue, (b) also carry each referenced virtual sample's recipe, metadata, versions and slice markers and recreate missing ones on restore, (c) as (b) plus Recently deleted. (B, 22 December) | **(b).** Until you answer, the backup dialogue states plainly what is not carried. | Backup format 1.1 |

Previews: [context menu](previews/B-context-menu.png), [saved searches](previews/B-saved-searches.png),
[sidebar with Phase 1 elements](previews/B-sidebar-phase1-elements.png), [smart folder, Any](previews/B-smart-folder-any.png).

## 4. Sample editor (C)

| Q | Question | Recommended | Paused until answered |
|---|---|---|---|
| Q23 | Approve the editor's **acceptance criteria** (D-16) as proposed? (C-1) | **Approve as proposed.** | The word "accepted" for each process (they are built and measured) |
| Q24 | **True peak**: is a 4x oversampled meter enough? (C-2) | **Yes, 4x.** | Nothing |
| Q25 | **Dither default** for exports: TPDF whenever the word length is reduced (24 → 16 bit), never by default, or always? (C-3) | **TPDF whenever the word length is reduced.** | The default in the export profiles |
| Q26 | **Listening tests** for time stretch (T11): you plus at least two experienced listeners, you alone, or objective measures only? (C-4) | **You plus two experienced listeners**, once a stretcher passes the objective tests. | The T11 verdict only |
| Q27 | **Which stretchers may be evaluated** (A-8): SoundTouch (LGPL, evaluation only, never linked into the app), zplane élastique's evaluation SDK, Rubber Band's commercial licence, or none? (C-5) | **SoundTouch for evaluation, and ask zplane for élastique's evaluation SDK; Rubber Band only if élastique cannot be licensed.** | Time stretch, and pitch shift that keeps the length |
| Q28 | An **"AKAIZER-style"** mode from published descriptions (no emulation claim), Classic Akai only, or only with the author's permission? (C-6) | **Classic Akai only for the beta; ask the author later.** | That mode only |
| Q29 | Store **percussive and tonal stretch presets** in the recipe (a minor schema version)? (C-7) | **Yes, once a stretcher passes.** | The preset fields |
| Q30 | Approve the **Spectrogram view** as built (SG-1 to SG-8; the mockup draws only its tab)? (C-8) | **Approve as built.** | A screenshot baseline for the view |
| Q31 | Approve the **parameter bodies** (fades, gain, EQ bands, width; PB-1 to PB-10)? (C-9) | **Approve as built; fade handles on the waveform later, as an addition.** | Baselines with a body open |
| Q32 | Slices made into virtual samples (V-1 to V-6): approve; put new slices in no collection by default (choosing one in "Put them in")? (C-10) | **Approve V-1 to V-6; no collection by default.** | Nothing |
| Q33 | A **Root** control for the keyboard (type a note, or capture from the key played), with or without a zone control? (C-11, K-3) | **A Root field in the Pitch module, no zone control yet.** | The Root and zone controls |
| Q34 | Differences inside the app (I-1 to I-6): approve; keep "load" for versions, or build an A/B compare view for the beta? (C-12) | **Approve all six; keep "load" for the beta.** | A compare view |
| Q35 | A **compressor**: build `tg.comp/1` now, or leave it unavailable for the beta? (C-13) | **Unavailable for the beta, then build it.** | The Compressor row |
| Q36 | **DC removal**: the region's mean now, a high-pass version later, or both? (C-14) | **Both: the mean now, the high-pass later.** | The DC removal row |
| Q37 | **Filter types and other character effects**: build each (specified and measured first), or only the measured EQ bands for the beta? (C-15) | **EQ bands only for the beta; the SVF filter first afterwards.** | Those four effects |
| Q38 | The **vintage sampler styles** are based on published sources, each cited, or only on hardware recordings? (C-16) | **Published sources, each cited** (D-41: no emulation claim). Work continues on this answer. | Nothing |
| Q39 | Earlier appearance items still open (A-1 to A-4, A-7). (C-17) | **As C proposes**, so they look the same on every platform. | A-3's icons; A-7's menu item (with Q10) |

Previews: [Spectrogram](previews/C-spectrogram.png), [fade body](previews/C-params-fades.png),
[a refused edit](previews/C-params-refused.png), [slices](previews/C-slices.png), [keyboard](previews/C-keyboard.png),
[effects rack](previews/C-effects-rack.png).

## 5. Analysis (D)

| Q | Question | Recommended | Paused until answered |
|---|---|---|---|
| Q40 | **Which key method** should the app suggest from? key/0.3.0 (now), key/0.5.0, or key/0.6.0, which gave no wrong key on fresh11 but refuses more keys (the coverage cost)? (D-1) | **key/0.6.0, once the independent reviewer has looked at its coverage cost.** Meanwhile the app suggests from key/0.3.0 and names the method on every key. | Nothing |
| Q41 | **Tempo octave**: fixed 88–176 BPM (a 178 BPM loop reads 89), a per-library range with a drum & bass and jungle preset (for example 100–200), or no range? (D-2) | **A per-library range, 88–176 by default, with a drum & bass and jungle preset**, and the half and double tempos always kept as alternatives. | The range setting (88–176 meanwhile) |
| Q42 | A **relative pair** key: show "C major / A minor", and should a search for either key find it? (D-3) | **Show the pair, and match a search for either key.** | Showing pairs |
| Q43 | **Suggestions only**, or a one-click **"Use suggestion"** beside each field (it becomes your value), or fill empty fields automatically? (D-4) | **Suggestions plus "Use suggestion".** Nothing is filled in automatically. | The "Use suggestion" action |
| Q44 | **Genre from the audio**: none (names and folders only), loops only as weak labelled evidence, or everything? (D-5) | **Loops only, as weak labelled evidence.** | Any genre-from-audio work |
| Q45 | Approve the **D-14 reference-set plan** (500 confirmed items, at most 5 per pack; everything stays on your Mac; commercial items never train a shipped model), and when to start? (D-6) | **Approve as written; start when it suits you, using the Review tab.** | All real-world accuracy work and calibration |
| Q46 | **D-13 model evaluation on your Mac**: speed, memory and size only now (no accuracy), full evaluation, or not yet? (D-7) | **Speed, memory and size now; the full evaluation after Q45.** Nothing runs before you say when. | Real embeddings, audio genre, personal learning |
| Q47 | What starts **personal learning**: only your button (with a before/after report), or also an opt-in schedule? (D-8) | **Only your button, with the report.** | The schedule option |
| Q48 | **Root note** when the fundamental is much weaker than its octave: undetermined with both candidates, the strongest partial, or the lowest partial? (D-9) | **Undetermined, with both octaves shown.** | Nothing |
| Q49 | **Key for full loops with drums**: none until a validated method exists, or a low-confidence key from the tonal part? (D-10) | **None until validated.** A wrong key is worse than none. | Nothing |
| Q72 | **When does an existing library get its suggestions?** (a) automatically at start-up (about an hour of background work for 100,000 files, estimated on the VM), (b) new and changed files automatically, the existing library only when you choose Library › Measure Suggestions, (c) off until you turn it on. (D-11) | **b.** Installing the beta should not start an hour of background work while you make music. The lead is having it built as a provisional default (reversible). | Nothing |

## 6. Similarity (E)

| Q | Question | Recommended | Paused until answered |
|---|---|---|---|
| Q50 | May the beta show **near duplicates and Find Similar Sounds** made with prototype DSP methods, labelled experimental? (E-Q1) **Measured on generated sounds:** every gain and rate variant was found, but only 24 % of suggested near-duplicate pairs among detuned tonal one-shots were real variants (neighbouring notes of one sound match each other); the showcase shows two such false pairs. | **Yes, labelled experimental** (nothing is automatic; every action is yours; a stricter `near-duplicate/0.2` is being tested on fresh data first). If false pairs would bother you in the beta, choose "exact kinds only" instead. | Showing them |
| Q51 | The inspector's **Similar tab** in place of the full "Similar sounds" window for the beta? (E-Q2, SIM-1) | **Yes, the tab for the beta.** | The full window |
| Q52 | Where are **near duplicates listed library-wide**: Library Health, the rail's Duplicates list, both, or per sample only? (E-Q3) | **Library Health for the beta.** | A library-wide list |
| Q53 | Which **budget set** applies to similarity search (D-47)? (E-Q4) | **The reviewer's end-to-end targets**, with the stricter draft figures kept as engineering goals. | Calling any search budget met |
| Q54 | Will you **judge a set of pairs** from your own library (same / not the same), and when? (E-Q5) | **Yes, before any method revision** (rule 13); file names never leave your Mac unless you choose. | Real-world similarity figures; methods past 0.1-proto |
| Q55 | The **"Keep my earlier decisions"** screen (D-46). (E-Q6) | **Build it** once the scanner records audio-hash successions (a request to A). | That screen |
| Q56 | May the similarity cache keep **fingerprints of every sound** (derived data, in the cache folder)? (E-Q7) | **Yes.** | — |
| Q57 | Should "Keep my earlier decisions" **wait for you** even when only the hash method changed? (E-Q8) | **Yes, wait for you.** | — |
| Q58 | May the **reference-Mac similarity benchmark** run on your Mac? (E-Q9) | **Yes, at a time you choose, outside music production.** | Reference-Mac figures |

Previews: [Similar tab](previews/E-similar-tab.png), [pitch-independent](previews/E-similar-tab-pitch-independent.png),
[decision](previews/E-similar-tab-decision.png), [same note, other pitch (the false pairs in Q50)](previews/E-similar-tab-same-note.png).

## 7. Export and packs (F)

| Q | Question | Recommended | Paused until answered |
|---|---|---|---|
| Q59 | **Kept renders**: deleted (after screen 06's two-step confirmation), or moved to the Trash? (F-1) | **Deleted.** Each is made again bit for bit from its recipe. | The cleanup screen (06) |
| Q60 | Can a kept render still used by a pack project be chosen for deletion? (F-2) | **No, as drawn.** | With Q59 |
| Q61 | **Pack-QA content limits** (true peak, DC offset, leading silence, loudness spread, clipping): none, yours, or F's proposed starting values? (F-3) | **F's proposed values as a starting point** (true peak ≤ −1.0 dBTP and others in F's file). Built now: none set, so these checks report "not run". | The content checks |
| Q62 | Do **pack-QA errors block** the export (warnings do not)? (F-4) | **Yes, until fixed.** | — |
| Q63 | **Manifest** inside the pack for generic and format packs, beside it for device profiles? (F-5) | **Yes, as drawn.** | — |
| Q64 | The **kit builder** opens as a sheet from a pack project or collection, or as its own tab? (F-6) | **A sheet, as drawn.** | — |
| Q65 | The kit's **pad grid**: 16 pads with each target's limits shown "to verify", or pages of 16? (F-7) | **16 pads.** | — |
| Q66 | **Preview A/B** level-matched by default? (F-8) | **Yes.** | — |
| Q67 | **Approve the export screens** as built (01, 02, 03, 05; 04 and 06 when built) and F's six proposals beyond the approved design? (F-9) | **Approve 01, 02, 03 and 05; 04 and 06 once built;** proposals as in F's file. | Nothing (screens can change after) |
| Q68 | Will you send **MPC reference programs (.xpm)** as in the MPC Live 3 verification plan? (F-10) | **Yes, when convenient.** The device test itself is deferred by D-51, and every MPC program is marked "hardware compatibility unverified" until then. | Any compatibility claim |
| Q69 | Should the MPC profile **write MPC programs by default**? (F-11) | **No: you tick it per export** until the format is verified. | — |
| Q70 | Where do **kept renders** ("Rendered Audio") live by default: `~/Music/Sonic Vault/Rendered/` (asking for another folder if a library contains it), the app's data folder, or your choice? (F-12) | **`~/Music/Sonic Vault/Rendered/`, as approved.** | The editor's Render to store and drag-out |
| Q73 | Approve a **Modular Dark design for the rest of the pack builder**: pack details (name, short name, manufacturer, version, description, genre, artwork), the naming-template editor with live preview, and batch variations? No approved design covers these (D-03 approved the main window only). Stream F's two proposal screens (no text under 16 px) are on the integration branch: `docs/parallel/owner-questions/F/proposal-07-pack-details-names.png` and `proposal-08-variations.png`. Three points come with it: (i) cover artwork has no place in the pack manifest, so leave it out of 0.2.0; (ii) variations that keep their length are offered only once the pitch-shift method is validated (shown as unavailable); (iii) pack details are kept with the pack project, which needs a schema change (migration 15, the lead's). (F-13) | **Approve the two proposals, with (i) no artwork in 0.2.0, (ii) keep-length unavailable until validated, (iii) details kept with the pack project.** The editor and its storage are not built before you answer. The model behind it (pack details, template expansion, variations) is being built and tested with no screen. | The pack details, naming-template and variations editor |

F's screens as built (proposed designs, for Q67): [export settings](previews/F-export-01-settings.png), [refusals](previews/F-export-02-refusals.png), [kit builder](previews/F-export-03-kit-builder.png), [kit builder, MPC refusal](previews/F-export-03-kit-builder-mpc-refused.png), [progress](previews/F-export-04-progress.png), [pack QA](previews/F-export-05-pack-qa.png), [report](previews/F-export-06-report.png), [Pack builder tab](previews/F-export-07-pack-builder-tab.png).

## 8. Runs on your Mac (none happens before you say when)

| Q | Question | Recommended | Paused until answered |
|---|---|---|---|
| Q71 | Run the **Finder-alias check (SV-R44)**, testing guide §20, on your Mac with this build? (A-Q4) | **Yes, as part of the beta test.** It uses your own Mac and drive, not studio hardware. | SV-R44's acceptance |
| Q75 | Should the **scope control hide while a folder or collection is browsed**? The Phase 1 design (SV-R43) has it; the organisation mockups omit it, so two approved designs conflict. Render: `docs/parallel/owner-questions/A/aq9-screen01-rail-and-scope.png` on the integration branch (mockup, before, now, candidate). (A-Q9) | **Keep it.** No screenshot baseline changes either way. | Screen 01 deviation 8 |
| Q76 | The organisation mockups draw a different **audition bar** from the approved Phase 1 bar (volume slider and tempo button). Keep the Phase 1 bar, or change to the mockups'? (A-Q10) | **Keep the Phase 1 bar.** The alternative changes all 7 Phase 1 screenshot baselines. | Screen 01 deviation 9 |

Also on your Mac, when you choose: Q45 (reference set), Q46 (model timing), Q54 (similarity pairs) and Q58 (benchmark).

**No longer needed:** A-Q8 (KI-71, third-party UBSan reports in SQLite). The SQLite 3.55.0 update removed them: integration run 16 shows none.
