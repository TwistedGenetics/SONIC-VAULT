# SV-ENG-047 and SV-ENG-046 after Review 08

**How an Undo is recognised.** From the library's undo journal: the steps that Redo would take in this session. For every edited sample the slices of its
newest undone step are compared with the library. Editors are not compared any more, so changing or removing slices by hand is never taken for an Undo.

**Quit** asks only when such slices are missing now, also when no editor is open:
"You have undone previously saved slice markers. After quitting SONIC-VAULT, Redo cannot bring them back." with the samples and the number of markers.
**Restore slices and quit**, **Quit keeping Undo**, **Cancel**. **Closing an editor** has its own words, because Redo goes on working:
"Edit > Redo can bring them back until you quit SONIC-VAULT." A clean Quit or Close asks nothing.

**Restore.** By the real Redo, all steps in one transaction or none. When an unrelated undone change lies in between, it stays undone and only the markers come back, as a new
step. Refused, with nothing written and the app left open, when the slices were changed by something else since, or when the edited sample itself is gone.
A newer version saved elsewhere stays the current one.

| Case | Test |
|---|---|
| 0 to 1500 ms between the keys; editor inside the main window, in its own window, and closed | app |
| Two steps back and one forward; eight, four, two slices | app and library |
| Restore, Quit keeping Undo, Cancel; what is there after a restart (assertions) | app |
| Fewer slices saved by hand; a newer change that ended Redo; steps of an earlier session: no question | app and library |
| Unrelated undone change in between; two edited samples mixed | app and library |
| Slices changed by something else; sample in Recently deleted: refused, nothing written | library |
| Newer version saved elsewhere kept | library |

Library level: 115 assertions. App: 564 checks at 1920 x 1200, 0 fail. The restore reads no audio file, so a changed source does not matter to it.

**What stays as it was.** Redo of any other kind of change (groups, names, ratings) is still lost at Quit without a question, as before. When a new change is made after an Undo, Redo ends at once, and
slices undone before it are gone; that is how Undo works everywhere, and nothing asks. This correction does not make Undo outlive the app.

**SV-ENG-046.** The covered field now takes no text from the same moment on, by typing or by the way macOS hands over text; the 100 ms timer only moves the keyboard. Tested on Linux by the same functions macOS calls.

**Not verified: macOS, for both.** SV-ENG-047 stays open until then.
