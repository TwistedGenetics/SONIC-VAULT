# Development checkpoint (the one live recovery file)

Rewritten by the lead at every meaningful checkpoint (D-56 §9). After any interruption, read this first, then act on
"Exact next actions". History is in `SESSION-2026-12-14.md`; the model is in `ADAPTIVE-MODEL.md`.

**Updated:** 22 December 2026, 14:04 UTC. **State: PAUSED**, waiting for the owner's eight answers and ChatGPT's verdict. Nothing is running.

## Objective

SONIC-VAULT 0.2.0 Integrated Beta Test 1: one integration checkpoint with the essential corrections, one full CI matrix,
a macOS Apple Silicon DMG (an engineering test build until the owner approves a beta).

## Now

- **Run 27** (`51058822483`, `36039673`) read in full: only the four intended failures on macOS, macOS TSan and Windows; Linux sanitizers one
  more, a test time limit. Fixed in `69787c12` (tests only; passes under ASan locally), held on `integration-work/lead-run27-fix` and in the
  local integration tree. **Not pushed to the integration branch**, so that it shares the next CI run with the owner's changes.
- **Engineering test build:** `SONIC-VAULT-0.2.0-Integrated-Beta-Test-1-36039673-macOS.dmg`, SHA-256
  `a432095e75f142eba3618e68f757b5a28938ce6447018d6dfd303a5203842a77`, artifact `SONIC-VAULT-macOS-test-build` of run 27. The workspace cannot
  download it (network allowlist); the owner downloads it from the run page.
- **Review 04** is with the owner for ChatGPT. **Eight decisions** (`ESSENTIAL-8.md`) are with the owner.

## Active workers (0)

All suspended with pushed work; resume by message, never re-create: Stream 1 `a032969479c99a351` (`A-d52`); former C
`a4fe2ea96f8cbeb6b`, D `a823e6527c0ebd85f`, E `afd7632dc62239add` (`S2-review04`); former B `ad80b60a42e472843` (`B-d52`);
export worker `ac3b4d4e73e99aa48` (`F-d52`).

## Last tested head

`36039673`, run 27 (see Now). Last run with only the intended failures on every job: `e392b525`, run 26.

## Exact next actions

1. When the owner answers: build items 3 (constant `experimentalNearDuplicatesDefault`, pitch section under the switch), 42 (badge), 43 (interface
   scale setting) and 32 (two texts; 7 baselines for the owner's eye) as answered.
2. When ChatGPT answers: make only the corrections it asks for, one batch.
3. Then one CI run on the integration branch with those changes and `69787c12`, and the beta gate package (D-52 §8).
4. Nothing else authorised is needed for the beta. P2 and P3 items stay where ADAPTIVE-MODEL.md §4 lists them.

## One instruction to resume after any stop

Send this to the session: **"Continue from docs/parallel/CHECKPOINT.md"**.
