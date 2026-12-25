# D-63, stream W: width and sound

Branch `integration-work/d63-width`, base `05ec99c9`. Implementation-reported: Linux, a simulated output device, generated sounds. No Mac, no real device, no listening.
**SV-BETA-002 stays open until the owner's retest.** The width formula is unchanged.

| Asked | State |
|---|---|
| Review 06, finding 1: width with a truly wide sound | done; no fault found with two channels |
| Review 06, finding 2: an output with one channel | done, ADR-0039 |
| Owner decision R06-07: notice for little or no stereo | done; its look and its limit wait for the reviewer |
| Review 06, finding 7: "verified at opening" | done for the editor; packs are stream P's |

## 1. The truly wide sound
`tests/dsp/width/make_retest_sound.py` makes it from sines and seeded noise: 48 kHz, 24 bit, 4 s; a low part only on the left, another, high one only on the right.
Correlation -0.0001, side against middle 0.0 dB. Highest sample at 0, 100, 200 %: 0.323, 0.450, 0.705. The parts peak at 0.45, so 200 % cannot pass 0.9 whatever they are.

In the real app, by mouse and keys, the device at 48 kHz (nothing is resampled). Measured outside the app by `measure_independent.py`, sample by sample against the file.
The limit is 1e-6; the largest difference found was 7.5e-8 (in the sweep).

| Docked, and in its own window | The device got |
|---|---|
| 0 % | left equals right, sample for sample; the middle is the file's |
| 100 % | side +0.0000 dB |
| 200 % | side +6.0206 dB, nothing clips |
| The list's sound still loading, and finishing while the edit plays at 0 % | still the edit at 0 % |
| B, then A | B: every sample is the file's (outside the 64 frames in which Repeat joins end and start); A: the edit |
| One sweep from 200 to 0 % without a stop, 3 s | 27 to 35 steps, never back, nothing beyond what 0 to 200 % can give |
| Two channels, then one, then two again while it plays | exact on both sides of the change; see 2 and 5 |

**Files:** 36 (three sounds, 0/100/200 %, float, 24 and 16 bit, dragged out): 0 checks fail with `measure_exports.py`, whose limits did not change.

**DSP-Lab**, unchanged (`0195b443`, configuration 1.0.0), measured one whole loop as the device got it. It has no stereo measurement, so it was given left and right, and
the middle and the side as the two channels of a file. All levels are within 0.01 dB of the file's own. The side at 200 % against the original's: +6.0206 dB.

**These runs passed on the old code too** ([raw](evidence/red-entry-0e5eaaf4.txt)). They are new evidence, not a correction. The late load while the edit plays, the independent sides and
the docked sweep had not been tested before.

## 2. An output with one channel
**Wrong:** it got the left channel alone (`modules/sv_engine/src/Audition.cpp`, `process` and `renderNotes`: `if (numChannels > 1) out[1] ...`, the right was dropped). Red first:
[engine](evidence/red-engine-mono.txt) 2 of 2 tests fail; [app](evidence/red-entry-0e5eaaf4.txt) 100 and 200 % fail.

**Now:** (L + R) / 2 of the finished two-channel sound as the engine's last step. The right side has its place in the engine object; nothing is allocated.

| Checked | Result |
|---|---|
| Left only, right only, equal, opposite, independent, a sound with one channel, a note of the keys, a block of 20,000 frames | (L + R) / 2 within 1e-7; a sound with one channel is bit for bit what it was |
| Two channels, the fixed script of ADR-0038 against `05ec99c9` | 33,072,000 bytes, the same bit for bit |
| 2, 1, 2 channels while a sound plays, with and without `prepare()` | the same place in the sound, no step beyond the sound's own in what is common to both, still playing |
| Hooks on the audio thread | 0 allocations, frees, locks, file accesses |
| ThreadSanitizer | the engine alone (`engine/run_tsan.sh`), 5,863 blocks on changing outputs: no report. **A ThreadSanitizer build of the app or of the whole test suite was not made** (disk, queue) |

