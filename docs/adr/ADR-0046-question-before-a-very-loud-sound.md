# ADR-0046: A question before a very loud sound, and Turn Down to Fit

**Status:** Proposed, 31 December 2026 (D-74). The owner approved the design (D-75); Review 13, ruling 7 and its section 7 ask for it. Waits for the review.

## Context
The filter can raise an edit by up to 28.9 dB, Gain by 48 dB. Nothing in the app limits a sound, and nothing will without being asked. The app starts sounds in many ways, and a check that has to be remembered at each of them is forgotten at one.

## Decision
- **The peak travels with the sound.** A clip carries `ClipLevel`: the name of the render it was made from and that render's sample peak, measured on the worker that made it. There is no table to look a peak up in, so a peak of an earlier render cannot be used.
- **One lock at the engine's doors.** `AppModel` gives its engine a sound at four places. Each takes a `LoudGuard::Pass`, which only a guard can make: code that starts a sound without asking does not compile. A source check fails when a fifth place appears.
- **More than 6 dB over full scale** (exactly 6 is not) needs a yes. Without one there is no Pass: the new sound does not start. What sounds goes on. After a change between A and B, or between the two sides of an export preview, or to another row of a list, the old sound stops: it would play on under the other's name.
- **A yes counts for that render, in that editor or list, until it closes.** Another value is another render and is asked about again. While a control is dragged the question waits until it is let go.
- **Turn Down to Fit** is a command that sets the ordinary Gain: `gain - 0.1 - peak`. One undo step. Refused, with the reason, while the peak is not known for exactly this edit, when nothing is over, with Normalise on, and below -96 dB.
- **Nothing on the audio thread changed** but one pointer in the clip that it does not read.

## Consequences
- The peak is that of the finished render, before it is brought to the device's rate; the converted sound can be a little higher. The Output line measures what really went out.
- **An original file played from the lists is asked about too** (D-77, below). In the editor B is asked about like A.
- Export and dragged files are written as they are and ask nothing: no sound starts. The export sheet's previews are asked about.
- A sound with a value that is not a number does not start.

## Alternatives
- *Check in each way of starting:* what D-71 proposed; nothing would show a forgotten one.
- *Check in the engine:* the audio thread cannot ask, and would have to choose silence or a lower level by itself.
- *A limiter:* refused by the owner and the reviewer.

## Originals in the lists (D-77; Review 14, ruling 1)
**Status:** Proposed, 31 December 2026. Until then they were not asked about: they start while they are still being read.
- `engine::ClipLoader` gives every clip its level before a frame of it can be played, so the exception in `LoudGuard` is gone and the source check allows none.
- **Integer PCM, FLAC, ALAC, MP3** (the decoder gives 16-bit numbers) cannot exceed full scale. The level is that bound. Nothing is measured and nothing waits.
- **Float files** are read to their end once on the loader's thread and measured; then they load and start as before. The peak is kept in memory for exactly this file: path, size and time, as the library tells a changed file. No database, nothing on disk. The catalogue's own peak is not used: it does not say whether a value is not a number.
- **Other lossy files** (Vorbis, AAC) start at once, as before, and are looked at while they load.
- **While any but the first kind loads, a block above what its level says, or above 1.995 (just under 6 dB), is never made playable.** The clip ends before it, the file is measured, and the measured clip is offered, with the question. This also covers a file changed under the same size and time.
- After 100 ms of measuring the status line says so. Stop, Space or another choice ends it. A newer choice always wins.
- The question of a window that lies over the main one (Listen in the duplicate review) brings the main window to the front, and gives it back.
- *Not chosen:* a table of peaks in the database (a new version of it); the catalogue's peak; waiting for every file.
