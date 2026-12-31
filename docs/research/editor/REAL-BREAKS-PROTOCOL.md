# Real breaks: how they are marked, checked and used

31 December 2026 (Review 13, ruling 5; D-74). Script: [real_breaks.py](../../../tests/dsp/slicefit3/real_breaks.py). **State: NOT RUN.** Nothing waits for it. The owner supplied nine breaks of one bar on 31 December, after this text was first pushed (`925239b2`) and before any mark was frozen; section 7 and the two lines about the start of the file were added for them, without looking at or hearing them.
**Review 14, ruling 6, accepted the numbers below as first evidence** (they were proposals before; none has changed). What it added on 31 December (D-77) is in sections 1 to 5: exclusions counted, where the sounds come from, marks from the waveform alone are provisional, the seam and the rates apart. **Nothing is frozen, and nobody of this stream has opened one of the owner's sounds.**

## 1. The sounds
- 12 to 24 breaks that the owner may lawfully use for private tests. Fewer than 12 give examples, not a result.
- WAV as it came from the sampler or record, at its own rate. Two to eight bars, about 100 to 180 BPM. One bar is accepted too, with the limits of section 7. Not time-stretched, not made from an MP3 or another lossy file.
- Varied: dense and open, short and long decays, straight and swung, ghost notes, more than one record.
- They stay in one private folder **outside every Git repository**. The script reads them there. It writes no sound anywhere else, sends nothing, and puts no file name or source into a result: only the numbers R01, R02 and so on. No sound goes into the repository, a CI artifact or a public link.

The folder holds the WAV files, `excluded.csv` and `breaks.csv`, one line a break (`real_breaks.py template FOLDER` writes both heads):

| Column | |
|---|---|
| `id` | R01, R02 ... |
| `file` | the WAV file |
| `source` | what it is and why it may be used. Stays in the folder |
| `origin` | a letter for the record or pack: breaks from the same one get the same letter. Only how many there are, and how many breaks from each, is reported |
| `bars` | counted by ear, 4/4. The file is cut to whole bars |
| `rate` | in Hz; compared with the file |
| `stretched`, `lossy` | both must be `no`, **said by the owner, never assumed**. He is asked once, for all sounds together. If nobody knows, the break is left out |
| `annotator`, `date` | who marked it, when |
| `by_ear` | `yes`: marked by listening **and** the waveform, section 2. `no`: from the waveform alone |
| `second_by`, `settled_by_ear` | section 3, for the breaks of the second annotator only |

**Left out and counted.** Every break that was offered and is not used stands in `excluded.csv` (`id,reason`), before the freeze. Reasons: stretched, lossy, status unknown, uncertain marks, not whole bars, rights, damaged, duplicate. The result says how many for each reason. After the freeze nothing can be left out.

## 2. Marking, before anything is run
1. The first annotator may be a person or somebody working for the project, **from listening and the waveform**. No onset detector, no slicer of any program, and nobody looks at what Sonic Vault makes of the break.
2. Label track in Audacity, saved as `R01.txt` and so on. **Every** hit that is heard gets a label, ghost notes too, at the first frame where its attack rises out of what sounds before.
   - Sure of the place: a point label.
   - Not sure: a **region** from the earliest to the latest place it can be. Its middle is used, half its width is the uncertainty. A hit is never left out for being uncertain or quiet.
   - Two strokes less than 30 ms apart (a flam) are one hit, at the first. The instrument cannot tell them apart.
   - A hit whose attack begins less than 25 ms after the start of the file is marked where it is, and not moved to 0. It makes no cut: the first slice begins with the file, and the hit is looked for at its real place in it. A cut there would leave a first slice that the rule of 25 ms refuses.
   - A last hit less than 25 ms before the end is marked too. That break is then refused at a slower tempo (rule of use), and the run says so.
   - The label's text is free: K, S, G, H and so on. It is not scored.
3. First the ear at normal speed, then at half speed, then the waveform, then once more the whole break with a click at every label.
4. **Marks from the waveform alone are provisional.** They may be made first, as a help, and `by_ear` is then `no`. They are not what section 2 asks for. If the first annotator cannot listen, that is said, and a person marks by ear, independently. Nobody writes that something was heard which was not.
5. If more than a quarter of a break's hits are uncertain by more than 10 ms, the break is left out **before** the freeze, with the reason.

**Tolerance:** 20 ms, one to one, as in [MATCHING.md](../../../tests/dsp/onset2/MATCHING.md). Uncertainty does not widen it. The result is given for all hits, and the hits with more than 10 ms uncertainty are counted beside it.

