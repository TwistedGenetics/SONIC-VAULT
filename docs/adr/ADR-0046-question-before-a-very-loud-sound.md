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
- **An original file played from the lists is not asked about.** It starts while it is still being read, so its peak is not known; only a 32-bit float file can exceed full scale at all. In the editor B is asked about like A.
- Export and dragged files are written as they are and ask nothing: no sound starts. The export sheet's previews are asked about.
- A sound with a value that is not a number does not start.

## Alternatives
- *Check in each way of starting:* what D-71 proposed; nothing would show a forgotten one.
- *Check in the engine:* the audio thread cannot ask, and would have to choose silence or a lower level by itself.
- *A limiter:* refused by the owner and the reviewer.