At the change itself the loudspeaker goes from L to (L + R) / 2 between two blocks. For a wide sound that is a step, as any change of device is; it is not smoothed.
The app has no level meter for playback, so none is concerned.

**It is said:** at the width, "Your sound output is mono. Width cannot be heard on it.", within half a second, and in the health report.

## 3. The notice at the width (R06-07)
**Measure:** the side's energy against the middle's in dB, over the region that is edited, on the source, without a constant offset (`sv_dsp/SideLevel.h`). It does not depend on loudness.
A worker measures it, and only while the recipe has a stereo width. A newer region cancels the measurement that runs.

| Case | Text |
|---|---|
| Both channels the same, sample for sample | "The source region is mono: left and right are the same. Width may not be heard." |
| Side at or below **-31 dB** | "Very little stereo in the source region: the side is 40 dB below the middle. Width may be hard to hear." (the measured value) |
| Independent sides, a wide break, one silent channel, opposite channels, silence, very quiet but wide | none |
| Very quiet and narrow | "Very little stereo in the source region ..." |
| A file with one channel | none; the width is refused by name, as before |

With the body closed, the effect's row says "150 % · very little stereo". Text 16 px, in the main ink on the well, with the effect's own blue; no red, no dialog.

**Why -31 dB, provisional.** The most the control can do is known from the measure alone, because 200 % doubles the side.
- If the side is in step with the middle (a sound a little to one side), left and right differ by 0.98 dB at 200 %. Published smallest noticeable differences between the ears are about
  0.5 to 1 dB ([Spatial Audio Processing, 3.5](https://www.oreilly.com/library/view/spatial-audio-processing/9780470723487/sec_3.5.html)).
- If it is unrelated (room, hats), they are alike to 0.994. Listeners notice a change from 1.00 to 0.96
  ([Colburn and others, 2006](https://www.cmu.edu/dietrich/psychology/shinn/publications/pdfs/2006/2006intjaud_colburn.pdf)); that alone would allow -23 dB.

The stricter of the two was taken, so that the text is not said of a sound whose width can be heard. It is arithmetic on published figures, **not a listening test**.

Values for the project's sounds and 21 cases: [side-limit.md](evidence/side-limit.md) (`side_limit.py`, without the app's code). Real stereo drums -12.1 dB, our narrow break -24.0 dB: no notice for either.

**Limits of the measure**
- It is about the part as a whole. In a break at -32 dB the hats alone reach -12 dB between the kicks, so their width might be heard although the notice appears. Hence "may be".
- It is measured before the effects. An equaliser before the width can change the value; "mono" stays true, because every stage treats both channels alike.

## 4. The original file
**Wrong:** the window said "unchanged" from one comparison at opening; a later change was not noticed. Red: 2 checks in [the app](evidence/red-entry-0e5eaaf4.txt).

| When | What is done (always on a worker) |
|---|---|
| Opening, and opening again | the whole file is read and compared: "verified at opening" |
| Before a sound is rendered; when the editor's window becomes active | size and date, at most every 2 s. If they differ, the whole file |
| For an exported or a dragged file | the whole file, whatever its size and date say |

| Found | Chip and Source stage |
|---|---|
| Other audio | "changed since opening" |
| The drive or the library's folder is away | "not connected" |
| Only the file is away | "file not found" |
| It is there and cannot be read | "cannot be read" (not tested: the test runs as a user who may read everything) |

Each is also said once over the waveform. **What is played and exported goes on being made from the audio read at opening**, so the edit is never lost and never mixed with another sound; two exports, one
while the file was changed and one after, were the same byte for byte. A change that keeps size and date is not seen by Play, and Play claims no more than the opening. An export sees it.
An export waits for that reading. A look at a file runs beside the render, not before it: the sound does not wait for a slow drive.

## 5. Tests
**App self-tests** (product code `a01a3706`, Linux, 1920 x 1200 unless said; later commits change only the measuring script and records)

| Test | Result |
|---|---|
| Entry self-test, docked and own window ([raw](evidence/green-entry-1920x1200.txt)) | 440 checks, 0 fail; outside the app 71 captures, 21 captures of the wide sound, 36 files, 0 fail. The old code: 4 of 265 fail |
| The same at 1024 x 768 (1024 x 677 free) ([raw](evidence/green-entry-1024x768.txt)) | 248 checks, 0 fail; **the docked part is not run**: it does not fit |
| Editor 160, editor corrections 99, evidence (exit code 0), integration 122, selection 70, midi 7, similarity 98, export 58, groups 157, lists 95, pack-drop 63 | 0 fail |
| Save & Add, 193 | **1 fail** in the first run (a), 0 in the second |
| Interaction | exit code 0; it prints no checks |
| Width self-test of D-59: 127 rows, 6 sweeps | rows 0 fail; **1 sweep fails (b)** |
| Reference pictures | 5 of 7 pass; `main-grid-analysis` and `main-grid-search` fail, byte for byte as in D-62 |

**Unit tests** of `sv_engine`, `sv_dsp`, `sv_editor` (185): 183 pass, 2 fail, the S-5 gates left failing on purpose. The two new engine tests failed on the old engine.
**Not run in this stream:** the full suite (the lead runs it on the joint tree), macOS, Windows, AddressSanitizer, ThreadSanitizer beyond the engine alone.

### Two failures that depend on time: cause open
Base `05ec99c9` and this branch were run in turns, one job at a time. The comparison was **stopped before the five repeats asked for**, because the queue was needed: three pairs for (b), two pairs with two
openings each for (a). No limit was changed.

**(a) Save & Add, "no step of it takes 50 ms": opening the list of 5,000 folders.** It took 67.2 ms at 00:23 on 25 December.

| | Opening, ms |
|---|---|
| Base, 4 openings | 39.0, 42.2, 36.5, 40.4 |
| This branch, 4 openings | 40.6, 41.5, 38.6, 37.9 |
| This branch, the second full run (00:45) | 38.7 |
| Stream I's tree, a run that failed | 50.6 |
| D-62 joint tree | 34.1 |

These runs show no difference between base and branch. What made the one opening slow is not known: **open**.

**(b) Width self-test of D-59, "sweep-tone: at least 10 steps are heard on the way".** The first run (about 00:35) heard 6, and the interface waited 207 ms at most.

| Run | Playing alone, % of a core (loop / break / tone) | Heard on the way: loop | break | tone | Longest wait, tone | Checks failed |
|---|---|---:|---:|---:|---:|---:|
| base 1 | 25 / 31 / 26 | 10 | 12 | 10 | 183 ms | 0 |
| new 1 | 28 / 29 / 30 | 11 | 11 | 8 | 199 ms | 1 |
| base 2 | 28 / 30 / 33 | 11 | 12 | 8 | 174 ms | 2 |
| new 2 | 31 / 32 / 35 | 12 | 10 | 9 | 241 ms | 1 |
| base 3 | 24 / 25 / 24 | 12 | 12 | 11 | 129 ms | 0 |
| new 3 | 26 / 25 / 26 | 12 | 10 | 11 | 173 ms | 0 |

- **It fails on the base too** (run 2). On average base heard 9.7 steps and the branch 9.3. The branch's longest wait was longer in all three pairs, by 16, 67 and 44 ms. Three pairs are too few to say
  that the branch adds nothing.
- Both are slower than on 23 December (13 steps, 14 to 15 % of a core while only playing, the longest wait 76 to 77 ms, on the build of that day). So most of the loss is not from this branch.
- The machine is shared and some of its time was taken by others: 21 to 129 ticks of 10 ms in each run of the width test. A fixed loop took 236 to 273 ms, once 450. That does not follow the failures closely.
- The cause is **open**, and so are the 6 steps of the first run, which no later run reached. The last value was heard every time, and nothing was heard that the sweep cannot give.

### The device that loses a channel: the measuring script was wrong, not the engine
Three runs of the entry test failed at "to-one-channel" (differences of 0.20 to 0.45). The script read the **whole** capture as one channel, also the half second in which the device still had two. Shown on the same captures,
of a new run:

| | Docked | Own window |
|---|---|---|
| The old script ([raw](evidence/device-change-old-script-same-captures.txt)) | fails, off by 0.30 | fails, off by 0.20 |
| The file's own side before the change, which such a reading must find | 0.3010 | 0.2042 |
| The change found from the sound alone, without the app's word | frame 24,064 exactly | frame 24,064 exactly |
| The device's own word | 24,064 | 24,064 |
| Read rightly, the largest difference | 0.0 | 0.0 |

The limit of 1e-6 is unchanged.

**Assertions changed**
1. `EditorEntrySelfTest.cpp`, device with one channel: width 0, 100, 200 % expected 0, 100, 200 % of the side; now the middle alone at each (ADR-0039).
2. `test_width_paths.cpp`, the same device: expected the left channel; now the middle.
3. `EditorEntrySelfTest.cpp` and `test_editor_document.cpp`: "unchanged" and "verified, unchanged" are now "verified at opening".
4. `measure_exports.py`: 36 files expected, not 24.

One fault of the new test itself, besides the script above: it clicked a row that lay below the list's edge.

## 6. Pictures
Would change: every picture that shows the Source stage ("verified at opening"), and an editor with a stereo width on a narrow sound or a mono output. **No reference picture was changed.**
For ChatGPT: [mono](pictures/notice-docked-twin-channels.png), [very little stereo](pictures/notice-window-nearly-mono.png), [body closed](pictures/notice-window-closed.png),
[mono output](pictures/wide-window-mono-output.png), [original changed](pictures/source-window-changed.png). All: `/home/claude/keep/d63/width/`.

## 7. Hooks in files of other streams
- `EditorHost.cpp`, `EditorHost.h` (stream I), each marked "D-63 (stream W)": the block that wrote the chip's text is replaced by `SourceWatch`; one line each in `play`, `requestClip`,
  `activeWindowStatusChanged` and `pollMidi`; the workers of `exportAudio` and `prepareDragFile` read the file first.
- `EditorDocument.h`, `EditorDocument.cpp` (stream I): `OpenedFile` (hash, size, date), `opened()`, `audioHash()`.
- `EditorController.h`: the stage's default words. `app/CMakeLists.txt`: `SourceWatch.cpp`.
- **Merge:** a new render or export path in `EditorHost` needs `sourceWatch->look()`, or `reading()` and `take()`.

## 8. Not verified
Mac, a real device with one channel, a real change of device, a drive that is really pulled out, Ableton, listening. The editor inside the main window at 1024 x 768: it does not fit there.

## 9. Owner retest (SV-BETA-002)
File: `SONIC-VAULT Width Test.wav`, with a short note beside it. Use headphones.
1. Open the file in the sample editor, turn Repeat on, add Stereo width, press Play. At 100 % the low part is only on the left, the high part only on the right.
2. Set Width to 0 %: both parts sit in the middle. Set 200 %: wider and louder. Then drag slowly from 200 to 0 %.
3. If 0 % and 100 % sound the same, look under the Width box for a line about a mono output, and send Help > Export Health and Engineering Report.

## 10. Questions
**For the reviewer**
1. The limit: -31 dB (kept), or -23 dB, which would also cover many ordinary breaks but be said of sounds whose width can still be heard?
2. Is one value for the whole part enough, given the hats in section 3?
3. After a change of the original, an export goes on from the audio read at opening and says so. Agreed, or should it refuse, as a pack does?

**For the owner:** is the notice as shown in the pictures good?

## Review 07: the words of the notice

The two source notices now say "source region" and "may". They describe the audio as it was loaded, before the effects: an effect placed before Width
can in principle add stereo, so the app does not claim that nothing can be heard. -31 dB stays a provisional, descriptive limit; Width is never
switched off. 0.98 dB is what was measured on the material used. It is not a limit for every transient, nor for sounds with two independent sides. The
notice about a mono **output** is a separate sentence and has not changed.
