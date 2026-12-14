# D-14 real-sample reference set: plan for owner review

**Status:** a plan and local-only tooling, for the owner to review. Nothing here has been run on the owner's computer, and nothing will be until the owner says so. Builds and tests run only in this sandbox and in CI.

**Decision:** D-14, approved 30 November 2026:
- about 500 samples, expanded only if justified;
- built with the rapid review interface (F-01);
- separate train, validation and test sets;
- no duplicate or near-duplicate leakage;
- grouped by source pack or synthesis family.

**Why it is needed.**
- Everything Stream D has measured so far is synthetic: generated stimuli with the truth taken from the generator, plus C++/Python parity. None of it is evidence of accuracy on real music.
- The reference set is the first real-sample evidence. It is what calibration, thresholds and any accuracy statement will rest on: D-13 protocol, `tools/model-pipeline/svpipe/protocol.py`.

## 1. What leaves the Mac: nothing but aggregate results

| Data | Where it lives | Leaves the Mac? |
|---|---|---|
| Audio files | Where they already are, in the owner's library | **Never.** Nothing copies, uploads or commits them |
| File names, paths, folder and pack names, manufacturers, tags, comments | The owner's Sonic Vault database | **Never.** The tooling does not read paths or names, and the manifest validator refuses them |
| The manifest: hashes, labels, opaque group ids, splits | A folder the owner chooses on the Mac | **No.** It is not committed; the repository holds only the tooling and this plan |
| The local secret behind the opaque group ids | A file the owner creates on the Mac | **Never** |
| Evaluation reports: per-class metrics, calibration, timing; items by opaque id only | The Mac | **Only if the owner chooses to share them,** for review |

- **No commercial pack material enters the repository,** in any form.
- **What the evaluation stores per item:** the item's content hash and PCM hash (C1 hash texts), its labels, and an opaque group id. That is enough to find the file again in the owner's own database on the Mac, and to tell groups apart, without saying what they are.

## 2. Roles

- **The owner:**
  - decides whether to start;
  - runs the tools on the Mac;
  - reviews and labels every item;
  - confirms or rejects near-duplicate candidates;
  - records each item's source kind (own, synthetic, permissive, commercial);
  - decides whether any aggregate report is shared.
- **Stream D:** writes and tests the tooling on synthetic data, defines the format and checks, and analyses the reports the owner shares.
- **Stream E:** its duplicate and near-duplicate detection proposes candidate pairs. Only owner-confirmed pairs enter the manifest.
- **The lead:**
  - owns the F-01 review screen in the app;
  - decides any schema change. The manifest needs none: it is a local file.

## 3. Categories and stratification targets (for owner approval)

**Built-in taxonomy:** `schema/taxonomy.json` v1.0.0. Targets add up to 500 confirmed items. The tooling holds them in `svpipe/d14.py`, `TARGETS`.

| Stratum | Target | Notes (deliberately confusing cases included, doc 07 §4) |
|---|---|---|
| drums.kick | 40 | including 808 kicks (against 808 bass) and kick-bass hybrids |
| drums.snare | 40 | including claps and rimshots filed as snares (against clap) |
| drums.hihat | 30 | closed and open |
| drums.cymbal / crash / ride | 8 / 6 / 6 | ride against crash |
| drums.percussion | 20 | |
| drums.tom | 10 | |
| bass.sub | 25 | against bass.808 |
| bass.reese | 30 | wide detunes; against bass.sub |
| bass.808 | 25 | against drums.kick.808 |
| bass.other (fm, acid, wobble, neuro, distorted, analogue, ...) | 30 | |
| instrument.pad / pluck / stab / chord / lead / other | 20 / 15 / 15 / 10 / 10 / 10 | chords and stabs give key evidence |
| vocals | 25 | |
| fx | 35 | risers, impacts, noise, textures |
| loop.break / drum / bass / melodic | 40 / 20 / 15 / 15 | breaks give tempo evidence; melodic loops give key evidence |

**Musical attributes** are labelled where the owner can confirm them. They give the first real evidence for tempo, key and root note:
- `bpm` for loops and breaks;
- `key` for melodic loops, pads and chords;
- `root_midi` for pitched one-shots and basses.

Missing attributes are left out; they are never guessed.

**Limits:**
- at most 5 items from one pack or synthesis family (`MAX_PER_GROUP`), so at least about 100 groups;
- one copy per PCM hash;
- at least 3 test items per stratum (`MIN_TEST_PER_STRATUM`).

If a stratum cannot be filled from the owner's library, the shortfall is reported. It is not padded with near-copies.

## 4. How candidates are proposed (on the owner's Mac)

