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
