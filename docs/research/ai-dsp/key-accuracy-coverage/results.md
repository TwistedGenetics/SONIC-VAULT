# Key versions on the nine used key datasets: right / wrong / undetermined (22 December 2026)

Implementation-reported. Synthetic material; every dataset is development material (no untouched set exists); nothing here judges a method revision. Environment: shared Linux cloud VM, Python 3.13, NumPy 2.5.3, SciPy 1.18.1, `svrun` jobs intD-keymatrix-*, 22 December 2026 10:22 to 11:38 UTC. Scripts: `run_key_matrix.py`, `run_all.sh`, `aggregate.py`; raw records in `results/`.

## Per dataset and version (records that expect a key, then records that expect no key)

| Dataset | Version | Records | right key | wrong key | wrong pair | pair holding the right key | refused (a key existed) | refused correctly (no key exists) | a key for material with none | Other records (either-key, tuning) |
|---|---|---|---|---|---|---|---|---|---|---|
| original | key/0.1.0-proto | 138 | 97 | 1 | 0 | 0 | 1 | 14 | 0 | 25 |
| original | key/0.2.0-proto | 138 | 98 | 0 | 0 | 0 | 1 | 14 | 0 | 25 |
| original | key/0.3.0-proto | 138 | 98 | 0 | 0 | 0 | 1 | 14 | 0 | 25 |
| original | key/0.4.0-proto | 138 | 98 | 0 | 0 | 0 | 1 | 14 | 0 | 25 |
| original | key/0.5.0-proto | 138 | 98 | 0 | 0 | 0 | 1 | 14 | 0 | 25 |
| original | key/0.6.0-proto | 138 | 98 | 0 | 0 | 0 | 1 | 14 | 0 | 25 |
| fresh | key/0.1.0-proto | 110 | 96 | 0 | 0 | 0 | 0 | 14 | 0 | 0 |
| fresh | key/0.2.0-proto | 110 | 96 | 0 | 0 | 0 | 0 | 14 | 0 | 0 |
| fresh | key/0.3.0-proto | 110 | 96 | 0 | 0 | 0 | 0 | 14 | 0 | 0 |
| fresh | key/0.4.0-proto | 110 | 96 | 0 | 0 | 0 | 0 | 14 | 0 | 0 |
| fresh | key/0.5.0-proto | 110 | 96 | 0 | 0 | 0 | 0 | 14 | 0 | 0 |
| fresh | key/0.6.0-proto | 110 | 94 | 0 | 0 | 0 | 2 | 14 | 0 | 0 |
| dnb | key/0.1.0-proto | 31 | 12 | 12 | 0 | 0 | 0 | 6 | 1 | 0 |
| dnb | key/0.2.0-proto | 31 | 12 | 12 | 0 | 0 | 0 | 6 | 1 | 0 |
| dnb | key/0.3.0-proto | 31 | 24 | 0 | 0 | 0 | 0 | 7 | 0 | 0 |
| dnb | key/0.4.0-proto | 31 | 12 | 0 | 0 | 12 | 0 | 7 | 0 | 0 |
| dnb | key/0.5.0-proto | 31 | 12 | 0 | 0 | 12 | 0 | 7 | 0 | 0 |
| dnb | key/0.6.0-proto | 31 | 10 | 0 | 0 | 10 | 4 | 7 | 0 | 0 |
| fresh3 | key/0.1.0-proto | 387 | 209 | 91 | 0 | 0 | 27 | 13 | 14 | 33 |
| fresh3 | key/0.2.0-proto | 387 | 209 | 94 | 0 | 0 | 21 | 17 | 10 | 36 |
| fresh3 | key/0.3.0-proto | 387 | 248 | 56 | 0 | 0 | 20 | 25 | 2 | 36 |
| fresh3 | key/0.4.0-proto | 387 | 158 | 30 | 15 | 150 | 7 | 25 | 2 | 0 |
| fresh3 | key/0.5.0-proto | 387 | 210 | 0 | 0 | 150 | 0 | 27 | 0 | 0 |
| fresh3 | key/0.6.0-proto | 387 | 197 | 0 | 0 | 123 | 40 | 27 | 0 | 0 |
| fresh7 | key/0.1.0-proto | 600 | 319 | 201 | 0 | 0 | 56 | 13 | 11 | 0 |
| fresh7 | key/0.2.0-proto | 600 | 326 | 197 | 0 | 0 | 53 | 13 | 11 | 0 |
| fresh7 | key/0.3.0-proto | 600 | 343 | 181 | 0 | 0 | 52 | 21 | 3 | 0 |
| fresh7 | key/0.4.0-proto | 600 | 205 | 84 | 13 | 242 | 32 | 21 | 3 | 0 |
| fresh7 | key/0.5.0-proto | 600 | 288 | 0 | 0 | 288 | 0 | 24 | 0 | 0 |
| fresh7 | key/0.6.0-proto | 600 | 257 | 0 | 0 | 226 | 93 | 24 | 0 | 0 |
| fresh8 | key/0.1.0-proto | 432 | 247 | 160 | 0 | 0 | 25 | 0 | 0 | 0 |
| fresh8 | key/0.2.0-proto | 432 | 238 | 164 | 0 | 0 | 30 | 0 | 0 | 0 |
| fresh8 | key/0.3.0-proto | 432 | 238 | 164 | 0 | 0 | 30 | 0 | 0 | 0 |
| fresh8 | key/0.4.0-proto | 432 | 234 | 142 | 0 | 31 | 25 | 0 | 0 | 0 |
| fresh8 | key/0.5.0-proto | 432 | 359 | 26 | 0 | 36 | 11 | 0 | 0 | 0 |
| fresh8 | key/0.6.0-proto | 432 | 333 | 0 | 0 | 34 | 65 | 0 | 0 | 0 |
| fresh9 | key/0.1.0-proto | 384 | 133 | 196 | 0 | 0 | 31 | 9 | 15 | 0 |
| fresh9 | key/0.2.0-proto | 384 | 134 | 194 | 0 | 0 | 32 | 12 | 12 | 0 |
| fresh9 | key/0.3.0-proto | 384 | 134 | 194 | 0 | 0 | 32 | 21 | 3 | 0 |
| fresh9 | key/0.4.0-proto | 384 | 125 | 147 | 37 | 29 | 22 | 21 | 3 | 0 |
| fresh9 | key/0.5.0-proto | 384 | 295 | 0 | 0 | 36 | 29 | 24 | 0 | 0 |
| fresh9 | key/0.6.0-proto | 384 | 286 | 0 | 0 | 31 | 43 | 24 | 0 | 0 |
| fresh10 | key/0.1.0-proto | 456 | 131 | 253 | 0 | 0 | 48 | 11 | 13 | 0 |
| fresh10 | key/0.2.0-proto | 456 | 117 | 264 | 0 | 0 | 51 | 12 | 12 | 0 |
| fresh10 | key/0.3.0-proto | 456 | 117 | 264 | 0 | 0 | 51 | 18 | 6 | 0 |
| fresh10 | key/0.4.0-proto | 456 | 104 | 137 | 82 | 68 | 41 | 18 | 6 | 0 |
| fresh10 | key/0.5.0-proto | 456 | 311 | 73 | 6 | 36 | 6 | 21 | 3 | 0 |
| fresh10 | key/0.6.0-proto | 456 | 178 | 0 | 0 | 32 | 222 | 24 | 0 | 0 |
| fresh11 | key/0.1.0-proto | 532 | 247 | 214 | 0 | 0 | 43 | 13 | 15 | 0 |
| fresh11 | key/0.2.0-proto | 532 | 239 | 208 | 0 | 0 | 57 | 15 | 13 | 0 |
| fresh11 | key/0.3.0-proto | 532 | 214 | 236 | 0 | 0 | 54 | 21 | 7 | 0 |
| fresh11 | key/0.4.0-proto | 532 | 201 | 158 | 61 | 45 | 39 | 21 | 7 | 0 |
| fresh11 | key/0.5.0-proto | 532 | 252 | 215 | 36 | 0 | 1 | 27 | 1 | 0 |
| fresh11 | key/0.6.0-proto | 532 | 134 | 0 | 0 | 0 | 370 | 28 | 0 | 0 |

