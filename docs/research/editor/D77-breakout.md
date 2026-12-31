# D-77: Break Out before the Mac build

31 December 2026, branch `integration-work/d77-breakout`, base `0986cfb9`. Review 14, "Additional preflight and scope". Before this: [D74-C](D74-C.md).

## 1. Order of the files and MIDI note
| Check | Result |
|---|---|
| Through the app's service: 1, 2, 9, 10, 11, 16, 32, 92 slices, nine kinds of break name; each file name after the one before, as text and with digits as numbers; slice 1 is MIDI 36 | PASS |
| Planner: 99, 100 and 128 slices (these need a lower first note; the app stops at 92 from note 36) | PASS |

Two faults found and corrected, both rare:
- Names that sort as text but not as numbers (1, 10, 2) were let through. The app's own names never did this ("S01"). Now the slice's number goes in front.
- A break name near the file system's 255 bytes lost the slice number, and the screen named other files than were written. Now the break's name is shortened, not the number.

Not verified: Finder and Ableton Live themselves.

## 2. Edits that Break Out cannot write
| Edit | Now |
|---|---|
| Repitched (also by 1 cent), stretched (every algorithm), reversed | Refused, with the reason. As before |
| **Normalised** | **Was written**, each slice raised on its own. Now refused |
| **An effect this version cannot render** | The button was open and the writer refused. Now refused with the reason at the button |
| Gain, stereo width | Written; the slices one after another are the edited break to within the dither (0.000045 of full scale) |
| **Loop** | Written without the loop, and nothing said so. Now the screen says it before |
| **Fades** | Every slice has them, and nothing said so. Now the screen says it before |
| **Filter, equaliser, transient shaper, vintage sampler** | They start anew in every slice. Now the screen says it before |

Sizes of the last kind, slices against the whole edited break: low-pass 400 Hz: RMS 0.0007 of full scale, at most 0.040, in the first 10 ms of a slice. Transient shaper (+6, -6 dB): **RMS 0.054, at most 0.77**. That is clearly another sound. Making slices in the Edit view works the same way.
A press on the dimmed button says the reason at the foot; nothing is opened, written or recorded. The reason goes when the edit is undone: before, it stayed (corrected).
Pictures: [normalised](d77-breakout/refused-normalised.png), [loop, fades and effects](d77-breakout/loop-fades-effects.png), all on the small display.

## 3. Folder window, no overwriting, races
In the app's own self-test, also on the small display (1024 x 768 with menu bar and Dock):
- The folder window opened by the app: Cancel changes nothing; the chosen folder is the place; a place that has gone is said and not made again. **On Linux with JUCE's window. The Mac's own window cannot be pressed by a test.**
- The folder is made between the question and the press: the press takes the next free name and writes nothing yet.
- It is made while the files are written: nothing is written, the new folder is untouched, nothing is left beside it. The message used to speak of "confirmation" to replace; corrected ([picture](d77-breakout/folder-came-while-writing.png)).
- After the folder window the keyboard went to the editor's window behind the Break Out screen (seen on Linux, on all three displays). Corrected; also after Cancel. On the Mac not verified.
- Two editors write the same name at once: one folder, whole, from one break; the other says that nothing was written. In the library tests 12 more rounds, each read back.

Limit: on disks without an exclusive rename (the system says so) the exporter checks and then renames. Between the two is a very short gap. Not new, and not on a Mac's own disk (APFS).

## 4. Test files for the owner
`tests/fixtures/owner-checklist/make_files.py FOLDER` makes five small WAV files (2.3 MB). All sounds are calculated. Checked by the test `[owner-files]` with the app's own reader, renderer and hit finder.

