# D-63, the joint tree: a fault found only there

**SV-ENG-039. A click beside the open Save & Add chooser closed it and also pressed what lay there.** On 1024 x 768 the place is the button Undo: the edit went a step back. Older than this cycle (D-62), on every display.

- **How it showed:** the Save & Add self-test at 1024 x 768 failed at "the edit and the planned folders are still here" (5 of 5 runs). The new check of the saved state was right: the edit had become an earlier one, which is saved. Shown by printing the recipe's hash before and after.
- **Cause:** the chooser listened for a press anywhere (`DestinationPicker::Outside`) and closed itself; the press went on to the control under it.
- **Correction:** an unseen component behind the chooser, over the window it lies in, takes the press (`DestinationPicker::Shade`). Presses in the main window outside a docked editor are not taken; they close the chooser and do what they do, as before.
- **Test:** a new step clicks on Undo beside the open chooser. Old code: fails at 1920 x 1200 (docked and own window) and at 1024 x 768 ([red](evidence/beside-red.txt)). Now: 3 runs each, 197 of 197 and 155 of 155 ([green](evidence/beside-green.txt)). No assertion was changed.