## All nine datasets pooled (they overlap in purpose and are all development material; a pooled figure is a count, not an accuracy)

| Version | Records | right key | wrong key | wrong pair | pair holding the right key | refused (a key existed) | refused correctly (no key exists) | a key for material with none | All wrong | All undetermined |
|---|---|---|---|---|---|---|---|---|---|---|
| key/0.1.0-proto | 3070 | 1491 | 1128 | 0 | 0 | 231 | 93 | 69 | 1197 | 324 |
| key/0.2.0-proto | 3070 | 1469 | 1133 | 0 | 0 | 245 | 103 | 59 | 1192 | 348 |
| key/0.3.0-proto | 3070 | 1512 | 1095 | 0 | 0 | 240 | 141 | 21 | 1116 | 381 |
| key/0.4.0-proto | 3070 | 1233 | 698 | 208 | 577 | 167 | 141 | 21 | 927 | 885 |
| key/0.5.0-proto | 3070 | 1921 | 314 | 42 | 558 | 48 | 158 | 4 | 360 | 764 |
| key/0.6.0-proto | 3070 | 1587 | 0 | 0 | 456 | 840 | 162 | 0 | 0 | 1458 |

## The curve: a refusal threshold added after the fact (descriptive; no threshold here is proposed or validated)

An answer (gate ok) is kept only when its raw margin (or raw score) is at least the threshold; otherwise it counts as refused. Records that expect a key, pooled over the nine datasets. Relative pairs are left as the method reported them.