| File | Measured | For |
|---|---|---|
| 1 Break 170 BPM with swing | 16-bit stereo, 124,518 frames, peak -1.0 dBFS. 2 bars = 170.00 BPM; Hits gives 21 slices | Break view, Break Out |
| 2 Break 170 BPM mono saved as stereo | both channels the same | Width note |
| 3 VERY LOUD float break peak 9 dB over | 32-bit float, +9.000 dBFS, its first part quieter | question in Browse, Similar and under B |
| 4 Float break peak -4 dBFS | 32-bit float; no question by itself; with Gain +12 dB +8.0 dBFS, and above +6.5 on every key from -12 to +12 | question after Gain |
| 5 Steady tone for four keys at once | 16-bit mono, 4 s, -1.0 dBFS. At full app volume one computer key -5.2 dBFS, C D E F together +6.9 dBFS (calculated); at 60 % volume +2.5 | Output line |

File 4 is -4 dBFS and not -12: with -12, Gain +12 dB gives 0 dBFS and no question.

## 5. The likeness of 0.83 (limit 0.9: stays FAIL)
Tool: `tests/streams/breaks/compat/why_likeness.py`. Least value over the slices, first 50 ms, left channel.

| Compared | 1/8 kit | Hits kit |
|---|---|---|
| fluidsynth against the source | 0.8312 | 0.8281 |
| the same, without the first 5 ms | 0.8328 | 0.8297 |
| fluidsynth against the source **through fluidsynth's own low-pass**, without the first 5 ms | **1.0000** | **1.0000** |
| no player at all: the source through that low-pass, without the first 5 ms | 0.8328 | 0.8297 |
| our kit and MIDI in a simple player without filter | 1.0000 | 1.0000 |

**Cause: the low-pass filter in fluidsynth's voices** (two poles, 19.8 kHz here). It turns the phase of the treble: 15 degrees at 12 kHz, 47 at 18 kHz, 96 at 20 kHz, where it is also 3.7 dB down. The test break is white noise, so half of its sound lies there. Coherence is 0.9999 or more up to 20 kHz: the difference is one plain filter.
- Not the interpolation: five settings, 0.831 to 0.833. Not the gain or the delay: the measure takes both out.
- A small second part: fluidsynth fades each note in during its first milliseconds. With them the filtered comparison is 0.986.
- **Nothing in our files causes it.** The WAV files are the source's samples bit for bit.

What this does not say: how sforzando, Ableton or another player sounds. The limit is unchanged. `check_compat.py` now fails on the number over all frequencies again, as first written; the one below 6 kHz stands beside it.

## 6. Help text
"What works in this build" said that the editor's tile drags into the sidebar only. In truth it also gives a 24-bit WAV of the edits as they are now to the Finder or a DAW (`EditorHost::shouldDropFilesWhenDraggedExternally`, self-test `016`, accepted by the owner in D-59). Corrected, and two more: the editor's Export Audio writes unsaved edits too; there is no "collection field" any more.

## 7. Runs
Linux, GCC, `9ef148a4`.

| Check | Result |
|---|---|
| `sv_tests_breaks` | 51 test cases, 30,379 checks, all pass |
| Library tests `breaks`, `export`, `integration` | 266 of 268 pass, 2 skipped (read-only destination, full disk: they need a real volume) |
| `--break-selftest`, 2560 x 1600 and 1512 x 982 | 318 of 318 each |
| `--break-selftest`, 1024 x 768 with menu bar and Dock | 102 of 102; the editor inside the main window has no room there: not run |
| `check_compat.py --play`, both kits | all pass but one: FAIL, likeness over all frequencies 0.831 and 0.832 |

Before the corrections: 3 of the 51 test cases failed, with 29 checks. The library tests ran two commits earlier; after them only `BreakOutSheet.cpp`, `BreakSelfTest.cpp` and pictures changed.
Not run on this branch: the editor and similarity tests with their source checks, the other app self-tests, sanitizers. The joint candidate needs them.

## Not verified
macOS; Finder; Ableton Live; an SFZ player other than those of D74-C; real breaks; nobody has listened.
