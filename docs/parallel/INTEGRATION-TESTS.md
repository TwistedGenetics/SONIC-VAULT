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

**Status:** plan. The first rehearsal (merge order A, B, C, D, E, F) is running; its conflicts, migration
chain result and test counts will be recorded here.