| Version | margin >= | right | wrong | refused or pair | wrong share of answers |
|---|---|---|---|---|---|
| key/0.1.0-proto | 0 | 1491 | 1128 | 228 | 0.431 |
| key/0.1.0-proto | 0.02 | 1491 | 1128 | 228 | 0.431 |
| key/0.1.0-proto | 0.05 | 1358 | 952 | 537 | 0.412 |
| key/0.1.0-proto | 0.1 | 1049 | 666 | 1132 | 0.388 |
| key/0.1.0-proto | 0.15 | 794 | 370 | 1683 | 0.318 |
| key/0.1.0-proto | 0.2 | 548 | 184 | 2115 | 0.251 |
| key/0.1.0-proto | 0.3 | 163 | 20 | 2664 | 0.109 |
| key/0.1.0-proto | 0.5 | 0 | 0 | 2847 | n/a |
| key/0.2.0-proto | 0 | 1469 | 1133 | 245 | 0.435 |
| key/0.2.0-proto | 0.02 | 1469 | 1133 | 245 | 0.435 |
| key/0.2.0-proto | 0.05 | 1326 | 906 | 615 | 0.406 |
| key/0.2.0-proto | 0.1 | 1037 | 622 | 1188 | 0.375 |
| key/0.2.0-proto | 0.15 | 780 | 338 | 1729 | 0.302 |
| key/0.2.0-proto | 0.2 | 524 | 149 | 2174 | 0.221 |
| key/0.2.0-proto | 0.3 | 188 | 13 | 2646 | 0.065 |
| key/0.2.0-proto | 0.5 | 0 | 0 | 2847 | n/a |
| key/0.3.0-proto | 0 | 1512 | 1095 | 240 | 0.420 |
| key/0.3.0-proto | 0.02 | 1512 | 1095 | 240 | 0.420 |
| key/0.3.0-proto | 0.05 | 1358 | 884 | 605 | 0.394 |
| key/0.3.0-proto | 0.1 | 1076 | 617 | 1154 | 0.364 |
| key/0.3.0-proto | 0.15 | 827 | 360 | 1660 | 0.303 |
| key/0.3.0-proto | 0.2 | 581 | 169 | 2097 | 0.225 |
| key/0.3.0-proto | 0.3 | 211 | 14 | 2622 | 0.062 |
| key/0.3.0-proto | 0.5 | 0 | 0 | 2847 | n/a |
| key/0.4.0-proto | 0 | 1233 | 906 | 708 | 0.424 |
| key/0.4.0-proto | 0.02 | 1233 | 906 | 708 | 0.424 |
| key/0.4.0-proto | 0.05 | 1138 | 787 | 922 | 0.409 |
| key/0.4.0-proto | 0.1 | 950 | 621 | 1276 | 0.395 |
| key/0.4.0-proto | 0.15 | 775 | 457 | 1615 | 0.371 |
| key/0.4.0-proto | 0.2 | 613 | 351 | 1883 | 0.364 |
| key/0.4.0-proto | 0.3 | 313 | 238 | 2296 | 0.432 |
| key/0.4.0-proto | 0.5 | 0 | 208 | 2639 | 1.000 |
| key/0.5.0-proto | 0 | 1921 | 356 | 570 | 0.156 |
| key/0.5.0-proto | 0.02 | 1921 | 356 | 570 | 0.156 |
| key/0.5.0-proto | 0.05 | 1921 | 356 | 570 | 0.156 |
| key/0.5.0-proto | 0.1 | 1921 | 356 | 570 | 0.156 |
| key/0.5.0-proto | 0.15 | 1921 | 356 | 570 | 0.156 |
| key/0.5.0-proto | 0.2 | 1921 | 356 | 570 | 0.156 |
| key/0.5.0-proto | 0.3 | 1921 | 356 | 570 | 0.156 |
| key/0.5.0-proto | 0.5 | 1921 | 356 | 570 | 0.156 |
| key/0.6.0-proto | 0 | 1587 | 0 | 1260 | 0.000 |
| key/0.6.0-proto | 0.02 | 1587 | 0 | 1260 | 0.000 |
| key/0.6.0-proto | 0.05 | 1587 | 0 | 1260 | 0.000 |
| key/0.6.0-proto | 0.1 | 1587 | 0 | 1260 | 0.000 |
| key/0.6.0-proto | 0.15 | 1587 | 0 | 1260 | 0.000 |
| key/0.6.0-proto | 0.2 | 1587 | 0 | 1260 | 0.000 |
| key/0.6.0-proto | 0.3 | 1587 | 0 | 1260 | 0.000 |
| key/0.6.0-proto | 0.5 | 1587 | 0 | 1260 | 0.000 |

