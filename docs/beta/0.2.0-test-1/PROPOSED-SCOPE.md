# SONIC-VAULT 0.2.0 Integrated Beta Test 1: proposed scope

**The owner settled the eight decisions this scope depends on (D-58, 22 December 2026). Items 3, 42, 45 and 46 are approved as proposed here.**

Proposed by the lead on 22 December 2026 (D-56 §6). **A proposal: nothing here changes the approved scope until the owner
approves it.** The eight decisions that settle it are in
[the essential approval list](../../parallel/owner-package-2026-12-22/B-owner-approval.md) (Part 1). Every approved feature
stays on the roadmap whichever list it is in.

## 1. Fully available

| Area | Functions |
|---|---|
| Library | Everything in the Phase 1 build: libraries, scanning, search, audition, ratings, Library Health. Schema 7 libraries upgrade to 14 after a verified backup. |
| Organisation | Groups, folders, collections, smart folders, saved searches; virtual samples in folders and collections with their Info tab; Recently deleted with Put Back; organisation backup and restore (the dialogue states what a backup does not carry); undo and redo. |
| Sample editor | Open by ⌘E or the Edit menu (edited samples and slices also by double-click); crop, reverse, normalise; fades, gain, EQ bands, stereo width; Spectrogram; breakbeat slicing into virtual samples; 16-note keyboard and MIDI audition; sample-rate conversion from 8 to 192 kHz. Originals are never modified. |
| Analysis | Tempo, root note, octave and key **suggestions**, stored as evidence and never as your values; new and changed files automatically, an existing library when you choose Library › Measure Suggestions. |
| Similarity | "Identical file" and "Same audio" (exact by construction); Find Similar by measured DSP features. |
| Export | Export of a selection, folder, collection or pack project to folders and ZIP; export previews with A/B; kit builder; pack QA; read-back verification; a failed export never leaves a pack that looks complete. |

## 2. Experimental (shown with a label; may be wrong)

| Function | Why experimental | Owner item |
|---|---|---|
| Near-duplicate suggestions, and "Repitched copy / Same sound, other note" | Tested on computer-generated sounds only; on a 10,000-sound tonal set 7 in 100 suggested pairs were real. Proposed **off by default**, with a switch. Nothing is ever deleted or changed. | 3 |
| Vintage sampler styles (SP-1200, MPC60, S1000 style) | Not independently reviewed; two targets changed after measurement. Proposed on, with a visible "not reviewed" badge. | 42 |
| Key suggestions | key/0.3.0 gives wrong keys on some material; a stricter method that refuses more is with the reviewer. Shown as suggestions with the method named. | none (reviewer) |
| SFZ, Decent Sampler, MPC, Polyend Tracker, Push 3, M8 and Roland profiles | Written and read back by our own reader; **not tested in a player or on a device**. Labelled so in the app, the report and the manifest. | none |

## 3. Temporarily unavailable in this beta

| Function | Reason | Returns when | Owner item |
|---|---|---|---|
| Mono export and channel conversion | One acceptance target failed as written (floating-point rounding at 19 of 8,820 frames); held for the reviewer | The reviewer accepts the target | 45 |
| Time stretch and pitch shift that keep length | No algorithm tested passes the agreed criteria | A candidate passes and is reviewed | 46 |
| Compressor, DC removal, loudness, filters and character effects | Specified but not validated; refused by default | Each is measured and reviewed | none |
| S950 and Amiga vintage styles | Sources not settled | Later | none |
| Pack details, naming-template and variations screens | No approved design | The owner approves the two proposals | (item 37, after the beta) |
| Edited samples outside folders and collections | Awaiting the owner's choice of where they appear | Owner item 21, while testing | none |

## 4. Known limitations

The list the owner receives with the build is `KNOWN-LIMITATIONS.md` in this folder (written by Stream 3 from the beta record). Headlines: an engineering test build, ad-hoc signed; no
hardware compatibility verified; no real-world accuracy figure exists for analysis or similarity; a backup does not carry
virtual samples; similarity memory at one million sounds exceeds its budget; text sizes are the approved 13.5 to 15 px
(owner item 43); nothing has been run on the owner's Mac.

## 5. Deferred roadmap features (unchanged, not in this beta)

Embeddings and model evaluation (D-13); genre from audio; personal learning; the real-world reference set (D-14);
library-wide near-duplicate list; "Keep my earlier decisions" action (D-46; the preview exists); A/B compare view; fade
handles on the waveform; portable collections with audio; hardware acceptance on MPC Live 3, Polyend Tracker, Push 3 and
M8; commercial release preparation, signing, installer and manual.