`tools/model-pipeline/d14_refset.py propose --db <Sonic Vault database> --secret <secret file> --out <folder>`
- **Read-only access.** It opens the owner's database read-only (SQLite `mode=ro`). The test checks that the file's bytes are unchanged.
- **What it reads:** analysed samples with both hashes, their primary active category (from names, folders, analysis or the owner), its source and confidence, and the pack's row id. It reads no paths, names or pack names.
- **Opaque groups.** The pack (or, outside a pack, the folder) becomes an opaque group id: an HMAC-SHA256 of its row id under the owner's local secret.
- **The review queue it writes** holds sample ids, strata and opaque groups. Per stratum it takes about 1.5 times the target, at most 5 per group and one per PCM hash.
- **Order within a stratum:**
  1. labels the owner already confirmed;
  2. then the least certain suggestions first (active learning, SURVEY.md §11);
  3. then a seeded shuffle.
- **The queue stays on the Mac.** It is the input of the review.

## 5. Review and labelling steps

The rapid review interface (F-01) is the tool D-14 names. Until F-01 exists, the Phase 1 Review tab and label editing can record the same user assertions.

1. **Audition** each queued sample and confirm or correct its category. The decision is stored as a user assertion (`user_confirmed` or `user_override`), which rescans and model upgrades never overwrite. Skipping is allowed: a skipped sample is simply not in the set.
2. **Add attributes** where they apply and the owner is sure of them: tempo, key, root note.
3. **Record each item's source kind:** own, synthetic (the owner's own engines), permissive (CC0 or CC BY), or commercial. Commercial items stay local like everything else; the field lets results be broken down, and keeps commercial material out of any training of shipped models (doc 07: their EULAs usually forbid it).
4. **Near-duplicates.** Stream E's detector lists candidate pairs among the reviewed items. The owner confirms or rejects each one; only confirmed pairs are used.
5. **Throughput target.** F-01's acceptance criteria apply: every action from the keyboard, and the next sample playing within the audition latency target. At about 10 seconds per item, 750 candidates take about two hours, which can be split over sessions.

## 6. Split rules and leakage checks

`d14_refset.py manifest` builds the manifest from the confirmed labels only; `d14_refset.py audit` checks it.

- **Leakage groups.** An item's pack or family group is merged (union-find) with every group it shares any of these with:
  - an identical file (content hash);
  - identical audio (PCM hash);
  - a confirmed near-duplicate pair.
- **Whole leakage groups go to one split.**
- **Split targets:** 60 % train, 20 % validation, 20 % test, dealt per stratum so that every stratum reaches every split. The assignment is deterministic for a recorded seed.
- **The audit fails on any of these:**
  - a group, content hash or PCM hash in two splits;
  - a confirmed near-duplicate pair across splits;
  - more than 5 items from one group.
- **The audit warns** about any stratum with fewer than 3 test items.
- **The test split is held out.** Nothing is tuned on it: thresholds and calibrators are fitted on train and validation (D-13 protocol).

## 7. Manifest format (version 2): hashes and labels only

```json
{"refset_version": 2, "created": "2026-12-02", "taxonomy_version": "1.0.0",
 "items": [{"id": "r0001", "content_hash": "xxh3-128:<32 hex>", "pcm_hash": "xxh3-128:<32 hex>",
            "labels": {"category": "bass.reese", "root_midi": 29},
            "label_source": "owner_confirmed", "group": "g-3f9a2c41d0e7", "source_kind": "commercial", "split": "train"}],
 "near_duplicates": [["r0001", "r0007"]]}
```

**The validator (`svpipe/d14.validate_manifest`) refuses:**
- any path, file name, folder, pack, manufacturer, title, comment, tag, bookmark, URL or UUID key, at any level;
- any value that looks like a path or an audio file name;
- hashes that are not C1 hash texts;
- group ids that are not opaque;
- labels that are not owner-confirmed.

**Superseded format.** Version 1 (`svpipe/refset.py`) carried a relative path. It is superseded by version 2; the evaluation looks files up by hash in the local database instead.

## 8. What the tooling is, and is not

- **Files:**
  - `tools/model-pipeline/svpipe/d14.py`: format, validation, strata, opaque groups, candidate proposal, leakage-free splits, audit;
  - `tools/model-pipeline/d14_refset.py`: the command line;
  - `tools/model-pipeline/test_d14.py`: tests on synthetic manifests and a synthetic database only.
- **Local-only.** No networking (the pipeline's static no-network test covers `svpipe`). Nothing reads or writes audio. The database is opened read-only.
- **Not built yet:**
  - the F-01 review screen (the lead and app work);
  - the evaluation run that finds files by hash in the local database. That is the D-13 protocol's adapter, to be updated from version-1 paths to hash lookup before the first real run.

## 9. What the owner is asked to approve

1. The targets in §3, or changes to them.
2. That the manifest and all results stay on the Mac, and that only aggregate reports by opaque id are shared, if the owner chooses.
3. The source-kind field and the rule that commercial items never train a shipped model.
4. When to start, and whether to use the Phase 1 Review tab before F-01 exists.