| Version | score >= | right | wrong | refused or pair | wrong share of answers |
|---|---|---|---|---|---|
| key/0.1.0-proto | 0 | 1491 | 1128 | 228 | 0.431 |
| key/0.1.0-proto | 0.5 | 1491 | 1128 | 228 | 0.431 |
| key/0.1.0-proto | 0.6 | 1491 | 1128 | 228 | 0.431 |
| key/0.1.0-proto | 0.7 | 1488 | 1124 | 235 | 0.430 |
| key/0.1.0-proto | 0.8 | 1410 | 975 | 462 | 0.409 |
| key/0.1.0-proto | 0.9 | 682 | 382 | 1783 | 0.359 |
| key/0.2.0-proto | 0 | 1469 | 1133 | 245 | 0.435 |
| key/0.2.0-proto | 0.5 | 1469 | 1133 | 245 | 0.435 |
| key/0.2.0-proto | 0.6 | 1469 | 1133 | 245 | 0.435 |
| key/0.2.0-proto | 0.7 | 1466 | 1125 | 256 | 0.434 |
| key/0.2.0-proto | 0.8 | 1367 | 915 | 565 | 0.401 |
| key/0.2.0-proto | 0.9 | 635 | 337 | 1875 | 0.347 |
| key/0.3.0-proto | 0 | 1512 | 1095 | 240 | 0.420 |
| key/0.3.0-proto | 0.5 | 1512 | 1095 | 240 | 0.420 |
| key/0.3.0-proto | 0.6 | 1505 | 1085 | 257 | 0.419 |
| key/0.3.0-proto | 0.7 | 1489 | 1061 | 297 | 0.416 |
| key/0.3.0-proto | 0.8 | 1340 | 837 | 670 | 0.384 |
| key/0.3.0-proto | 0.9 | 607 | 260 | 1980 | 0.300 |
| key/0.4.0-proto | 0 | 1233 | 906 | 708 | 0.424 |
| key/0.4.0-proto | 0.5 | 1233 | 906 | 708 | 0.424 |
| key/0.4.0-proto | 0.6 | 1223 | 906 | 718 | 0.426 |
| key/0.4.0-proto | 0.7 | 1217 | 896 | 734 | 0.424 |
| key/0.4.0-proto | 0.8 | 1121 | 717 | 1009 | 0.390 |
| key/0.4.0-proto | 0.9 | 530 | 384 | 1933 | 0.420 |
| key/0.5.0-proto | 0 | 1921 | 356 | 570 | 0.156 |
| key/0.5.0-proto | 0.5 | 1862 | 356 | 629 | 0.161 |
| key/0.5.0-proto | 0.6 | 1747 | 340 | 760 | 0.163 |
| key/0.5.0-proto | 0.7 | 1573 | 300 | 974 | 0.160 |
| key/0.5.0-proto | 0.8 | 1212 | 230 | 1405 | 0.160 |
| key/0.5.0-proto | 0.9 | 530 | 130 | 2187 | 0.197 |
| key/0.6.0-proto | 0 | 1587 | 0 | 1260 | 0.000 |
| key/0.6.0-proto | 0.5 | 1530 | 0 | 1317 | 0.000 |
| key/0.6.0-proto | 0.6 | 1429 | 0 | 1418 | 0.000 |
| key/0.6.0-proto | 0.7 | 1291 | 0 | 1556 | 0.000 |
| key/0.6.0-proto | 0.8 | 1011 | 0 | 1836 | 0.000 |
| key/0.6.0-proto | 0.9 | 462 | 0 | 2385 | 0.000 |


