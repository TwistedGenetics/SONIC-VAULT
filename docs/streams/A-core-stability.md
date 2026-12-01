# Stream A — Core stability and Phase 1 closeout

**Branch:** `phase-1/final-closeout` (from `phase-1/core-library`; PR into `phase-1/core-library`, so PR #2 carries the closeout). **Owner of:** Phase 1 code (fixes only), CI, schema and migrations (as the lead), registers. **Agent:** the lead.

## Scope this cycle
- Final acceptance registers; the closeout review package.
- Waveform screenshot baselines replaced from the closeout build's renderings once the owner confirms them (D-28; they also carry D-24's V-1 to V-4).
- Final CI validation, including the Linux report self-test restored at the closeout.
- Internal/external audition reporting reconciliation (SV-R38 closeout; the owner's 21:06:48 report decides which explanation applied).
- SV-R35 monitoring; KI-66 (hosted Windows timing) monitoring.
- SV-R44 (files found through a Finder alias cannot be opened): corrected only if the owner approves (migration 8 reserved).
- A reproducible Phase 1 beta: `beta/0.1.0-phase1` at a build with a verified DMG.

**Not in scope:** feature additions.

## Acceptance criteria
Phase 1 exit criteria in the [acceptance register](../registers/phase-1-acceptance.md); independent engineering acceptance; owner sign-off. No acceptance threshold weakened.

## Known limitations
See the [known issues](../registers/known-issues.md) (KI-66, KI-67, KI-68).

## Integration dependencies
None upstream. Every other stream depends on Phase 1 being stable; Stream A takes no feature work.