## 3. The second pair of ears
- `real_breaks.py subset FOLDER` names the breaks to check: a quarter, at least four, drawn by the files' SHA-256 and not by hand.
- Jamie or another person marks them as in section 2, by ear, **without seeing the first or provisional marks and without any output of the engine**, as `R01.second.txt`. The owner does not have to mark every break.
- `real_breaks.py agree FOLDER`: wanted is that at least 95 % of all hits have a partner within 10 ms. Hits that only one has, or that differ by more, are listed with their times.
- They are settled by listening, still before the freeze (`settled_by_ear`: yes). The freeze is refused without it, or when `second_by` is the first annotator. The agreed marks go into `R01.txt`; what was there before is kept as `R01.first.txt`.
- Below 95 %, the first annotator goes through **all** breaks again, also those outside the subset, and the check is made once more with a new second set of marks.

## 4. Freeze
`real_breaks.py freeze FOLDER` checks all of the above, computes the SHA-256 of every sound and every file of marks, and writes `frozen.json` into the private folder.
- **PROVISIONAL freeze:** while a break outside the subset has marks from the waveform alone. The development part may run, and every result says PROVISIONAL. **The held-out part stays closed.** When all marks are made by ear, `freeze` is run again: same sounds, same draw, marks by ear unchanged, new digest; the old one is kept.
- **Held out: a third, at least four,** drawn by SHA-256. The others are the development part.
- It prints one digest over everything. **That digest, the number of breaks and the limits are committed before the first run.** The files and names are not.
- After it nothing may change: a run compares every file and stops if one differs.

## 5. Runs
- `real_breaks.py run TOOL FOLDER development OUT`: as often as wanted. `OUT` may be outside the repository only; what goes into the record is copied by hand after reading it.
- `real_breaks.py run TOOL FOLDER held-out OUT`: **once.** The script writes down that it has run, before it starts, and refuses a second time. **No method, constant or rule is changed on what it shows.** A new version needs new held-out breaks.
- It runs [judge3.py](../../../tests/dsp/slicefit3/judge3.py): the instrument must qualify on the unprocessed breaks first (recall 0.95, extra at most hits / 7), or B5 stays unresolved for them. Behind it: the corpus (breaks, hits, uncertain hits by break, left out by reason, records, bars, marks by ear), the numbers **by rate**, each break alone, and the steps at the joins of a faster tempo with **the loop's seam by itself** ([FASTER-RULES.md](../../../tests/dsp/slicefit77/FASTER-RULES.md)).
- Then B5, the supplementary numbers and G4 as in [RULES.md](../../../tests/dsp/slicefit3/RULES.md), `/2` beside `/3`, each break alone.
- Its result is evidence for the review. Review 14 takes these limits as first evidence. It is no gate for production.
- **Into Git go only numbers without names and the digest.** Sounds, file names, notes on rights, and the marks themselves stay in the private folder.

## 6. What it cannot show
Twelve to 24 breaks of one owner are no sample of all breaks. Marks made by ear are off by a few milliseconds, and that counts: in the script's own test with generated breaks, one mark a break set 12 ms late made one slice lose 4.6 dB, over the 3 dB that are allowed for the worst slice. The review should know that when it sets limits for real breaks. And no number here says how it sounds: that is the [blind comparison](../../../tests/dsp/slicefit3/blind.py) and the owner's ears.

## 7. Breaks of one bar, and fewer than twelve
Accepted, as **examples and not as a result**, whatever comes out.
- **The last slice** ends with the file, so what still rings there is cut off already in the source. At a slower tempo it gets the fade and a gap like any other. In one bar it is one slice in about ten, in two bars one in twenty or thirty: the numbers of a one-bar break depend more on it.
- **The loop's seam is counted by itself, not in the gates.** When the bar repeats, the first hit comes after that last gap. Neither version gives it a run-up: the methods know one pass of the sound, and nothing stands before frame 0. So in a loop, `/3` leaves one step a bar, at the first hit, as `/2` has it everywhere.
  With one-bar breaks that is heard once a bar. G4 does not count it, since nothing comes before the first slice. For listening, the breaks should be looped, and this place named. Treating the sound as a loop would be a further version.
- **Few hits:** with 8 to 13 hits, the limit "new onsets at most hits / 7 in every single break" allows one. One missed hit costs one break up to a tenth of its recall. Only the sum over all breaks is worth reading, and it is small as well.
- **Nine clips of one bar are useful examples and not the corpus** (Review 14). Of them four are held out and four are checked by the second annotator, by the numbers of sections 3 and 4. That leaves five for development.
- Bars must be whole. The tempo is worked out from them and the file's length, so the file must be cut to the bar.
