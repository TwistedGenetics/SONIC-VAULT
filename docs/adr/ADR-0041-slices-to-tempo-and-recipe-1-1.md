# ADR-0041: Break to tempo by slices, and recipe schema 1.1

**Status:** Proposed, 29 December 2026. Written for package B of D-67, under the conditions of Review 08 section 4. For the independent review.

## Context
No transparent stretcher passes our criteria; all measured ones blur attacks. A break can change its tempo without stretching: each slice keeps its sound and
moves. The markers of an edited sample can change later (ADR-0031), a stored recipe cannot, so the recipe must hold the slice points itself. Recipe 1.0 has no
place for them. Older apps read the same library and must never misread or overwrite what they do not know.

## Decision
- **Method `tg.slicefit/1`**, defined in [SLICEFIT-SPEC.md](../research/editor/SLICEFIT-SPEC.md): places by round-half-even, 3 ms fade-out, tail `gap` (default) or
  `repeat`. Its constants belong to the version, not to the recipe.
- **Recipe 1.1** adds `time.algorithm` = `slices`, `time.slice_points` (source frames at `source.sample_rate`, the first is the region start) and `time.tail`. The
  method's version is in the existing `engine.algorithms.stretcher`, and is required.
- **A recipe is 1.1 exactly when it uses slices.** A 1.1 recipe without slices is invalid, and slices in a 1.0 recipe too. Every other recipe keeps its bytes and its hash.
- **Refusal instead of guessing.** Points that do not fit the crop, reverse, pitch, loop, `fit_frames`: refused with the reason. Nothing sorts or moves points silently.
- **Off in the app.** `recipe::writeSchema11` is a compile-time constant, false. `editor::RecipeStore`, the only writer of recipes, refuses 1.1 while it is off. Reading always works.
- No database migration.

## Consequences
- A 1.0 app refuses each 1.1 recipe that it reads (three unknown things in each).
- The result of the compatibility gate with `3e40c8d6` and `44b401ff` is in [D67-B.md](../research/editor/D67-B.md). The switch stays off until its open point is decided.
- Moving the crop makes the points invalid: the editor must set them again.
- A later change of the fade, the tail or the curves is `tg.slicefit/2`.

## Alternatives
- *Points only in `virtual_slices`:* a marker moved later would change the sound of a stored recipe.
- *Constants (3 ms, 50 ms, 6 dB) as recipe members:* more to check and to test, no use for the person yet.
- *Recipe 2.0:* needs a migration, and gives no more protection: a 1.0 app refuses 1.1 as it is.
- *Points relative to the region:* shorter, but a changed crop would silently move all cuts.

## Extended 30 December 2026 (Review 09, section 3): the rule for slices that a marker points to

**Context.** The gate of D-67 failed: both fallback apps take a slice whose recipe they cannot read for a moved one, and Save or Make slices puts a 1.0 version over it. That needs a marker that points to a 1.1 edit.

**Decision**
- No slice marker may point to a sample whose current recipe is anything but a readable recipe of schema 1.0. A fitted slice is saved as a new sample, which no marker points to.
- The rule is enforced in the writing transaction, by **temporary triggers** on every connection that can write, and before that by the commands with a reason. Undo and Redo also read each recipe they set.
- Unreadable recipes and links that are wrong already fail closed: such a slice is not saved over, and a changed marker set of its break is refused until it is repaired. A refusal changes nothing.
- Temporary triggers are not in the library file: no migration, and an older app sees the same schema.

**Consequences**
- The switch stays off until the gate and criterion B5 are reviewed. The record is [D69-B.md](../research/editor/D69-B.md).
- A change of the schema must take the triggers away first (`unguardSliceLinks`); `migrate` does.
- A test or tool that wants to imitate a later app must do it on a connection without the triggers.

**Alternatives**
- *Checks in the editor only:* undo, copies, workers and later code would go round them.
- *Triggers in the library file:* a migration, and old apps would run them too.
- *Checking at commit:* SQLite has no such trigger; the order of the statements in all present commands never passes through a forbidden state.

## Extended 30 December 2026 (Review 10, section B): what "readable" means, one transaction for Save, and `tg.slicefit/2`

**Decision**
- **Readable is read, not believed.** The triggers ask `sv_recipe`'s own strict reader through an SQL function (`sv_slice_can_use`). Before, they looked at the version and two members, so a damaged text that calls itself
  1.0 could get under a link. Damaged text, or a failure while reading, means no. `sv_db` therefore links `sv_recipe` (which needs `sv_core` only): a callback that the app must set could be forgotten.
