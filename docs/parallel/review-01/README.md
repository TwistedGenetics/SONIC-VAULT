# Independent Review 01: source-review packages

One package per stream, for the independent engineering authority. They answer "Parallel Development Independent Review 01" (D-33), deliverable 10.

Each package gives:
- the branch, its head commit and its pull request into `develop`;
- what was delivered, with each statement marked by who established it;
- the tests that were run, with commands and results;
- the findings, limitations, open questions and owner decisions.

**Kinds of evidence.** Everything here is implementation-generated, so none of it is independent verification. Statements are marked:
- **(lead-checked)**: the lead read it from CI logs or committed records, or ran it again;
- **(stream-reported)**: from the stream agent's report, not re-run by the lead.

A stream PR into `develop` stays a draft until this review. The lead merges it only after review, and nothing reaches a beta or `main` without the owner's approval (D-29).

| Stream | Package | Branch | Head |
|---|---|---|---|
| A Core stability, Phase 1 closeout, SV-R44 | [stream-A.md](stream-A.md) | `phase-1/final-closeout` | `0daa8c4` |
| B Library organisation | [stream-B.md](stream-B.md) | `phase-2/library-organisation` | `1826686` |
| C Sample editor | [stream-C.md](stream-C.md) | `phase-3/sample-editor` | `7b1aa9f` |
| D AI and DSP | [stream-D.md](stream-D.md) | `phase-4/ai-dsp` | `5f1d295` |
| E Similarity | [stream-E.md](stream-E.md) | `phase-5/similarity` | `73bcec1` |
| F Export | [stream-F.md](stream-F.md) | `phase-6/export` | `307beef` |
| Lead: shared contracts | PR #3, merged into `develop` (`35f3c33`) | `lead/contracts-1` | `ac765e2` |

**Shared contracts** (`modules/sv_contracts`, [INTEGRATION-CONTRACTS.md](../../architecture/INTEGRATION-CONTRACTS.md)):
- `sv::Result<T>` and the C1 `PcmReader` are on `develop`, from PR #3. CI run 46788752821 passed on every job, including Windows and macOS ThreadSanitizer (lead-checked).
- C3 `collections/1.1` paging was added afterwards.
- The streams adopt the contracts in their next increment. The heads listed above predate that adoption.

**Lead decisions for review:**
1. **Embedding identity uses the PCM hash, not the file hash.** D and E agree, each with conditions, given in their packages.
2. **Version rule.** A contract published in the docs but never implemented gets a minor bump at first publication. Major bumps apply from now on.
3. **E's index.** It holds one row per distinct PCM hash, and results are expanded to every sample with that audio.
4. **ADR numbers.** 0010 is SV-R44. Then B 0011–0015, C 0016–0020, D 0021, E 0022–0023, F 0024–0027.
