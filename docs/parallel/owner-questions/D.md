# Stream D (AI and DSP): owner questions (D-51 package)

Stream D's open product decisions, for the lead's consolidated package. Each has the question, the options, Stream
D's recommended answer and why, and what waits for it. Nothing here re-asks a decision already in the register
(D-01 to D-51): D-13 (evaluate LAION-CLAP and Microsoft CLAP), D-14 (a reference set of about 500 samples), D-15
(optional local learning) and D-17 (optional, user-initiated model download) are approved; the questions below are
only what those decisions left open.

**Evidence rule for every figure below.** All accuracy figures are from generated (synthetic) material, recorded in
[VALIDATION.md](../../research/ai-dsp/VALIDATION.md) and [the Review 03 package](../review-03/stream-D.md). None is
real-world accuracy; real-world evidence needs the D-14 reference set (question D-6).

**What the app does now, whatever the answers** (integration-work/D-app): the scanner's suggestion pass measures
tempo (`tempo/0.4.0`), key (`key/0.3.0`), root note (`root-note/0.3.0`) and an octave check of the measured pitch
(`octave-check/0.2.0`) and stores each result as a **suggestion**: evidence with its method and version, raw score
(uncalibrated) and evidence kind, shown in the inspector's Analysis tab. A suggestion never changes a value: yours
(confirmed, set, locked or cleared) and the automatic ones are untouched, as the tests prove.

---

## D-1. Which key method should the app suggest from? (the key/0.6.0 coverage cost)

**Question.** Should the app's key suggestions come from `key/0.6.0`, which gave no wrong key on untouched material
but refuses more right ones, instead of the last accepted version `key/0.3.0`?

**Options.**

| Version | Recorded evidence (synthetic) | In short |
|---|---|---|
| **a. key/0.3.0** (in the app now: the last accepted default, E-116) | fresh7: 58 minor loops read as the major key on their VII and 39 major loops as their IV or V key (F-D24); single sustained notes get a key (F-D12, the intended gating failure) | answers most often; known wrong answers |
| b. key/0.5.0 | fresh10, run once: 79 of 288 scale-ambiguous loops wrong (F-D24); 3 of 4 detuned chords wrong (F-D12); 0 of 72 I–iii wrong (F-D25) | fewer wrong keys, still some |
| **c. key/0.6.0** | fresh11, run once: **no wrong key** (0/360 scale-ambiguous loops and vamps, 28/28 single notes and detuned chords refused; I–iii 66 right, 6 refused). Cost on development material: of 2,514 key records it removes 210 wrong keys and refuses 216 right ones (mostly loops of five or six pitch classes); 10 right keys refused on fresh11 | "no key rather than a wrong key" |

**Recommended: c, key/0.6.0,** once the independent reviewer has looked at its coverage cost (it is also the
reviewer's open question). A suggestion that is wrong costs the user more than no suggestion: they have to notice it.
A refusal is shown as such ("none: two keys fit equally"), which is honest, and the stored reason says why. The
switch is one constant (`suggestionKeyMethod` in `sv/analysis/ml_SuggestionMethods.h`); the next scan re-measures
each file's key once and nothing else.

**Paused until answered:** nothing. The app suggests from key/0.3.0 meanwhile and labels every key with its method.

## D-2. Tempo range: which octave is the tempo reported in? (F-D17)

**Question.** Should the reported tempo be chosen within a fixed range of one octave (88–176 BPM today), and should
that range be a library setting?

**Options.**
- a. Fixed 88–176 BPM (today). A 178 BPM loop is reported as 89 (F-D17: 175.9996 BPM was reported as 88).
- b. **A per-library setting, 88–176 by default, with a preset for drum & bass and jungle (for example 100–200, so
  160–190 BPM material is reported as played), and the half and double tempos always kept as alternatives.**
- c. No range: report the strongest level and leave the choice to the user.

**Recommended: b.** The right octave depends on the music, not on the audio alone: a 174 BPM break and an 87 BPM
half-time loop are the same signal. A library setting lets a jungle library and a hip-hop library each read their
tempos the way they are played. The alternatives are already stored with every tempo suggestion (`candidates`).

**Paused until answered:** the range setting and its interface. The app uses 88–176 meanwhile.

## D-3. How is a "relative pair" key shown, and does a search for either key find it? (E-116)

**Question.** When the audio fits a major key and its relative minor equally well (C major / A minor), should the app
show both, and should a search for either key find the sample?

**Options.**
- a. **Show "C major / A minor (relative pair)", and match a search for either key.**
- b. Show the pair, but match only a search that asks for the pair.
- c. Show no key.

**Recommended: a.** The two keys share every note, so a sample that fits one fits the other for mixing purposes;
hiding it from either search loses it. The label says it is a pair, so it is not mistaken for a decided key.

**Paused until answered:** showing pairs. Only key/0.4.0 and later report pairs; key/0.3.0 (in the app now) never does.

## D-4. Suggestions only, or a one-click "Use suggestion"?

**Question.** While no real-world validation exists, should suggestions stay out of your values entirely (today),
and should the inspector offer a "Use suggestion" action that makes a suggestion your confirmed value?

**Options.**
- a. Suggestions only, shown in the Analysis tab (today). You copy a value by typing it.
- b. **a, plus a "Use suggestion" action beside each field: one click makes it your value (`user_confirmed`), recorded
  as your feedback (which personal learning, D-15, may later use).**
- c. Fill empty fields automatically with suggested values, marked "suggested".

**Recommended: b.** It keeps D-51's rule (no unvalidated processing presented as production quality: nothing is
applied without you), and makes the suggestions useful. Option c should wait for real-world evidence and calibrated
thresholds (D-6; ARCHITECTURE.md section 5).

