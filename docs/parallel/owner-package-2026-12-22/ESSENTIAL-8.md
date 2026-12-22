# Eight decisions for Beta Test 1

**ANSWERED by the owner, 22 December 2026, 18:37 (D-58): 3 b, 42 b, 43 b, 45 yes, 46 yes, 32 yes, 1 yes, 2 b. Not to be asked again.**

22 December 2026, for Jamie. These are the only decisions needed before the beta. Everything else is being built, tested
or reviewed without you. Nothing here is approved until you answer.

**Quick answer:** reply "all as recommended", or list only the ones you want different, for example
"all as recommended except 43 c".

| Item | Decision | Recommended |
|---|---|---|
| 3 | Near-duplicate suggestions | **b**: off by default, with a switch |
| 42 | Vintage sampler styles | **b**: on, with a visible "not reviewed" badge |
| 43 | Text size | **b**: add a "Larger interface" setting (115 %) before the beta |
| 45 | Mono export | **yes**: leave it out of this beta |
| 46 | Time stretch that keeps length | **yes**: leave it out of this beta |
| 32 | Two false "Phase 3" sentences | **yes**: correct them; keep the scope control and audition bar |
| 1 | Beta branch | **yes**: create it when you approve a candidate |
| 2 | Repository visibility | **b**: keep it public until the beta is out, then make it private |

## 3. Near-duplicate suggestions

On a 10,000-sound computer-generated test set, only 7 in 100 suggested pairs were real duplicates. Notes of the same
instrument confuse it.

- **a** On, labelled experimental. You will see many wrong pairs.
- **b (recommended)** Off by default, with a switch in the Similar tab. "Repitched copy" and "Same sound, other note" go
  under the same switch. "Identical file", "Same audio" and Find Similar stay on.
- **c** No similarity features at all.

Nothing is ever deleted or changed in any option. Previews: `item-03` pictures, sent earlier today.

## 42. Vintage sampler styles (SP-1200, MPC60, S1000 style)

They work, but nobody independent has checked them, and two measurements were handled after the results were known.

- **a** On, with a tooltip only (built now).
- **b (recommended)** On, with a visible "not reviewed" badge. About an hour of work.
- **c** Off until reviewed. You could not hear them in this beta.

## 43. Text size

The approved design uses 13.5 to 15 px text. Pictures: `main-side-by-side.png` and `editor-side-by-side.png`.

- **a** Keep the approved sizes for this beta; add a setting later.
- **b (recommended)** Add a "Larger interface" setting before the beta that scales everything to 115 %. Off by default, so
  the approved design does not change. Body text becomes about 15.5 to 17 px. At the same window size fewer samples fit, and
  in the editor the small sample view and a few status texts drop out; a larger window brings them back.
- **c** As b, but also offer 130 %. The editor needs layout repairs first (overlapping controls in the picture), so the
  beta is later.
- Not offered: enlarging only the text. The pictures show words cut off and overlapping.

This recommendation changed today. I had suggested waiting until after the beta because I expected every screen to need new
layout; the pictures show 115 % does not. My estimate for **b** is half a day, including tests.

## 45. Mono export

One accuracy target failed as written, by a rounding error in 19 of 8,820 frames of one test file. ChatGPT is reviewing it.

- **Yes (recommended)** Leave mono export out of this beta. Stereo and multichannel files export as they are.
- **No** The beta waits for the review.

## 46. Time stretch and pitch shift that keep length

None of the four methods tested meets the agreed quality criteria. Repitching the way a sampler does it (speed changes with
pitch) works and is in the beta.

- **Yes (recommended)** Leave them out of this beta.
- **No** There is no date: nothing passes today.

## 32. Phase 1 screens

Two sentences on approved screens say features "arrive in Phase 3". That is now false. The later mockups also leave out the
scope control and draw a different audition bar.

- **Yes (recommended)** Correct the two sentences; keep the scope control and the audition bar as they are. The seven
  reference screenshots are taken again and you approve them by eye. Picture: `item-32`, sent earlier today.
- **No** The beta ships with two false sentences, listed as a known limitation.

## 1. Beta branch

- **Yes (recommended)** When you approve a candidate, I create `beta/0.2.0-integrated-test-1` at that exact commit. Your
  Phase 1 beta and `main` are not touched. This is not the release approval; you give that separately.
- **No** The build exists only as a GitHub download, which GitHub deletes after its retention period.

## 2. Repository visibility

The repository is public, although your earlier decisions say private. Only you can change it.

- **a** Make it private now. Builds then use your paid or included GitHub minutes, and Mac minutes are charged at a much
  higher rate than Linux ones.
- **b (recommended)** Keep it public until the beta is out, then make it private with a spending limit set. Until then
  anyone can read the source and all these records.
- **c** Keep it public.
