# Reproduction of the committed Stream D validation records

Commit `d8c56bcc63d4c78ba3d98fad2eaf75208e5dce05`; Python 3.13.18, NumPy 2.5.3, SciPy 1.18.1, scikit-learn 1.9.1; Linux-6.18.44-fc-v1098-x86_64-with-glibc2.39.

Command: `python prototypes/ai-dsp/reproduce_baselines.py --out DIR`. Each record is run again with its frozen method versions and compared field by field (measured values, verdicts, stimuli and reasons must be identical). This shows the frozen methods still give their recorded results on synthetic material; it is not evidence of accuracy on real music.

| Record | Version set | Matrix | Recorded at | Records | Gating (this run) | Result | Differences |
|---|---|---|---|---|---|---|---|
| `validation.json` | 0.1.0 | original | `18bc853` | 1785 | PASS 1744, FAIL 5 | **IDENTICAL** | 0 |
| `quick/validation.json` | 0.1.0 (quick) | original | `18bc853` | 464 | PASS 426, FAIL 2 | **IDENTICAL** | 0 |
| `increment-2/fresh-0.2.0/validation.json` | 0.2.0 | fresh | `8ff2648` | 1789 | PASS 1779, FAIL 10 | **DIFFERENT** | 8 |
| `increment-2/review-01/dnb-0.2.0/validation.json` | 0.2.0 | dnb | `12ad256` | 732 | PASS 687, FAIL 23 | **IDENTICAL** | 0 |
| `increment-3/dnb-0.3.0/validation.json` | 0.3.0 | dnb | `41103a0` | 732 | PASS 702, FAIL 8 | **IDENTICAL** | 0 |
| `increment-3/fresh3-0.2.0/validation.json` | 0.2.0 | fresh3 | `41103a0` | 537 | PASS 391, FAIL 108 | **IDENTICAL** | 0 |
| `increment-3/fresh3-0.3.0/validation.json` | 0.3.0 | fresh3 | `41103a0` | 537 | PASS 440, FAIL 59 | **IDENTICAL** | 0 |
| `increment-4/dnb-tempo0.3.0/validation.json` | 0.3.0+tempo0.3.0 | dnb | `baea296` | 732 | PASS 705, FAIL 5 | **IDENTICAL** | 0 |
| `increment-4/fresh4-0.3.0/validation.json` | 0.3.0 | fresh4 | `baea296` | 119 | PASS 97, FAIL 22 | **IDENTICAL** | 0 |
| `increment-4/fresh4-tempo0.3.0/validation.json` | 0.3.0+tempo0.3.0 | fresh4 | `baea296` | 119 | PASS 101, FAIL 18 | **IDENTICAL** | 0 |
| `increment-5/fresh4-tempo0.3.1/validation.json` | 0.3.0+tempo0.3.1 | fresh4 | `10d3fb9` | 119 | PASS 103, FAIL 16 | **IDENTICAL** | 0 |
| `increment-5/fresh5-tempo0.3.0/validation.json` | 0.3.0+tempo0.3.0 | fresh5 | `10d3fb9` | 92 | PASS 67, FAIL 25 | **IDENTICAL** | 0 |
| `increment-5/fresh5-tempo0.3.1/validation.json` | 0.3.0+tempo0.3.1 | fresh5 | `10d3fb9` | 92 | PASS 66, FAIL 26 | **IDENTICAL** | 0 |
| `increment-6/fresh5-tempo0.4.0/validation.json` | 0.3.0+tempo0.4.0 | fresh5 | `fd3a94b` | 92 | PASS 73, FAIL 19 | **IDENTICAL** | 0 |
| `increment-6/fresh6-tempo0.3.1/validation.json` | 0.3.0+tempo0.3.1 | fresh6 | `fd3a94b` | 83 | PASS 72, FAIL 8 | **IDENTICAL** | 0 |
| `increment-6/fresh6-tempo0.4.0/validation.json` | 0.3.0+tempo0.4.0 | fresh6 | `fd3a94b` | 83 | PASS 78, FAIL 2 | **IDENTICAL** | 0 |

**15 of 16 records identical.**

## fresh-0.2.0: DIFFERENT

- TEMPOF-GATE-pad-A#-minor-saw.role: committed 'characterisation', now 'self-check'
- TEMPOF-GATE-pad-A#-minor-saw.reason: committed 'expected answer undefined (F-D8)', now 'expectation under review (F-D8)'
- TEMPOF-GATE-pad-C-major-saw.role: committed 'characterisation', now 'self-check'
- TEMPOF-GATE-pad-C-major-saw.reason: committed 'expected answer undefined (F-D8)', now 'expectation under review (F-D8)'
- TEMPOF-GATE-pad-D#-minor-square.role: committed 'characterisation', now 'self-check'
- TEMPOF-GATE-pad-D#-minor-square.reason: committed 'expected answer undefined (F-D8)', now 'expectation under review (F-D8)'
- TEMPOF-GATE-pad-G#-major-triangle.role: committed 'characterisation', now 'self-check'
- TEMPOF-GATE-pad-G#-major-triangle.reason: committed 'expected answer undefined (F-D8)', now 'expectation under review (F-D8)'
