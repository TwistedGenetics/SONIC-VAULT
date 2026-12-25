# ADR-0037 — The source's root note travels in the render settings, never in a copy of the recipe

Status: **Proposed** 2026-12-23 by the Save & Add stream (D-59), mechanism accepted by the lead (contract owner).
Accepted when the owner approves it (ADR README).

## Context

A variation of a sample whose root note is known should state its own root in the exported file: the source's, moved by the repitch.
The editor has no control for a recipe's root, so recipes hold none. Writing the library's root into the recipe at Save would freeze
it: a root the person corrects later would not reach variations made before.

The obvious way is to fill the root into a copy of the recipe just before rendering. **It is wrong, for two reasons:**

- The dither's seed is taken from the source, the recipe's hash and the settings (`FileRenderer::encodeAndWrite`). A copy with a root
  has another hash, so every dithered file would get other dither: its audio would differ in the last bits from the file made before.
- The recipe's hash is also the identity of the variation in an export (a check that it was not saved again meanwhile), in the
  manifest, and in the records of the render store.

## Decision

1. `RenderSettings.sourceRoot` (contract `render/1.4`) carries the root. The renderer uses it only when the recipe holds none, and only
   when the recipe's `metadata_out` does not forbid a root.
2. It goes where loop points and root already go: into the settings text when there is something to write, and so into the render's
   key. A corrected root gives a new file. The dither is seeded from the settings without them (SV-ENG-001), so the audio is the same.
3. One function says which roots count: `library::establishedRootNote`. Set or accepted by the person, stored in the file, or written in
   the file's name with its octave. Not a measured root, not one from a folder's name, not a pitch class without an octave.
4. Export, Export Audio and drag-out ask it when the file is made. A folder's row shows the same value and where it comes from.

## Consequences

- With no root, the key and the file are byte for byte those of `render/1.3`; renders made before stay valid.
- Programs, pack checks and the `{root}` name token take a variation's root from the function that writes it into the file
  (`render::recipeMetadata`), a root of the recipe's own included. So file, program and name agree (lead, 23 December 2026).
- The automatic program layout looks at the roots before the repitch. Drum hits that share a root stay a drum kit, however each was
  repitched; so do several repitches of one sample. The keys in a multisample are those of the moved roots.
- An edit of a file whose own `smpl` chunk states a root now states that root too. Its source's loop is still not copied.
- Fine cents are not stored (as in `render/1.3`); a proposal is with the reviewer.
