# key/0.6.0 against key/0.3.0 on fresh11: the reviewer's package (Q40, owner question D-1)

**Question for the independent reviewer:** should the app's key suggestions move from `key/0.3.0` (the last accepted
default, what the app runs now) to `key/0.6.0`, whose policy is "no key rather than a wrong key"? The owner's side of
the same question is D-1 in [owner-questions/D.md](../../../parallel/owner-questions/D.md). **No switch has been made.**

**Evidence kind:** synthetic material only (generated chord loops, vamps, single notes and detuned chords whose truth
is their generator parameters). Nothing here is real-world accuracy; that needs the D-14 reference set.

## 1. What was run

- **Material:** fresh11's 532 key records (`run_validation.validate_key_fresh11`, committed at `4f54120`, unchanged):
  12 tonics x 3 timbres (saw 0.9 s chords 44.1 kHz with bass; square 1.15 s 48 kHz without bass; triangle 0.65 s
  48 kHz with bass) x 14 progressions in six families, plus 20 single notes and 8 single detuned chords.
- **fresh11's status:** used. Its single run judged set 0.7.0 (key/0.6.0-proto) on 14 December
  ([record](../validation/session-2026-12-14/fresh11-run/)). This comparison judges no revision and tunes nothing; it
  only runs two frozen versions on it. `run()` refuses fresh11 on sets older than 0.7.0 to keep it untouched before its
  run; [compare_fresh11_key.py](compare_fresh11_key.py) calls the committed harness function directly for that reason.
- **Versions:** the Python references `key/0.3.0-proto` and `key/0.6.0-proto` (frozen). The app runs their C++ ports
  `key/0.3.0` and `key/0.6.0`, with parity recorded in [PORT-VALIDATION.md](../PORT-VALIDATION.md) (key/0.6.0: 123
  parity records, all agreeing).
- **Reproduction check:** the key/0.6.0 re-run gives the recorded fresh11 run's result in all 532 records (0 differ).
- **Environment:** the shared cloud VM through `svrun.sh` ("intD-key060", 15 December 2026, 04:32–04:40 UTC), Python
  3.13, NumPy 2.5.3, SciPy 1.18.1, at `b8210420` (method code unchanged since `35b4055b`). Raw records, one line each:
  [key-0.3.0-proto.jsonl](key-0.3.0-proto.jsonl), [key-0.6.0-proto.jsonl](key-0.6.0-proto.jsonl).

## 2. Results

**Totals (532 records):**

| | right | wrong | refused |
|---|---|---|---|
| key/0.3.0 (in the app now) | 214 | **243** | 75 |
| key/0.6.0 | 134 | **0** | 398 |

**Record by record (rows: key/0.3.0, columns: key/0.6.0):**

| 0.3.0 \ 0.6.0 | right | refused |
|---|---|---|
| right | 94 | **120** (what 0.6.0 gives up) |
| wrong | **21** (what 0.6.0 corrects) | 222 (wrong keys removed by refusal) |
| refused | 19 | 56 |

key/0.6.0 never answers wrong where 0.3.0 was right, and never answers wrong at all on this material.

**By family:**

| Family (records) | 0.3.0 right → 0.6.0 refused | 0.3.0 wrong → 0.6.0 right | 0.3.0 wrong → 0.6.0 refused | Other |
|---|---|---|---|---|
| Scale-ambiguous loops, F-D24 (216) | 24 (all minor III-i-VII-i) | 0 | 173 | 19 refused by both |
| Two-chord vamps, F-D24 (144) | 89 (I-IV-I-IV 25, IV-I-IV-I 28, i-VI-i-VI 35, i-v-i-v 1) | 0 | 39 | 16 refused by both |
| I-iii loops, F-D25 (72) | 6 | 9 | 0 | 51 right by both; 6 refused → right |
| Controls I-IV-ii-V and i-iv-V-VI (72) | 1 | 12 | 3 | 43 right by both; 13 refused → right |
| Single notes, F-D12 (20) | 0 | 0 | 5 | 15 refused by both |
| Single detuned chords, F-D12 (8) | 0 | 0 | 2 | 6 refused by both |

**key/0.6.0's refusals (398):** `scale_ambiguous` 369, `atonal` 20, `static_harmony` 9.

**What 0.6.0 refuses that 0.3.0 answers right (120):** 89 two-chord vamps (I-IV, IV-I, i-VI) and 24 minor
III-i-VII-i loops. Their chords use five or six pitch classes, which fit the scales of two relative pairs, so 0.6.0
says "several keys fit" instead of choosing; 0.3.0's answers there come from profile correlation, which on the same
families is wrong 212 times (173 + 39). Also 6 I-iii loops and 1 control. This is the coverage cost already recorded on
development material (210 wrong keys removed, 216 right keys refused, of 2,514 records).

**What 0.6.0 gets right that 0.3.0 gets wrong (21):** 12 I-IV-ii-V controls, 9 iii-I-IV-V loops (F-D25), and one minor
control, where 0.3.0 reads the relative or a neighbouring key.

## 3. The exact switch

One constant pair in [`modules/sv_analysis/include/sv/analysis/ml_SuggestionMethods.h`](../../../../modules/sv_analysis/include/sv/analysis/ml_SuggestionMethods.h):

```cpp
inline constexpr KeyMethod suggestionKeyMethod = KeyMethod::v060;        // was v030
inline constexpr const char* suggestionKeyVersion = keyVersion060;       // was keyVersion: "key/0.3.0"
```

The test expectations that name `key/0.3.0` (`test_app_suggestions.cpp`) change with it, as a version change requires;
no other method, threshold or test changes.

## 4. What changes in the app

- **Re-measurement:** every analysed file's `key` stage is then at an older version, so each file's suggestions are
  measured again once: by the next scan, or by Library > Measure Suggestions where Stream A's D-11 option b is in the
  build. The pass measures a file's four suggestions together, so tempo, root note and the octave check are computed
  again too (same results). Cost per file: [suggestion-pass-cost.md](../validation/session-2026-12-15/suggestion-pass-cost.md).
- **Fewer key suggestions, none of the wrong ones above:** of fresh11's 504 loops, 335 that get a key from 0.3.0 would
  show "none" (120 of them right keys, 215 wrong), 21 wrong keys would become right, and 19 refusals would become right
  keys. fresh11 is built around the ambiguous families on purpose, so these proportions say nothing about a real
  library.
- **Two new reasons** in the Analysis tab: `scale_ambiguous` and `relative_ambiguous` (0.6.0 keeps 0.4.0's relative-pair
  rule). The tab needs plain words for them ("several keys fit"; "relative major or minor"), a two-line change in
  `AppModel.cpp`. A relative pair is shown only as that reason until the owner answers D-3 (Q42): no pair is stored as
  a value.
- **Nothing else:** suggestions stay evidence only; no resolved value, user value or label changes either way.

## 5. Recommendation (Stream D)

Switch to key/0.6.0 for the app's suggestions after the reviewer's look: on this material it removes every wrong key
(243 of 532) at the cost of 120 right ones, and a suggestion that is wrong costs the user more than none. The final
word on coverage belongs to real material (D-14).
