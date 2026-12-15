# Export from old source rates: convert() from 8 to 192 kHz (`integration-work/C-rates`, 14 December 2026)

**The defect** (lead, 20:55). Stream F's export (ADR-0030) has two paths:
- a virtual sample is rendered at its source's rate, and that render is then converted with `convert()`;
- an original is converted with `convert()` directly.

`convert()` changed the sample rate only between 44.1, 48 and 96 kHz. So an item whose source was at 8,
11.025, 22.05, 32 kHz or any other rate failed to export at a different target rate, with
`unsupported_settings`.

**Regression test** (f0ccbcb, this branch): `tests/integration/export-contracts/test_export_end_to_end.cpp`,
"originals and virtual samples of 32 kHz and 22.05 kHz sources converted to 44.1 kHz".
- **What it exports:** the two originals, a 32 kHz virtual sample transposed down an octave and a
  22.05 kHz virtual sample reversed, to a 44.1 kHz 16-bit pack.
- **What it checks:** the job completes, the four items are done, every file is at 44.1 kHz, the lengths
  are 22,050, 22,050, 22,050 and 44,100 frames, and the library is unchanged.
- **Change to the test file:** `Pipeline` takes its list of sources (by default the existing four, so the
  other tests are unchanged).
- **Before the fix (at f0ccbcb):** it failed. All four items failed with `unsupported_settings`
  ("sample-rate conversion from 32000 Hz to 44100 Hz is not offered").

**The fix** (`phase-3/sample-editor` 697e71d, merged here as d7f6e25): `convert()` takes any whole-Hz source
rate from 8 to 192 kHz to an export rate. The targets are unchanged. The method, the measurements and the
SciPy re-measurement are in DSP-SPECIFICATIONS §9.1. No change was needed in `sv_export`.

**Runs at d7f6e25** (GCC 13.3; `svbuild.sh`/`svtest.sh`, normal lane):
- **The new end-to-end test:** passes.
- **Related tests:** F's other export and conformance tests, the conversion tests and golden pass, 18 of 18
  (golden: 17 of 17 renders and keys identical).
- **gui configuration, whole suite:** 589 of 592. The three that fail are the intended ones: `key/0.3.0`,
  the S-5 harness and `ai_dsp_port_validation_report`.