## Stored records (no method run): `tabulate_stored.py`

| Stored record | Version | right | wrong | wrong_pair | pair_with_right | refused | refused_correctly | wrong_answered | not_a_key_answer |
|---|---|---|---|---|---|---|---|---|---|
| `increment-2/fresh-0.2.0` | key/0.2.0-proto | 96 | 0 | 0 | 0 | 0 | 14 | 0 | 0 |
| `increment-2/review-01/dnb-0.2.0` | key/0.2.0-proto | 12 | 12 | 0 | 0 | 0 | 6 | 1 | 0 |
| `increment-3/dnb-0.3.0` | key/0.3.0-proto | 24 | 0 | 0 | 0 | 0 | 7 | 0 | 0 |
| `increment-3/fresh3-0.2.0` | key/0.2.0-proto | 209 | 94 | 0 | 0 | 21 | 17 | 10 | 36 |
| `increment-3/fresh3-0.3.0` | key/0.3.0-proto | 248 | 56 | 0 | 0 | 20 | 25 | 2 | 36 |
| `increment-4/dnb-tempo0.3.0` | key/0.3.0-proto | 24 | 0 | 0 | 0 | 0 | 7 | 0 | 0 |
| `increment-7/dnb-0.4.0` | key/0.4.0-proto | 12 | 0 | 0 | 0 | 12 | 7 | 0 | 0 |
| `increment-7/fresh3-0.4.0` | key/0.4.0-proto | 158 | 30 | 0 | 0 | 136 | 25 | 2 | 36 |
| `increment-7/fresh7-after` | key/0.4.0-proto | 205 | 84 | 13 | 242 | 32 | 21 | 3 | 0 |
| `increment-7/fresh7-before` | key/0.3.0-proto | 343 | 181 | 0 | 0 | 52 | 21 | 3 | 0 |
| `increment-8/fresh7-tempo0.4.2` | key/0.4.0-proto | 205 | 84 | 13 | 242 | 32 | 21 | 3 | 0 |
| `increment-8/fresh8-after` | key/0.4.0-proto | 234 | 142 | 0 | 31 | 25 | 0 | 0 | 0 |
| `increment-8/fresh8-before` | key/0.4.0-proto | 234 | 142 | 0 | 31 | 25 | 0 | 0 | 0 |
| `quick` | key/0.1.0-proto (profile=temperley) | 25 | 1 | 0 | 0 | 1 | 14 | 0 | 7 |
| `session-2026-12-14/fresh10-run/fresh10-0.6.0` | key/0.5.0-proto | 311 | 73 | 6 | 36 | 6 | 21 | 3 | 0 |
| `session-2026-12-14/fresh11-run/fresh11-0.7.0` | key/0.6.0-proto | 134 | 0 | 0 | 0 | 370 | 28 | 0 | 0 |
| `session-2026-12-14/fresh9-dev-0.4.0+tempo0.4.2` | key/0.4.0-proto | 125 | 147 | 37 | 29 | 22 | 21 | 3 | 0 |
| `session-2026-12-14/fresh9-dev-0.5.0` | key/0.5.0-proto | 295 | 0 | 0 | 36 | 29 | 24 | 0 | 0 |
| `validation.json` | key/0.1.0-proto (profile=temperley) | 97 | 1 | 0 | 0 | 1 | 14 | 0 | 25 |
| `key060-review/key-0.3.0-proto (fresh11, 15 Dec)` | key/0.3.0-proto | 214 | 236 | 0 | 0 | 54 | 21 | 7 | 0 |
| `key060-review/key-0.6.0-proto (fresh11, 15 Dec)` | key/0.6.0-proto | 134 | 0 | 0 | 0 | 370 | 28 | 0 | 0 |
