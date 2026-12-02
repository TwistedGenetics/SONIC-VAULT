# Parallel Development Independent Review 02 (the reviewer's text)

Received from the owner on 2 December 2026, 10:37 London, with the owner GUI approval (D-34). Adopted as D-35; the lead's engineering adoptions are E-115. Copied verbatim below.

---

SONIC-VAULT — Parallel Development Independent Review 02

Date: 2 December 2026.

The independent reviewer has examined the master development dashboard, Review 01 stream packages, shared contract pull requests and reported cross-platform CI results.

All six development streams remain authorised to continue concurrently.

This is an interim engineering review, not unconditional merge or release approval.

A — Core stability

SV-R44’s centralised resolution architecture and migration 0008 are accepted in principle, subject to owner runtime testing and source verification.

Retain KI-69 concerning alias-target file watching.

Validate target moves and renames while the drive remains mounted, without relying solely on volume-signature changes.

Retain the SQL parameter-binding correction, strict STAT4 performance checks and Readers.cpp undefined-behaviour correction.

The change making UBSan reports fatal is approved.

For KI-71, investigate the SQLite sanitizer finding and upstream correction. Do not disable sanitizers for SQLite as a blanket workaround. Any exception must be narrowly justified and independently reviewed.

Continue SV-R35 and KI-66 monitoring.

The previous owner report establishes correct physical-volume classification but does not establish why all auditions were attributed to internal storage. Preserve that uncertainty.

B — Library organisation

Continue development of all non-visual components while awaiting owner design approval.

Engineering recommendations:

* Flat collections and nested folders.
* A 16-level nesting limit.
* Collapse and expansion should not consume the editing undo history.
* Default backup restoration should add a new group, not replace existing organisation.
* Destructive replacement requires explicit confirmation and a safety backup.
* Bound undo storage by bytes and document retention behaviour.
* Include custom icons in organisation backups.
* Canonically re-encode imported PNG icons after validation.
* Imported ratings and notes must not silently overwrite existing user metadata.
* Support both AND and OR smart-folder rules.
* D-09 independent virtual-sample copies remain authoritative.
* Duplicate sibling names require an unambiguous identity and user-facing distinction.

These are engineering recommendations; present any material workflow changes to the owner for approval.

Review the outdated bundled libpng dependency. Do not introduce a vulnerable decoder path.

The existing mutation tests are useful but do not replace coverage-guided fuzzing.

Complete schema 7-to-9 and 8-to-9 migration testing.

C — Sample editor

The reported cross-platform golden-render results are encouraging.

Retain all 17 golden audio and render-key comparisons.

Engineering recommendations:

* Default peak normalisation: −0.3 dBFS.
* TPDF dither when reducing to integer PCM, with appropriate user controls.
* Do not add dither to unchanged bit-perfect copies.
* Use region-mean subtraction for explicit DC-offset removal.
* Treat a DC high-pass filter as a separate processing method, with documented frequency and phase response.
* Use a clearly defined, invertible mid-side transform. Distinguish amplitude-preserving and energy-normalised conventions.
* For material shorter than the applicable loudness measurement window, refuse unsupported integrated-loudness claims rather than invent a value.
* Retain the proposed-method gate until numerical validation is reviewed.
* Refuse undefined ping-pong crossfade combinations.

The true-peak interpolator requires further comparison with an independent high-accuracy reference, including signals near Nyquist, intersample peaks, impulses and noise.

The observed 0.29 dB disagreement with libebur128 on noise is unresolved.

Retain the independent S-5 spectral measurement instrument and its 4 dB evaluation guard.

Do not increase the guard to make the current WSOLA evaluation baseline pass.

Record the four failed measurements individually.

Evaluate alternative stretchers against independent, preregistered criteria covering transient preservation, pitch accuracy, duration, pre-echo, stereo coherence and musical quality.

Transparent processing and intentionally vintage sampler processing must have separate acceptance criteria.

Continue licence review for Signalsmith, Bungee, Rubber Band, élastique, AKAIZER and any other proposed dependencies.

No dependency is approved solely by being named in this review.

Continue underlying editor development while awaiting the owner’s visual selection.

