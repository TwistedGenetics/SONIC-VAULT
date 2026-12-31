# The Classic Akai stage in the fallback builds 3e40c8d6 and 44b401ff

30 December 2026, Review 09 section 3 ("the same class of problem with Akai recipe 1.0"). Linux only, isolated copies of a generated library. For the Mac preflight.

**Result: the fault of recipe 1.1 does not occur here.** Both old apps can read a recipe 1.0 with the stage. They show the stage, say that it is unavailable, and keep it. No Save, version, copy or
Make slices replaced a stretch because the app could not render it. No audio was written or played as if it were the edit. No original changed.
**Three limits** are below (section 3). None changes how an edit sounds by itself.

## 1. How it was tested
- The library was made with this branch, whose Akai code is that of the joint candidate `85a48458`, through the editor's own commands: 15 edits, 11 with a stretch (Classic by tempo, Revised ×1.5 with a
  long fade, Hard ×0.5 with pitch; versions with and without; a chopped break with one stretched slice; a stretched break and its slices; a break with markers only). The candidate had exported all of
  them before, so its render cache was full.
- **Real apps**, by mouse: open, play in the list and in the editor, Save unedited, Save after an edit, all stretch buttons, save as new, Off, a chopped break saved unedited and edited; Make slices in 44b401ff.
- **Their code**, 22 steps in each build (`tests/compat11-gate/akai.cpp`, `run_akai.py`), each on a fresh copy, and the same steps by the candidate for comparison. After each step every recipe was
  compared member by member, and every edit was rendered by the candidate.
  Output: [3e40c8d6](d69-b/akai-3e40c8d6.txt), [44b401ff](d69-b/akai-44b401ff.txt), [candidate](d69-b/akai-candidate.txt).

## 2. What they do

| Path | 3e40c8d6 | 44b401ff |
|---|---|---|
| Lists | right tempo and length; no waveform (that build draws none for any edit) | "This edit cannot be drawn: time stretching (stage 5b) is not implemented" ([picture](d69-b/akai-44b401ff-list.png)) |
| Play in a list | "Cannot play …: time stretching …", silent | the same |
| Editor | "Unavailable", Classic Akai marked, tempos shown; "Your edit cannot be played, exported or dragged out … Play and the keys give the ORIGINAL" ([picture](d69-b/akai-3e40c8d6-editor.png)) | the same ([picture](d69-b/akai-44b401ff-editor.png)) |
| A · Processed, Export, Render to store, drag out | off; B · Original is chosen and named | the same |
| Stretch buttons | dead, except Off | the same |
| Save, nothing edited | nothing written | the same |
| Save after another edit (gain, crop, fade, pitch, reverse) | new version **with** the stretch, unchanged | the same |
| Open a version, save it; save as new; copy; duplicate a folder | stretch kept | the same |
| Chopped break with stretched slices: Save, unedited or edited | no slice taken for moved, no question, slices untouched | the same |
| Make slices of a stretched break | slices with the stretch; slices made before are left alone | the same |
| Export and pack export | no file for these edits, with the reason. 3e40c8d6 writes the other files and lists these as failed | refused before it starts |
| Undo, redo, Recently deleted, collection and organisation backup, out and in | same rows after | the same |

## 3. Limits, for the owner's notes
1. **Wrong length after a save by an old app.** It stores the length without the stretch (2.43 s became 2.00 s) and shows it in lists, also in the new app, until the edit is saved again there with a
   change. Copies and slices made by the old app too. The sound is right; only the number is wrong.
2. **A long fade can be cut.** Is a fade-out longer than the sound *before* the stretch, a crop in the old app shortens it (120,000 to 87,200 frames in the test); in 44b401ff a higher pitch does so too.
   Earlier version kept.
3. **Off is one way.** The one button that works takes the stretch out. The old app cannot put it back, except by Undo or an earlier version. It is the person's own act.

Not a fault of the old apps, the candidate does the same: when a **marker really moves**, the slice gets a new version with the *break's* settings, and a stretch that only the slice had is gone from
the new version. Save asks and names the slice; Make slices says only "Slices whose markers changed get a new version". The earlier version stays.

## 4. Not verified
macOS. Sound from a device (this workspace has none; the refusal comes before the sound). Make slices by mouse in 3e40c8d6 and export by mouse (both by code only). Windows.
