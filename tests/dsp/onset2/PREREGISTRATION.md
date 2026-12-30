# Preregistration: `tg.eval.onset/2` and criterion B5

30 December 2026. Pushed before any of the held-out sounds below was made. Matching: [MATCHING.md](MATCHING.md), pushed earlier.

## Frozen
| File | SHA-256, first 16 |
|---|---|
| `onset2.py`, the instrument | `8e76ee6b0ecc704e` |
| `sounds.py`, varied sounds and faults | `556cbb4ad5dd1f9b` |
| `qualify.py` | `d87dfda86be6ef96` |
| `judge.py` | `83fc4ac2c669ec87` |

Python 3 with NumPy 2.5.3 and SciPy 1.18.1. The product is `tg.slicefit/1` as at `306fb86a`, unchanged.

## How it was developed
Only on unprocessed development sounds: `dump development 910000 920000` and `sounds.py` from seed 930000. Window, bands, the least deviation (1.5) and the threshold (4.0) were chosen there.
`judge.py` was run once on processed development sounds to see that it ends without an error; its result was thrown away unread. Development result: qualified
([output](../../../docs/research/editor/d69-b/onset2-qualification-development.txt)).

Known before the run: 56 of 61 extra onsets on the dense development set lie where the generator cuts a kick off after 0.45 s. That is a real click which the annotation does not name.
They count as extra all the same. That takes about 0.7 of the budget before the product has done anything.

## Step 1, qualification, once
`dump heldout 740113001 740113101 qual`, then `qualify.py qual 740113201`.

| | Sounds | To pass |
|---|---|---|
| Q1 | 24 dense breaks, unprocessed | recall >= 0.95, extra <= hits / 7 |
| Q2 | 24 separated breaks, unprocessed | the same |
| Q3 | 18 dense and 18 separated sounds with three tempos, three decays, two spreads of level, three rates | the same, each half |
| Q4 | one hit in eight removed | still reported: at most 0.05 |
| Q5 | one hit in eight added between two others | reported: at least 0.70 dense, 0.95 separated |
| Q6 | one attack in eight softened to 30 ms | the attack energy notices (3 dB): at least 0.65 dense, 0.95 separated; unchanged ones called softened: at most 0.05 |

Q4 to Q6 are our own additions; their limits were set after the development run and before this one. All must pass. If one fails the instrument is not qualified, step 2 is not run, and B5 stays unresolved.

## Step 2, the product, once, only after step 1 has passed and is pushed
`dump heldout 740227001 740227101 product products`, then `judge.py product`: 24 dense and 24 separated breaks, x0.8, x0.9, x1.1, x1.25, both tails.
B5 passes when R1 >= 0.95, R2 >= 0.95 and extra <= hits / 7 for each set, ratio and tail. No change and no second run after it, whatever comes out.
The attack energy is reported beside it and cannot turn a failure into a pass. The results of `tg.eval.onset/1` stay as they are: B5 failed with it.

These are generated sounds. They say nothing about real breaks (B9, the owner's ears).
