# Set 0.7.0 frozen for its single fresh11 run (14 December 2026)

**Frozen set `0.7.0`**, as committed at `e2fd3c5` (`run_validation.VERSION_SETS["0.7.0"]`):

| Method | Version |
|---|---|
| key | `key/0.6.0-proto` |
| tempo | `tempo/0.7.0-proto` |
| root note | `root-note/0.6.0-proto` |
| octave check | `octave-check/0.2.0-proto` (unchanged) |

**Sources at `e2fd3c5`** (SHA-256 of each file):

| File (`prototypes/ai-dsp/`) | SHA-256 |
|---|---|
| `svproto/key.py` | `2f0eb521e18b40194d283ab86bc0810505c876d5dce8ab9a93a454f4d825c004` |
| `svproto/tempo.py` | `90cfd9b180a9a6a91ac088440b5ab3fdc1ae3a7866e61c7f8026899761e47628` |
| `svproto/pitch.py` | `85517b8dc1d707687287a1c2c36b905dfd9763d0ca798051974fc146c83a0d4d` |
| `svproto/spectral.py` | `49449ebc7f18d4dec5508d243c53e615f7e01fb8fc9357a4fdcd0e753c9656ae` |
| `svproto/signals.py` | `282e83f5c04e3c0a9e3ef57d8695a5ef504c8ffd276fb59aabc157b6fced0de9` |
| `svproto/validation.py` | `2e09a791bd6eff44dde5b77983b5e2959eaec2fef8f14fa2ac285406eec75ded` |
| `run_validation.py` | `f2b8159c7abbe1c776521fc120896cfc9c6afb45f8bebd519ab846c249dd3197` |

## Why fresh11 may judge it

- **Committed first.** fresh11 (`4f54120`, 09:00:18 UTC) was committed before this revision began. key/0.6.0,
  tempo/0.7.0 and root-note/0.6.0 were written after it and committed at `e2fd3c5` (11:31:47 UTC).
- **No real method has seen a fresh11 stimulus.**
  - Its structure test and the fingerprint check use stub methods only.
  - `run()` refuses fresh11 on every set that existed at `4f54120` (`FRESH11_NOT_FOR`). Set `0.7.0` is not one of
    them.
- **Developed elsewhere.** The revision was developed on the original, fresh and dnb matrices, fresh3 to fresh10, the
  stress null and loop set, and generated draws only ([development record](../revision-0.7.0-development.md)).
- **Roles set in advance.** fresh11's roles were set at its commit, before any result (`run_validation.py`, the fresh11
  section).

## How it is run (exactly once)

```sh
SV_PRIORITY=high /home/claude/lead/svrun.sh fresh11 docs/research/ai-dsp/validation/session-2026-12-14/fresh11-run/run-fresh11.sh <this freeze commit>
```

- **Clean clone.** [run-fresh11.sh](run-fresh11.sh) clones this repository at the freeze commit and checks that the tree
  is clean. It stops if a fresh11 record already exists in the worktree.
- **Step 1, stimulus check.** With stub methods, it checks that the stimuli are fresh11's committed ones: fingerprint
  `sha256:5900186068afcce234927f511282844c14c81cfa1d8c7e57be4121ec486062e6` over 697 calls, recorded at `4f54120`.
  On any difference it stops before any real method runs.
- **Step 2, the run.** `python prototypes/ai-dsp/run_validation.py --matrix fresh11 --version 0.7.0`, once.
- **Recording.** The raw records (`validation.json`, `validation.md`, stdout) are committed as they are, with the commit,
  environment and method they carry.

**Never re-run, and nothing is tuned on fresh11 afterwards.** Its gating results are reported as they come, as synthetic
evidence only, not as real-world musical accuracy. After this run fresh11 is used; the next revision needs new material.
