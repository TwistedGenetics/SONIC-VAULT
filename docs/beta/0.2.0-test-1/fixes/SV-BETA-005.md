# SV-BETA-005: Switching MIDI inputs while the app runs

## Symptom
The Launchkey Mini MK3 ports were enabled in Preferences, but the editor went on showing the IAC input, and the keyboard only
worked after a restart.

## Cause (at `69787c12`)
Two lists of inputs that knew nothing of each other.
- `app/gui/AppModel.cpp`, about lines 171 to 174, opened **every** MIDI input itself, once, at launch, with its own callback.
- The ticks in Preferences belong to JUCE's `AudioDeviceManager`. They opened and closed inputs in *that* list, and the app never
  listened to it. So **no tick had any effect**. The restart helped because the app opens every input present at launch, ticked or
  not.
- `midiDeviceName()`, about line 3131, always gave the first input opened at launch.
- An input plugged in later was never opened.

No failing test of the old code: it opened devices directly, with nowhere to put a simulated one. The cause was read from the code.

## Change
- One owner: the device manager that Preferences edits. The app listens to it, so what is ticked is what plays.
- `app/gui/MidiInputs.h` (rules, no JUCE) and `MidiInputsJuce.h` (the device manager). At launch every input is opened, as before.
  A newly plugged input opens by itself. One switched off by the user stays off for the session, also when replugged.
- Notes held on an input that is switched off or unplugged are let go, so none sounds for ever.
- The name shown is the input last played, else the one last switched on, else the first, with "+N" when N more are open. It
  changes at once in the main window and in the Sample Editor.
- Hooks in others' files: `Panels.cpp/.h` (the top bar lays itself out again when the name changes), `Main.cpp` (the self-test switch).

Threads: the MIDI threads write atomics only. Opening, closing and naming happen on the message thread. JUCE delivers and removes
callbacks under one lock, so after closing no message arrives. The audio thread is not involved.

Commits: `468cbf84`, `1b4ebb5c`, `c2814175` (threaded test).

## Tests
- `tests/unit/test_midi_inputs.cpp`, 5 of 5 pass: switching on and off, a port that will not open, unplugging and reconnecting, the
  name shown, and notes arriving on two threads while inputs change.
- The app's `--midi-selftest` (Linux, simulated ports, real windows), 0 failures. Both windows follow the change from IAC to Launchkey
  without a restart, the notes keep velocities 100 and 40, and held notes are let go on unplugging.
- The app's `--editor-selftest`, 0 failures, with the behaviour the owner confirmed: a two-note chord sounds as two voices, each at its
  own velocity.
- The five unit tests under ThreadSanitizer: 5 of 5 pass (154 assertions), no report. This covers the rules and the threads, not JUCE's own MIDI code.
- Full gui suite: 766 tests at `5426d494`: 762 pass. The 4 failures are the known gating ones, with the same failing values as in earlier
  suites: key/0.3.0 on one detuned note, the S-5 harness, its finding H1, and the AI/DSP port report.

## Not verified
- A real MIDI device, real unplugging and CoreMIDI. Ports here are simulated behind a seam. On a Mac,
  `--midi-selftest --virtual-port` also makes a virtual CoreMIDI port; it has not been run.
- Whether a switched-off input should stay off **after a restart**. Today it is on again; that is a question for the owner.

Screenshot baselines: none should change (they are taken without MIDI inputs).

## Owner retest
1. Open Preferences, Audio, and untick your keyboard under MIDI inputs. Play a key: nothing should sound. Tick it and play again.
2. Unplug the keyboard while the app is open, then plug it back in. The name at the top should follow, and the keys should play.
3. In the Sample Editor, play one soft and one hard key together: you should hear both, one softer.