- **A connection opened before the library has its tables** looks again in each transaction. Before, it stayed without the rule.
- **What is there already and cannot be read is never saved over** by `RecipeStore::save` on a linked slice (`slice_unreadable`). A stored row whose text does not belong to its hash is not used for a new edit (`recipe_damaged`).
- **Save is one transaction and one undo step:** the break's edit, the new slice versions, the markers (`EditorDocument::save` with `WithSlices`). "Save As" with markers too. The window's own state changes only after the commit.
  As before, Undo in the main window takes the slices' part back; the break's own version stays in its versions list.
- **A fitted slice is saved as a new sample:** Save on it asks "Save as a new sample?". With 1.1 off, the answer is refused and nothing is written.
- **A permission beside the switch, for one self-test:** `AppModel::Options::schema11` is the switch by default. Only a build with `SV_SCHEMA11_SELFTEST` (off; no workflow names it; a test checks both) sets it, for the test's own library.
- **`tg.slicefit/2`** ([SLICEFIT2-SPEC.md](../research/editor/SLICEFIT2-SPEC.md)) is a method beside `/1`, not in its place. A stored `/1` recipe would keep its sound.

**Alternatives**
- *Checking the hash of every recipe in the triggers:* the reader is what decides whether an app can use a recipe; a wrong hash with a readable text harms no older app. `put` does compare the text.
- *Undo of the break's own version together with the slices:* changes what Undo does for every edited sample. Not asked for.

## Extended 30 December 2026 (Review 11, section 4): statements outside a transaction, and `/2` in recipe and renderer

**Decision**
- **The rule for slice links is set before a write, not before a transaction.** On a connection that was opened before the library had its slice tables, every statement that writes looks first whether they are there, inside a transaction or not. A text with several
  statements is run one by one there. If the rule cannot be set in full, the write is refused. All other connections pay one comparison.
- **`tg.slicefit/2` is a recipe value, with the tail `gap` only.** `/1` stays with both tails. `/2` with `repeat` is refused as an invalid recipe.
- **The stage is connected to the renderer, hidden:** `RenderOptions::enableSlices` is false, and a source check fails if anything in the product sets it. `writeSchema11` stays false.
- **Places are mapped slice by slice** (`sourceToOutputBoundary` and back), not in proportion.
- "Slices to N samples" stays two operations, Save and then the slices, each one transaction and one undo step. A test holds this.

**Consequences**
- The gate with the two real older apps must run again with `/2` recipes and this renderer before 1.1 is turned on.
- The editor's play position still assumes one speed for the whole sound (`timelineRatio`). Before there are controls it must use the mapping.

**Alternatives**
- *Refusing every write outside a transaction:* many present commands and tools write single statements, which SQLite makes whole by itself. The rule was missing, not the transaction.
- *`repeat` allowed in the recipe and refused in the renderer:* a stored recipe would then have a sound that nobody has accepted.

## Extended 31 December 2026 (Review 12, rulings 2 and 3): short slices, places, crop

**Decision**
- **A slice too short for its fade is refused, by its number** (`slices_attack`, [SLICEFIT2-SPEC.md](../research/editor/SLICEFIT2-SPEC.md) section 7). It is a rule of the render stage. `tg.slicefit/2` keeps its bytes, `/1` is not touched.
- **Every place is worked out slice by slice:** clips (ADR-0042), the spectrogram, fades. A recipe that the stage refuses has no places; before, a proportional place was given.
- **A crop of a fitted break sets the points for the new region.** Cuts inside it stay on their frames. Where the crop grows, the markers there give the cuts. An edge of a crop that is no marker never becomes a cut.
- **One slice of a fitted break, played or made into a sample, is that slice alone:** its own sound, whole, as a 1.0 recipe. It has no tempo to be fitted to, and a marker may point to it.
- Both switches stay off.

**Alternatives**
- *A shorter fade for short slices:* a click again, and other bytes under the same name. It would be a version of its own.
- *Refusing every crop of a fitted break:* safe, but a crop would then have to take the tempo away.

## Extended 31 December 2026 (Review 13, ruling 4): 25 ms before a gap

**Decision:** where a slice of `/2` fades out before a gap it must be at least 25 ms long, compared exactly. Shorter: refused (`slices_short`) with the slice's number and what to do. Not for slices without a fade, not for slices cut by a faster tempo (13 ms, as before), not at ratio 1, not for other modes.
It is a rule of using the method (`tg.slicefit.use/2`, [GAP-FADE-RULES.md](../../tests/dsp/slicefit2/GAP-FADE-RULES.md), section 6), so the method, recipe hashes and render keys stay as they are. `/2` was never switched on: no stored sound changes.

**Alternative:** *a new method identity for it:* the bytes of everything that renders are the same, so two names would mean one sound.
