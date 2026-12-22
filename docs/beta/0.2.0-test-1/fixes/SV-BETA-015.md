# SV-BETA-015: Audio device coexistence (Ableton and Sonic Vault)

**State: investigated from the code. No defect shown, nothing changed.** Whether Ableton is really affected can only be
seen on the owner's Mac; nothing here was run on macOS. Investigated 22 December 2026 at `69787c12`, JUCE 8.0.15.

## What was reported
At first Ableton was hard to hear while Sonic Vault was open; later Ableton played imported audio. Whether Sonic Vault had
to be closed for that was not established. The directive treats this as an investigation, not a confirmed defect.

## What the code does (known)
| Question | Answer | Where |
|---|---|---|
| Does Sonic Vault take the device for itself? | No. It asks JUCE for the default output, 0 inputs and 2 outputs. | `app/gui/AppModel.cpp`, `initialiseWithDefaultDevices (0, 2)` |
| Does JUCE take it (CoreAudio "hog mode")? | No. The word does not occur in JUCE's audio device module, nor in Sonic Vault. The "exclusive" type JUCE has is for Windows only. | `juce_CoreAudio_mac.cpp`, `juce_AudioDeviceManager.cpp` |
| Does it change the sample rate when it starts? | Not when the device's present rate is one it offers, the ordinary case: JUCE keeps that rate, and its setter does nothing when the rate is the same. | `chooseBestSampleRate`, `setNominalSampleRate` |
| Can it change the rate later? | Yes, one way: choosing another rate in Preferences, Audio. That sets the **device's own** rate, which every application using the device shares. | `reopen` |
| Does it set a buffer size? | Yes, at every start: the first size the device offers of 512 frames or more. | `getDefaultBufferSize`, `reopen` |
| What if Ableton changes the rate? | JUCE stops, reads the new rate, and starts again at it. It does not put the old rate back. Sonic Vault then prepares newly played sounds for the new rate. | `CoreAudioIODevice::timerCallback`, `EngineCallback::audioDeviceAboutToStart` |
| When does it let go of the device? | When it quits. While open it keeps the output running, silent when nothing plays. | `AppModel` |
| Does it follow a change of the macOS output? | Not while its present device is still there; it stays on that one. | `audioDeviceListChanged` |

## What is not known
- Whether anything was wrong at all, and if so which device and rate each application was using.
- Whether setting the buffer size in one application affects another on this Mac and interface. This was not measured.
- How the owner's interface and its driver behave with two applications. Some drivers have rules of their own.
- What Ableton does when another application changes the device's rate.

## One small effect found by reading
A sound that is **already playing** when another application changes the device's rate was prepared for the old rate. It will
play at the wrong speed until it ends or is played again; the next one is right. This is read from the code, not
reproduced, and it does not explain a silent Ableton. Not changed under this entry.

## Tests
None added: there is no change, and a Linux workspace has no CoreAudio.

## Short check for the owner
1. With Sonic Vault open and silent, play a clip in Ableton. Do you hear it?
2. If not, note the output device and sample rate shown in Ableton's Audio settings and in Sonic Vault's Preferences, Audio.
3. Quit Sonic Vault and play the same clip again, changing nothing else. Say whether the sound came back.

Heard in step 1: the entry can be closed. Silent in 1 and heard in 3: there is a real conflict, and the notes from step 2 show
where to look.
