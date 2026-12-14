# Inter-stream integration tests (plan)

Lead document for the independent engineering checkpoint of 2 December 2026. Stream tests prove each
stream against contract mocks; these tests prove the streams against each other. They live on an
integration branch (`integration/*`, built from `develop` plus the stream heads under test) until the
streams themselves are accepted into `develop`, then move to `tests/integration/` on `develop`.
Nothing here merges an unaccepted stream into `develop` or `main`.

| Area | What is proven | Streams | Inputs | Pass condition |
|---|---|---|---|---|
| Contracts | Every provider meets its contract's guarantees, not just the mock: C1 (`PcmReader`), C2 (D's provider), C3 (B's store), C4 (C's renderer), C6 (F's cache), C7 (B's backup) | all | the contract test suite run against real providers | every guarantee test passes against each real provider |
| Migrations | 0008 → 0009 (B) → 0010 (D) → 0011 (E) → 0012 (F) apply in order on a fresh database and on a schema-8 database made by `develop`; no shared table or index names; backups before migrating; rollback tests | lead, B, D, E, F | fresh and schema-8 fixtures | integrity ok, 0 foreign-key violations, each migration's own tests pass, user data unchanged |
| Rendering | C's real renderer produces renders whose keys equal the keys predicted before rendering (C4 1.2), across C's 17 golden renders, on all three platforms | C, F | C's golden set | F's `checkRenderKeys` reports no mismatch; golden renders byte-identical to the recordings |
| Similarity | D's embedding provider feeds E's index: C2 1.2 identity (`inputHash`, decoder, region) round-trips through storage; pair decisions survive a decoder change only under D-46's rule | D, E | synthetic fixtures | `sameInput` identity preserved; carry-over cases as specified |
| Export | A pack project from B's collections, rendered by C's renderer through F's cache and written by F's exporter, passes F's validator; nothing is written inside a library | B, C, F | synthetic library | validator OK; source hashes unchanged before and after |
| Organisation and editor GUI | The integrated app opens the organisation screens and the variant A editor on synthetic data; screenshots compared with the mockups (not baselines) | B, C | showcase data | comparison images produced; baselines untouched |

**Status:** plan. Rehearsal 1 (2–3 December) produced no result; its runs were killed (HANDOVER-2026-12-13 §4).

## Rehearsal 2 (14 December 2026, lead; local branches, not pushed)

Environment: cloud workspace, Linux x86-64, 2 vCPU, GCC 13.3, RelWithDebInfo, system SQLite 3.45.1
(SESSION-2026-12-14.md, "Build environment"). CI on Windows and macOS is still to come; it is the authority.

**Step 1: merge.** `develop` `9910459`, then the pushed stream heads in order: A `106eff2`, B `18abd0f`, C `f6f52b4`,
D `ec9d13d`, E `567fd3f`, F `b01f1cd`. **All six merge without a conflict** (`78785a2`). The tree builds (479 s). C's
`sv_recipe` and F's test-only recipe stand-in link side by side without a clash.

**Step 2: full suite as merged (no new migrations wired): 519 of 522 pass.** The 3 failures are exactly the intended
gating ones: key/0.3.0 F-D12 (D), `ai_dsp_port_validation_report` (D), S-5 (C). 2 are skipped (F's real read-only and
disk-full volume tests need a non-root user; they run in CI).

**Step 3: migrations 0009 to 0012 wired** from the proposals, byte for byte (`e6da783`: `0009_organisation` B,
`0010_ml_registry_and_provenance` D, `0011_near_duplicates` E, `0012_render_cache` F). The app's own `migrate()` takes
a library **from every released schema, 2 to 7 (the owner's library is at 7), to 12** without an error. The
upgrade test's `currentSchema() == 8` expands to `12 == 8`. Fresh libraries open at 12 throughout the suite.
**476 of 522 pass; 46 fail:** the 3 intended failures, plus 43 test-harness assumptions that 8 is the newest schema or
that a proposal is applied on top of the database. These are A's 0008 tests (2), B's organisation helpers `applyProposed` and `applyAsMigration9`
with `baseVersions()` (about 40) and F's proposed-schema test (1). No product failure was found. Streams A, B and F are making
those tests independent of later built-in migrations, with checks unchanged. D's order test documents that 11 needs 10 (lead
decision, 14 Dec).

**Step 4 (next):** re-run step 3 with the streams' robust tests; then the integration branch is pushed and run once on
the full CI matrix (`workflow_dispatch`, including macOS); then the GUI and render-key conformance checks
(rows "Rendering" and "Organisation and editor GUI" above), and the migration register updated.
