# ADR-0026 — Exports copy originals unchanged unless a target explicitly requires conversion

Status: **Proposed** 2026-12-02 (Stream F). Awaiting the owner. Implemented on `phase-6/export`
(`sv_export`: `planExport`, `outputFormatFor`, `RenderingItemSource`).

## Context
The spec's export steps (§19, doc 11 §2.4) copy an unedited original that is already in the export's
format, and render everything else. The independent reviewer (Parallel Development Independent Review
01) asked for sample rates, bit depths, channels and metadata to be preserved unless an explicit profile
requires conversion, with that stated and tested.

Converting more than necessary costs quality and loses metadata the device or DAW might read:
- resampling;
- requantising with dither;
- `smpl`, `acid`, `inst` and loop chunks dropped, unless the encoder writes them again.

Converting less than necessary makes files a device cannot load.

## Decision
- **Copies.** An original is **copied byte for byte** (method `copy`) unless the export's audio target
  is `convert` **and** the original does not already match the target. Matching means: its container is
  one the target accepts, and its rate, bit depth (integer or float) and channel count equal the
  target's wherever the target sets one (0 = keep the source's). A copy preserves everything, including
  every metadata chunk, because its bytes are the source's.
- **Conversion-only renders.** An original that does not match a `convert` target is rendered with C4's
  conversion-only entry point, `Renderer::convert` (recipe hash `sv-conversion-only/1`). It takes only
  the target's values; anything the target leaves at 0 keeps the source's value.
- **Virtual samples** are always rendered, with their recipe, through `Renderer::render`, at the target's
  format, or at their source's format when the target is `keep`.
- **Dither.** Integer renders are TPDF-dithered (a render quantises from float64, doc 11 §2.3); float
  renders are not dithered.
- **Manifest.** The manifest records, per item, `source_format` and `output_format` (container, rate,
  depth, float, channels, dither) and the method.
- **Device profiles say it explicitly.** `audio.mode` is `keep` or `convert`, with
  `accepted_containers`, `sample_rate`, `bit_depth` and `channels`. A profile that converts states
  exactly which values it requires.

## Consequences
- A `keep` export of originals is a set of exact copies. The tests show this with readers independent
  of `sv_export`:
  - files compared byte for byte, and by metadata chunk list, with their sources;
  - read with Python `wave`, a RIFF walker and ffprobe 6.1.1.

  The test sources cover six formats: 22.05 to 96 kHz, 16 to 32-bit, integer and float, mono and
  stereo, with and without `smpl` and `acid` chunks.
- A `convert` export (tested at 44.1 kHz, 16-bit) copies the item that already matches, with its `smpl`
  chunk, and converts only the five that do not.
- Metadata of rendered files (`smpl`, `inst`, `acid`, loops) is the C4 encoder's responsibility
  (doc 11). It is not claimed by Stream F until Stream C's renderer is integrated and tested.
- Hardware profiles currently propose `convert` targets (for example 44.1 kHz). Those values are to
  verify on the devices (owner tests). Until then a profile's conversion is a proposal, not a claim.

## Alternatives
- **Always render to the target format:** simpler, one path, but every original would be requantised
  and could lose its metadata, even when the device would take it as it is. Rejected.
- **Never convert; let devices cope:** loses the hardware-sampler use case (F-20), where some devices
  are expected to need specific rates or depths (to verify). Rejected.
- **Convert in sv_export itself (our own resampler and quantiser):** would duplicate C4. Conversion
  belongs to the renderer, so the same code makes previews, drag-outs and exports.
