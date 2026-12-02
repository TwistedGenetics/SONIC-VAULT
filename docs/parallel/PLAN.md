# Parallel development plan

**Authority.** The owner's "Authorisation for Parallel Development" of 1 December 2026 (decision D-29). It replaces strictly sequential phase gating with coordinated, dependency-aware parallel work. The master specification stays authoritative.

**Roles.**
- **Owner:** product decisions, GUI approval, release authorisation.
- **Claude:** implementation. One lead agent integrates; one agent works in each stream.
- **ChatGPT:** independent engineering authority: research, DSP assessment, architecture review, source audits, acceptance criteria.

Everything below is implementation planning, not evidence. Results are reported per stream in the [dashboard](DASHBOARD.md).

## 1. Streams and what this cycle delivers

Each stream has its own brief in [docs/streams/](../streams/), with scope, acceptance criteria, known limitations and integration dependencies.

| Stream | Branch | Started as | This cycle |
|---|---|---|---|
| **A** Core stability and Phase 1 closeout | `phase-1/final-closeout` | full development | closeout registers, waveform baselines (after the owner confirms the renderings), final CI, audition storage reconciliation, SV-R35 monitoring, SV-R44 (by the owner's decision), the Phase 1 beta |
| **B** Library organisation | `phase-2/library-organisation` | full development | GUI mockups for owner approval first; headless organisation model (groups, nested virtual folders, collections, smart folders, saved searches, ordering, colours, icon references); organisation backup and restore; PNG icon import checks; proposed schema |
| **C** Non-destructive sample editor | `phase-3/sample-editor` | full development | editor architecture; read-only review of Paula's Revenge; recipe model; deterministic offline renderer with the first stages; edit session with undo and redo; zero-crossing, markers, loops, slicing; stretch and pitch interfaces and an evaluation plan; GUI mockups |
| **D** Advanced AI and DSP | `phase-4/ai-dsp` | full development | research and model-licence survey; architecture for local inference, provenance and personalisation; isolated prototypes (key, BPM, octave errors, root notes, classification baselines) with DSP-Lab-compatible validation on synthetic material |
| **E** Similarity and large-scale indexing | `phase-5/similarity` | architecture and prototypes | architecture; prototypes for fingerprints, near-duplicates, embedding similarity and vector indexing; one-million-entry benchmarks on synthetic vectors |
| **F** Sample-pack creation and export | `phase-6/export` | architecture and prototypes | architecture; prototypes for pack construction, batch renaming, folder and ZIP export, manifests, hardware sampler profiles, render-cache management and the DAW drag matrix |

"Begin" means building, testing and documenting on the stream's branch. **Nothing reaches the stable beta or `main` without the owner's approval.**

## 2. Dependencies

The full graph is in the [dependency graph](../registers/dependency-graph.md). The rules that shape this cycle:

- **B, C and D depend only on Phase 1 code**, which is stable. They start now and run side by side.
- **E needs D's embeddings and features in production.** E's prototypes use the [embedding contract](../architecture/INTEGRATION-CONTRACTS.md#c2-features-and-embeddings) with synthetic vectors, so E does not wait for D.
- **F needs B's collections and C's rendering in production.** F's prototypes use the [collection](../architecture/INTEGRATION-CONTRACTS.md#c3-collections-and-pack-projects) and [render](../architecture/INTEGRATION-CONTRACTS.md#c4-rendering) contracts through mocks, so F does not wait for B or C.
- **Every schema change goes through one owner** (section 4). Streams B, C, D and F will each want tables; none adds a migration number itself.
- **A stays narrow.** It takes no feature work, so the Phase 1 beta stays stable.

Integration order, as work becomes ready: A, then B's schema, then C's recipe and renderer, then D's provenance, then E and F's production parts. A stream is integrated when its acceptance criteria are met and reviewed, not on a date.

## 3. Branches, worktrees and the existing pull requests

| Branch | Purpose | Who writes | Merges into |
|---|---|---|---|
| `main` | owner-approved stable code | nobody without the owner's approval | — |
| `phase-0/architecture` (PR #1) | Phase 0, unchanged | — | `main`, with owner approval |
| `phase-1/core-library` (PR #2) | Phase 1, stacked on PR #1 | Stream A, through its own PR | `phase-0/architecture`, then `main`, with owner approval |
| `develop` | integrated development | the lead only (merges of reviewed stream PRs) | `main`, through release PRs, with owner approval |
| `beta/*` | reproducible owner-testing builds | the lead, from Stream A only | never merged; tags of tested builds |
| `phase-1/final-closeout` | Stream A | Stream A | `phase-1/core-library` (so PR #2 carries the closeout) |
| `phase-2/library-organisation`, `phase-3/sample-editor`, `phase-4/ai-dsp`, `phase-5/similarity`, `phase-6/export` | Streams B to F | that stream's agent only | `develop`, through a pull request |

**Integration strategy for the stacked history.**
- `develop` starts at the tip of `phase-1/core-library` (`5676219`), so it contains Phase 0 and Phase 1 commit for commit. Nothing is copied, rebased or squashed.
- PRs #1 and #2 stay open and unchanged in purpose.
- Stream A's closeout reaches PR #2 through `phase-1/final-closeout`. The lead then merges `phase-1/core-library` into `develop` (a merge, not a rebase), so the same commits are shared.
- When the owner approves PR #1 and PR #2, `main` gets exactly those commits, and `develop` already contains them.

**Beta.** `beta/0.1.0-phase1` will point at the closeout build the owner can test. Only Stream A commits reach a beta branch; features from B to F never do until the owner approves them for a beta.

**Worktrees.** One worktree per stream, outside the main clone, at `/home/claude/sv-wt/<stream>`. One agent per worktree. No agent edits another stream's worktree or branch. The main clone (`/home/claude/sonic-vault`) is the lead's `develop` checkout.

## 4. Shared architecture and database governance

- **Architecture.** The authoritative shared specification is [SHARED-ARCHITECTURE.md](../architecture/SHARED-ARCHITECTURE.md). It indexes the Phase 0 architecture documents, which still hold, and adds module boundaries for the new streams. The contracts between streams are in [INTEGRATION-CONTRACTS.md](../architecture/INTEGRATION-CONTRACTS.md).
- **Database schema and migrations: one owner, the lead.**
  - Streams write proposed schema as SQL under `schema/proposed/<stream>-<topic>.sql`, with tests that apply it on top of the current schema in a test database.
  - The lead gives each one its migration number when it is integrated into `develop`, and records it in the [migration register](../registers/migration-register.md).
  - Numbers are allocated in that register and are not used by streams. A number is final only once it ships in a beta.
- **Method versions.** Every analysis or processing method that writes stored values has a version in the [method-version register](../registers/method-version-register.md). A stream that adds or changes a method adds a row; the lead resolves clashes.
- **Ownership.** The [module ownership register](../registers/module-ownership.md) says which stream owns which paths. Shared files (top-level CMake, CI, registers, `schema/`, `modules/sv_db`) belong to the lead. A stream that needs a change there asks the lead, or puts it in its PR clearly marked for the lead's review.

## 5. Continuous integration

- **Stream branches** run the stream checks: Linux libraries and tests with ASan and UBSan, plus the stream's own checks. This keeps hosted macOS minutes for integration, since the repository is private.
- **Pull requests into `develop` and `phase-1/core-library`, and pushes to `develop`, `main` and `beta/*`,** run the full workflow:
  - macOS app and tests, GUI screenshots, the evidence and interaction self-tests, DMG packaging;
  - Windows tests;
  - Linux tests with sanitizers;
  - the Linux GUI and its self-test;
  - Phase 0 schema checks.
- **No acceptance threshold is weakened** to make new work pass. A failure is fixed or recorded, never suppressed.
- **Not yet in CI, and owed before the integration branch can claim them:**
  - a ThreadSanitizer job on macOS (KI-21; the Linux TSan build exists locally);
  - DSP numerical validation against DSP-Lab profiles (Phase 3a);
  - a search performance threshold in CI. The 100k benchmark runs in the self-test; its threshold is checked on the reference Mac.

  These are listed on the dashboard, not claimed.

## 6. Rules for every stream agent

These are CLAUDE.md's rules, as they apply here.
- **Source audio** is never written. Tests hash fixtures before and after.
- **The audio thread** never locks, allocates, frees or touches disk, database, network or ML.
- **User data wins.** No automatic value overwrites a confirmed, overridden, locked or rejected one.
- **No invented claims.** A test that did not run is not a pass, and missing data is ERROR.
- **Licences first.** No dependency is added without a row in `docs/registers/`, and no GPL, AGPL or non-commercial code or weights.
- **Reuse with provenance.** Paula's Revenge and DSP-Lab are read only. Copied code carries a header naming the repository, path and commit.
- **GUI fidelity.** Concept 2 Modular Dark. Mockups come before substantial visual work, and screenshot baselines change only with approval.
- **Small commits** on the stream branch, an ADR for each significant decision, and approved requirements are never changed silently.
- **Fixtures.** Only synthetic or generated material. No commercial sample packs and none of the owner's files or names.
- **Local only.** No telemetry, cloud services or network at run time. Models are installed by the user and run locally.

Sandbox facts for agents:
- **No package installs.** The sandbox has no registry access, so work with what is installed (C++ toolchain, CMake, Ninja, Python 3 with NumPy, SciPy and scikit-learn).
- **Builds take the shared lock.** The machine has 2 cores and 7 GB, so every C++ build goes through `tools/dev/locked-build.sh`, one at a time.
- **No pushes.** Agents commit on their branch in their worktree; the lead pushes.

## 7. Reporting

[DASHBOARD.md](DASHBOARD.md) is the master development dashboard. Each stream reports:
- branch and commit;
- progress and completed deliverables;
- active tasks, blockers and dependencies;
- tests actually run, with results;
- outstanding findings;
- integration readiness;
- owner decisions needed.

The roadmap, engineering issue register and acceptance register are updated as streams progress.
