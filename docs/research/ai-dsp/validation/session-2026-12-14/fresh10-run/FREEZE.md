# Set 0.6.0 frozen for its single fresh10 run (14 December 2026)

**Frozen set `0.6.0`**, as committed at `6fe58f7` (`run_validation.VERSION_SETS["0.6.0"]`):

| Method | Version |
|---|---|
| key | `key/0.5.0-proto` (unchanged since `c5a2b24`) |
| tempo | `tempo/0.6.0-proto` |
| root note | `root-note/0.5.0-proto` |
| octave check | `octave-check/0.2.0-proto` |

**Sources at `6fe58f7`** (SHA-256 of each file):

| File (`prototypes/ai-dsp/`) | SHA-256 |
|---|---|
| `svproto/key.py` | `6e92e71730d605b4004dcb06e86a1fa94964a1bd3042d3e17a7b5159bbe46577` |
| `svproto/tempo.py` | `f32e592bbac6e55d118c76cdc9b2f12b7db819d489bcd10f69b46d8c9fe178e2` |
| `svproto/pitch.py` | `91f365e87f427172d83682d807873c3714c8eba57139fd2eda76dbaac7cb0f1b` |
| `svproto/spectral.py` | `49449ebc7f18d4dec5508d243c53e615f7e01fb8fc9357a4fdcd0e753c9656ae` |
| `svproto/signals.py` | `bd3ee9f5bd67de7217160e90733ebec4eec9bda51d8433e4f509896036fbbf66` |
| `svproto/validation.py` | `2e09a791bd6eff44dde5b77983b5e2959eaec2fef8f14fa2ac285406eec75ded` |
| `run_validation.py` | `254102adfad53ff2f16b96e50d96be90bb638dcd5e6982b109dfc36c76cd1bd2` |

## Why fresh10 may judge it

- fresh10 (`bc48eff`, 00:14:57 UTC) was committed before this revision began: tempo/0.6.0 and root-note/0.5.0 were written
  after it, and were committed at `6fe58f7` (05:10:01 UTC).
- No real method has seen a fresh10 stimulus. Its structure test and the fingerprint check use stub methods only, and
  `run()` refuses fresh10 on every set that existed at `bc48eff` (`FRESH10_NOT_FOR`). Set `0.6.0` is not one of them.
- The revision was developed on the original, fresh and dnb matrices, fresh3 to fresh9, and generated sets only
  ([development record](../revision-0.6.0-development.md)).

## How it is run (exactly once)

```sh
/home/claude/lead/svrun.sh fresh10 docs/research/ai-dsp/validation/session-2026-12-14/fresh10-run/run-fresh10.sh <this freeze commit>
```

- [run-fresh10.sh](run-fresh10.sh) clones this repository at the freeze commit and checks that the tree is clean.
- **Step 1:** with stub methods, it checks that the stimuli are fresh10's committed ones (fingerprint
  `sha256:d68ef39e5a2f7988a16b6a9b0b7a4d3ff7ea281cc02af2181e9e3fdb44037551` over 581 calls, recorded at `bc48eff`).
  On any difference it stops before any real method runs.
- **Step 2:** it runs `python prototypes/ai-dsp/run_validation.py --matrix fresh10 --version 0.6.0` once.
- **Recording:** the raw records (`validation.json`, `validation.md`, stdout) are committed as they are, with the commit,
  environment and method they carry.

**Never re-run, and nothing is tuned on fresh10 afterwards.** Its gating results are reported as they come, as synthetic
evidence only, not as real-world musical accuracy. After this run fresh10 is used; the next revision needs new material.
