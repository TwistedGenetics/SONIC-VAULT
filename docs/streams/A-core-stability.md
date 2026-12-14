# Stream A — Core stability and Phase 1 closeout

**Branch:** `phase-1/final-closeout` (from `phase-1/core-library`; PR into `phase-1/core-library`, so PR #2 carries the closeout). **Owner of:** Phase 1 code (fixes only), CI, schema and migrations (as the lead), registers. **Agent:** the lead.

## Scope this cycle
- Final acceptance registers; the closeout review package.
- Waveform screenshot baselines replaced from the closeout build's renderings once the owner confirms them (D-28; they also carry D-24's V-1 to V-4).
- Final CI validation, including the Linux report self-test restored at the closeout.
- Internal/external audition reporting reconciliation (SV-R38 closeout; the owner's 21:06:48 report decides which explanation applied).
- SV-R35 monitoring; KI-66 (hosted Windows timing) monitoring.
- SV-R44 (files found through a Finder alias cannot be opened): corrected only if the owner approves (migration 8 reserved).
- A reproducible Phase 1 beta: `beta/0.1.0-phase1` at a build with a verified DMG.

**Not in scope:** feature additions.

## Acceptance criteria
Phase 1 exit criteria in the [acceptance register](../registers/phase-1-acceptance.md); independent engineering acceptance; owner sign-off. No acceptance threshold weakened.

## Known limitations
See the [known issues](../registers/known-issues.md) (KI-66, KI-67, KI-68).

## Integration dependencies
None upstream. Every other stream depends on Phase 1 being stable; Stream A takes no feature work.

## Integration item: polyphonic keyboard voices with velocity (14 December 2026)

**Branch:** `integration-work/A-voices` from the integration head `a727640b`. **Authorised by** the lead for the
integrated beta; removes GUI-DEVIATIONS K-1 (monophonic keys) and K-2 (velocity shown, not applied).
**Commits:** `798d3c6a` (sv_engine and its tests), `1edb60b4` (app: AppModel, EditorHost, `--editor-selftest`).

**Engine (`sv/engine/Audition.h`).** `AuditionEngine` gains a second, pre-allocated voice pool beside the
single sound, whose `play`/`stop`/`setLoop`/`isPlaying`/position behaviour is unchanged (the existing
`[engine]` tests pass unchanged): `noteOn (key, clip, gain, loop)`, `noteOff (key)`, `allNotesOff()`,
`notesSounding()`, `noteSounding (key)`, `noteGain (key)`, counters `notesStarted/Stolen/Cut`.
- `maxNotes` = 16 held notes; a 17th steals the note started longest ago. `noteSlots` = 32, so a
  stolen, released or retriggered voice fades in its own slot; only when all 32 are busy (more than 16
  fades started within 5 ms) is the quietest fading voice cut, and counted (`notesCut`).
- `noteFadeMs` = 5 ms (`declickMs`; the single sound's equal-power curve) for note-off, steal, retrigger
  and all-notes-off, then exact silence. A note starts at its clip's first frame without a fade.
- One voice per key (a retriggered key or slice key fades its previous voice). Master volume applies.
- Velocity (provisional, owner): `velocityGain (v)` = (v/127)², i.e. 40·log10(v/127) dB (127: 0 dB,
  100: −4.2 dB, 64: −11.9 dB, 1: −84.2 dB). Linear is the alternative.
- Rule 3: clips must be complete (`noteOn` refuses null, empty or still-loading clips on the calling
  thread); a voice's reference goes back through the existing retire queue and is dropped in
  `collectGarbage` (message thread). The command queue grew from 64 to 255 entries.

**App.** `AppModel::playEditorNote/releaseEditorNote/editorNotesSounding/editorNoteSounding/editorNoteGain`.
`EditorHost` tracks the keys held (note → velocity) and the notes waiting for a clip per note, gives
each window its own engine keys, and plays each note at `velocityGain` of the velocity the window reports
(MIDI's; the computer keys' fixed 100; the on-screen keys' by where the key is pressed, 13 to 127, which
Stream C's window already shows). A key still takes over from Play; Play, Stop and closing release the keys.

**Tests (all at `1edb60b4`, cloud workspace, Linux, GCC, RelWithDebInfo; through svbuild/svtest).**
- libs, `-L notes`: 8/8 passed (assertions: curve 261, chord 19, velocities 12, release 2,119, steal and
  retrigger 53, cut 39, independence 21, real-time 14). The chord equals the analytic sum of its clips within
  1e-6; each velocity's output equals clip × (v/127)² within 1e-7; release reaches exact zero after
  241 frames at 48 kHz; steal and retrigger steps stay within the analytic bound (a cut would step 0.5).
- Rule 3 (`[engine][rt][notes]`, the hooks first proven to count an allocation, free, lock and file
  open in that binary): 112 audio blocks, 114 notes started, 12 stolen, 0 cut, up to 16 at once; on the
  audio thread 0 allocations, 0 frees, 0 locks, 0 waits, 0 file I/O. Each test checks that every clip's
  reference returned (use_count 1 after `collectGarbage`).
- libs, `-L "engine|keyboard"`: 32/32 passed (the existing engine tests and Stream C's 4 keyboard tests).
- tsan, `-L "engine|editor|keyboard"`: 119/121 passed, 0 ThreadSanitizer reports; failed: the intended
  S-5 harness, and "A long MP3 starts playing before it finishes decoding" (its 30 s wait for a 13-minute
  MP3 to finish loading ran out under TSan with the S-5 harness in parallel; ClipLoader is unchanged and the
  test uses no AuditionEngine). Run alone (`-R`), it fails the same way (no report): CI's macos-tsan job excludes exactly this test
  (KI-44, TSan slows code 5 to 15 times); it passes in the normal libs run below.
- gui build; `--editor-selftest`: 49 checks, 0 failed (6 new: the computer key's gain at velocity 100, the
  MIDI note's at 90, a two-note MIDI chord sounding as two engine voices, its gains 1.0000 and 0.0992 for
  velocities 127 and 40, one released while the other plays on, then none); `--integration-selftest`: 35
  checks, 0 failed (tools/integration/gui_sanitizer_runs.sh on the plain gui build, xvfb).
- libs whole suite: 590 tests: 585 passed, 2 skipped (the two export tests that need a real
  read-only or full volume), 3 failed: exactly the intended key/0.3.0, editor S-5 harness and
  ai_dsp_port_validation_report.

**Open (for the owner or Stream C).** The velocity curve is provisional. The on-screen keyboard lights, and
the information line names, only the last key pressed (`EditorWindowA::playNote` keeps `keysOn = { note }`,
Stream C's window). The brief asked for a fixed default velocity for the on-screen keys; they already send a
velocity by click height, which the window displays, so the host applies it rather than override a shown
value (a fixed value would need a change in Stream C's window). Note clips cached at one device rate are not
remade if the device rate changes (Stream C's cache, unchanged).