**Paused until answered:** the "Use suggestion" action, and searching or filtering by suggested values.

**Preview:** [D-4-analysis-tab.png](D-4-analysis-tab.png): the Analysis tab of "Dark_Jungle_Reese_Bass_F#1_174" in
the generated showcase library, scrolled to its suggestions (Linux build of `61a226a6`, screenshot mode with
`--layouts --suggestions-preview`; not a baseline). The root-note suggestion F#0 is MIDI 30, the pitch the file was
generated at; the card's F#1 comes from the name read in the C3 = MIDI 60 convention. Phase 1's pitch was "unstable",
so there was no measured pitch for the octave check.

## D-5. Genre from the audio

**Question.** Should the app suggest a genre from the audio, and for what?

**Options.**
- a. No audio genre: genres from names and folders only (today).
- b. **Audio genre for loops only, as weak, labelled evidence; one-shots get none unless other evidence supports it
  (a user label, the pack's metadata, a loop of the same pack with a genre: the Review 02 rule).**
- c. Audio genre for everything.

**Recommended: b.** A kick or a snare carries little genre information; loops do. No genre method exists yet: it
needs an audio model (D-13) and labelled material (D-14) to be measured at all, so nothing is built before those.

**Paused until answered:** any genre-from-audio work. D-51 asks for genre analysis; Stream D cannot start it without
a model and evidence.

## D-6. The D-14 reference set: approve the plan, and when to start

**Question.** Do you approve the D-14 plan ([D-14-REFERENCE-SET-PLAN.md](../../research/ai-dsp/D-14-REFERENCE-SET-PLAN.md))
and, if so, when may its read-only tooling run on your Mac?

**What the plan asks you to approve (its section 9).**
1. The category targets (500 confirmed items, at most 5 per pack, tempo, key and root note where you are sure).
2. That the manifest and all results stay on your Mac; only aggregate reports by opaque id are shared, if you choose.
3. The source-kind field, and the rule that commercial items never train a shipped model.
4. When to start, and whether to use the Phase 1 Review tab before the rapid review interface (F-01) exists.

**Recommended: approve as written; start when it suits you, with the app's Review tab.** Without this set there is no
real-world accuracy for tempo, key or root note (every figure today is synthetic), no calibrated confidence, and no
basis for D-1's final answer, D-4's option c, D-5 or D-7.

**Paused until answered:** all real-world accuracy work, calibration, and the D-13 evaluation. Nothing runs on your Mac
before you say so (Music Production Protection).

## D-7. D-13 model evaluation: permission and timing on your Mac

**Question.** D-13 (evaluate LAION-CLAP and Microsoft CLAP head to head) is approved; may the evaluation download the two
candidate models (user-initiated, D-17) and run on your Apple Silicon Mac, and when?

**Options.** a. After the D-14 set exists, at a time you choose, with the app closed. b. Before D-14, on generated
material only (speed and memory, no accuracy). c. Not yet.

**Recommended: b now (speed, memory and size only; nothing about accuracy), then a.** Speed and memory can be measured
without your samples; accuracy cannot. Licences of both models' code and weights are checked and recorded before
either is downloaded (rule 6).

**Paused until answered:** real embeddings (Find Similar Sounds with a real model), genre from audio (D-5) and personal
learning (D-8), which all need an embedding model.

## D-8. Personal learning: what starts it? (ARCHITECTURE.md section 11, item 8)

**Question.** D-15 approves optional local learning that you enable; should training start only when you press "Learn
from my corrections", or also on a schedule you opt into?

**Options.** a. **The button only, with a report (per-class precision and recall against the previous version) before
the new version is used.** b. The button, plus an opt-in schedule (for example weekly).

**Recommended: a.** Training is visible work on your computer; starting it only when you ask fits Music Production
Mode and makes every new version something you chose.

**Paused until answered:** the schedule option. Personal learning as a whole also waits for an embedding model (D-7):
it learns over the model's embeddings and has nothing to learn from before that.

## D-9. Root note when the fundamental is much weaker than its octave (F-D4)

**Question.** When a bass's fundamental is far weaker than its second harmonic, which octave is its root note?

**Options.** a. **The physical fundamental when it is within 20 dB of the strongest harmonic; otherwise the octave is
shown as undetermined, with both octaves as candidates.** b. Always the strongest partial's octave. c. Always the
lowest partial present.

**Recommended: a** (ARCHITECTURE.md section 11, item 2). It is what the octave check already reports ("weak
fundamental: the octave is undetermined"); it never guesses an octave the audio does not support.

**Paused until answered:** nothing; the app shows the flag. A change would be a new method version.

## D-10. Key for full loops with drums

**Question.** Should a loop that mixes drums with music get a key?

**Options.** a. **No key by default (the percussive gate refuses), until a method separates the drums from the music
and is validated.** b. A key from the tonal part, marked low confidence.

**Recommended: a.** Drums smear the pitch evidence; a wrong key is worse than none (D-1).

**Paused until answered:** nothing (the app refuses today); work on source separation would start only after a yes to b.

## D-11. When does an existing library get its suggestions?

**Question.** Should the first measurement of suggestions for your existing library start by itself when the new build
opens it (today), or only when you ask?

**Measured cost** ([record](../../research/ai-dsp/validation/session-2026-12-15/suggestion-pass-cost.md); cloud VM, 2
cores, not your Mac): 47 ms per file for short one-shots and 355 ms per file for loops of a few seconds, with two
threads. A library of 100,000 files would take on the order of an hour or more of background work; your Mac has more
and faster cores, but this has not been measured there.

**Options.**
- a. Automatically at start-up, like Phase 1's re-measurement after a method change (today). It can be paused.
- b. **New and changed files automatically (as part of their scan); the existing library only when you choose
  Library > Measure Suggestions (or Rescan).**
- c. Off until you turn suggestions on.

**Recommended: b.** Installing the beta should not start an hour of background work while you make music (Music
Production Mode, D-47). New files cost little extra, because they are being scanned anyway.

**Paused until answered:** nothing; the app does a. Option b needs a menu command and a start-up rule (Stream A's code).

---

## D-12. Should a MIDI input you switch off stay off after a restart?

With SV-BETA-005, unticking a MIDI input in Preferences works at once and lasts until you quit. At the next start every connected
input is on again, as before.

- **a.** As now: every input is on at each start.
- **b.** The app remembers the inputs you switched off, and turns on any keyboard it has not seen before.

**Recommended: b.** A choice made in Preferences is expected to last, and a new keyboard still works by itself.

**Paused until answered:** nothing; the app does a.

---

### Not owner questions (for the lead or the independent reviewer)
- **key/0.6.0's coverage cost** is also the reviewer's question (D-1 above gives the product side).
- **Four or five equal hits get a tempo** under tempo/0.4.1 (E-116): for the reviewer.
- **KI-64, the written-note comparison in resolution** (ARCHITECTURE.md section 11, item 7): its C++ port now has
  parity; E-116 (3) leaves adoption to the reviewer.
- **Embedding comparability across execution providers** (section 11, item 5): the lead.