D — AI and DSP

Continue all unresolved findings without waiting for product decisions that are not needed for research.

Retain the original frozen method baselines and reproduce their results.

Do not treat synthetic validation or C++/Python parity as evidence of real-world musical accuracy.

The two revised unit-test bounds may be considered justified provisional numerical tolerances, provided their independent reference measurements are retained.

Do not move failed gating cases into characterisation merely to obtain a green run.

Restore or retain the original failing single-note key cases in the findings corpus.

Recommended analysis policies:

* Preserve half-time and double-time BPM alternatives.
* Refuse confident tempo predictions for material without adequate rhythmic evidence.
* Do not infer a stable BPM solely from three equally spaced hits.
* Preserve alternative octave candidates for weak-fundamental and Reese basses.
* Do not assume that the first chord establishes musical key.
* Distinguish relative major and minor ambiguity.
* Genre predictions for isolated one-shots should be low-confidence suggestions or unknown unless independently supported.
* Preserve explicit user labels and overrides.

Continue KI-64 refinement.

Retain the PCM-hash embedding identity with decoder and preprocessing provenance, versioned namespaces and region-specific identity.

Personal learning must remain opt-in and use confirmed labels.

E — Similarity

Continue development of the C++ engine.

The proposed labels Identical file, Same audio, Near duplicate and Similar sound are technically appropriate.

Repitched copy and Same sound, other note should remain separately identified relationships.

Never automatically remove, move or merge files.

The draft 95% recall@10 target remains in place. Current provisional one-million-vector results do not meet it.

Investigate the trade-offs between exact search, IVF-Flat, IVF-PQ and HNSW where licensing and resources permit.

Benchmark cold and warm caches, repeated runs, incremental updates, memory, persistence and rebuild times.

Do not choose the production index solely from synthetic-vector results.

Proceed with preparation of the reference-Mac generated-vector benchmark.

Develop a conservative strategy for preserving user pair decisions when decoder versions change the PCM hash.

F — Export

Continue development of the export engine, cache and hardware-profile validation.

MPC Live 3 remains the first hardware verification priority.

Do not claim MPC compatibility until representative XPM files and actual hardware tests support it.

Recommended subsequent verification order:

1. Polyend Tracker.
2. Dirtywave M8.
3. Ableton Push 3.
4. Roland P-6.
5. Roland MC-101 and MC-707.

Preserve channels by default. Stereo-to-mono conversion must be explicit or required by a verified hardware profile.

Keep manifests optional for generic sample packs and outside device-sensitive folders where necessary.

Mixed sample rates are a warning unless a specific verified hardware format requires uniformity.

Preserve kept renders until explicit owner-authorised deletion.

Test interrupted exports, replacement rollback, disk-full behaviour, Unicode collisions, case-sensitive and case-insensitive destinations, and platform path-length limits.

Continue C4 render/1.2 adoption and verify that precomputed render keys match actual render output keys.

Shared contracts and integration

The single-owner database migration strategy remains approved.

Retain separate file and PCM hashes.

Complete outstanding C1–C7 adoption and shared contract validation.

Update older review packages to reflect current branch heads.

Before merging any stream into develop, provide:

* Exact reviewed commit.
* Source-code paths.
* Current CI run.
* All failures, exclusions and skipped tests.
* Integration-contract versions.
* Migration compatibility.
* Remaining limitations.
* Independent acceptance criteria.

Do not treat green CI alone as independent acceptance.

Complete DSP-Lab numerical validation and the outstanding search-performance gates.

Maintain the protected stable beta.

Do not merge into main without owner approval.

Development continuity

Do not stop all six development streams while awaiting unrelated owner decisions.

Continue research, implementation, testing, documentation and isolated prototypes wherever the outstanding decision does not materially affect correctness or architecture.

Only pause the particular feature whose implementation genuinely requires a decision.

Consolidate owner questions into a short product decision package.

Separate engineering decisions from appearance and workflow decisions.

Maintain the master dashboard and individual review packages.

Do not modify Paula’s Revenge or DSP-Lab.

Provide the next progress report as Parallel Development Independent Review 03 evidence.