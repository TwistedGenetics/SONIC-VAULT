"""pitch-variant/0.2-proto (E-113 tie margin) against the frozen 0.1, with thresholds per classification.

    OPENBLAS_NUM_THREADS=1 python3 prototypes/similarity/eval_pitch_variants_v02.py [--per-family 8]

Protocol, fixed before any 0.2 run (this file's first commit); everything not listed is the 0.1 protocol
(eval_pitch_variants.py, committed at 19eb732), reused by import, unchanged:
* The same splits, seeds (DEV 301 chooses, TEST 302 is reported), pairs and verification. Each pair is
  verified once; both versions' scores come from that one verification: 0.1 `effective` (strict "shift beats
  no shift") and 0.2 `effective_v02` (score - unshifted >= TIE_MARGIN_V02 = 0.001, chosen on the design seeds
  398 and 399 before any DEV or TEST run: pitch_variants.py says how).
* Regression check of the frozen 0.1: its DEV thresholds and TEST counts must equal results/pitch_variants.json
  (the 0.1 run). Any difference is reported as an ERROR and the run exits non-zero after writing the file.
* 0.2, overall: the DEV 1 % and 0.1 % FPR thresholds and the TEST figures, as for 0.1.
* Per classification (owner decision D-43: each its own confidence thresholds). A verified pair at or above a
  threshold is shown as "Repitched copy" when its likely mode is varispeed and as "Same sound, other note"
  otherwise (pitch_variants.relation). For each of the two:
  - its score on a pair is effective_v02 if the pair would be shown as that classification, else 0;
  - its DEV thresholds are those at which at most 1 % and 0.1 % of ALL DEV negatives would be shown as it
    ("no point" when that would need a threshold above 1.0);
  - TEST: recall over the positives it should name (true mode varispeed for "Repitched copy", keep_duration
    for "Same sound, other note"), its FPR over all TEST negatives (by category), and how many positives of
    the other mode it would name instead (mislabelled).
  Separately rendered other notes of one instrument are not in this protocol's splits (they are in
  eval_pitch_candidates.py); nothing here measures them.
* Ties: the pairs (positives and negatives, per split) on which 0.1 and 0.2 differ, by category, and how
  many of them have score - unshifted below 1e-9 (an exact or rounding-level tie).
Everything is generated; nothing is written but the result file. Missing data is ERROR.
"""
from __future__ import annotations

import argparse
import json
import os
import sys
import time
from collections import Counter

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import eval_pitch_variants as ev   # noqa: E402
import pitch_variants as pv        # noqa: E402
from machine import environment, peak_rss_mib   # noqa: E402

KINDS = {"repitched_copy": "varispeed", "same_sound_other_note": "keep_duration"}
FROZEN_V01 = os.path.join(HERE, "results", "pitch_variants.json")


def with_v02(recs: list[dict]) -> list[dict]:
    for r in recs:
        r["effective_v02"] = pv.effective_v02(r["score"], r["est_st"], r["near_dup_score"])
    return recs


def as_version(recs: list[dict], key: str) -> list[dict]:
    """Records whose "effective" is the given version's score (ev.at_threshold reads "effective")."""
    return [{**r, "effective": r[key]} for r in recs]


def kind_score(r: dict, kind: str) -> float:
    e = r["effective_v02"]
    return e if e > 0.0 and pv.relation(e, r["est_mode"], 0.0) == kind else 0.0


def threshold_or_none(neg_scores: np.ndarray, fpr: float):
    t = ev.threshold_at_fpr(neg_scores, fpr)
    return None if t > 1.0 or t <= 0.0 else t


def per_kind(dev_pos, dev_neg, test_pos, test_neg) -> dict:
    out = {}
    for kind, mode in KINDS.items():
        other = [m for m in KINDS.values() if m != mode][0]
        dev_scores = np.array([kind_score(r, kind) for r in dev_neg])
        k = {"positives_named": f"true mode {mode}", "points": {}}
        for label, fpr in (("dev_fpr_1pct", 0.01), ("dev_fpr_0.1pct", 0.001)):
            t = threshold_or_none(dev_scores, fpr)
            if t is None:
                k["points"][label] = {"threshold": None, "note": "no operating point: DEV negatives shown as this classification "
                                      "score too high (a threshold above 1.0 would be needed)",
                                      "dev_negatives_with_a_score": int((dev_scores > 0).sum()), "dev_negatives": len(dev_scores)}
                continue
            def named(r):
                return kind_score(r, kind) >= t
            pos = [r for r in test_pos if r["mode"] == mode]
            wrong = [r for r in test_pos if r["mode"] == other]
            fp = [r for r in test_neg if named(r)]
            by_cat = Counter(r["category"] for r in test_neg)
            fp_cat = Counter(r["category"] for r in fp)
            k["points"][label] = {
                "threshold": t,
                "dev": {"recall": ev._rate(sum(named(r) for r in dev_pos if r["mode"] == mode), sum(r["mode"] == mode for r in dev_pos)),
                        "fpr": ev._rate(sum(named(r) for r in dev_neg), len(dev_neg))},
                "test": {"recall": ev._rate(sum(named(r) for r in pos), len(pos)),
                         "recall_by_shift": {str(s): ev._rate(sum(named(r) for r in pos if abs(r["true_st"]) == s),
                                                              sum(abs(r["true_st"]) == s for r in pos)) for s in (1, 2, 12)},
                         "fpr": ev._rate(len(fp), len(test_neg)),
                         "fpr_by_negative_category": {c: ev._rate(fp_cat[c], n) for c, n in sorted(by_cat.items())},
                         "positives_of_the_other_mode_named_this": ev._rate(sum(named(r) for r in wrong), len(wrong))},
            }
        out[kind] = k
    return out


def disagreements(name: str, pos: list[dict], neg: list[dict]) -> dict:
    d = Counter()
    exact = Counter()
    for label, recs in (("positive", pos), ("negative", neg)):
        for r in recs:
            a, b = r["effective"] > 0.0, r["effective_v02"] > 0.0
            if a != b:
                key = f"{label}:{r['category'] if 'category' in r else r['mode']}:{'0.1 only' if a else '0.2 only'}"
                d[key] += 1
                if abs(r["score"] - r["near_dup_score"]) < 1e-9:
                    exact[key] += 1
    return {"split": name, "differ": dict(sorted(d.items())), "of_which_tie_below_1e-9": dict(sorted(exact.items()))}


def regression_check(ops01: dict) -> list[str]:
    if not os.path.exists(FROZEN_V01):
        return [f"frozen 0.1 result file missing: {os.path.basename(FROZEN_V01)}"]
    with open(FROZEN_V01, encoding="utf-8") as f:
        frozen = json.load(f)["operating_points"]
    errors = []
    for label in ("dev_fpr_1pct", "dev_fpr_0.1pct"):
        for part in ("dev", "test"):
            for key in ("threshold", "tp", "fn", "fp", "tn"):
                a, b = ops01[label][part][key], frozen[label][part][key]
                if a != b:
                    errors.append(f"0.1 {label} {part} {key}: {a} here, {b} in the frozen run")
    return errors


def run(per_family: int, out_json: str, dev_seed: int, test_seed: int, cross_negatives: int, check_frozen: bool) -> int:
    env = environment({"script": "eval_pitch_variants_v02.py", "per_family": per_family, "dev_seed": dev_seed, "test_seed": test_seed,
                       "cross_negatives": cross_negatives, "methods": [pv.METHOD, pv.METHOD_V02], "tie_margin_v02": pv.TIE_MARGIN_V02,
                       "rho_min": pv.RHO_MIN, "min_shift_st": pv.MIN_SHIFT_ST})
    t_all = time.perf_counter()
    scored, splits = {}, {}
    for name, seed in (("dev", dev_seed), ("test", test_seed)):
        sp = ev.Split(seed, per_family, cross_negatives)
        ev.score(sp, sp.positives)
        ev.score(sp, sp.negatives)
        cats = Counter(n["category"] for n in sp.negatives)
        for c in ("same_family", "other_family", "cross_variant", "unshifted_copy"):
            if cats[c] == 0:
                print(f"ERROR: no {c} negatives in {name}; no result is reported", file=sys.stderr)
                return 2
        splits[name] = {"positives": len(sp.positives), "negatives": len(sp.negatives), "negative_categories": dict(cats)}
        scored[name] = (with_v02(sp.positives), with_v02(sp.negatives))
        del sp
    dev_pos, dev_neg = scored["dev"]
    test_pos, test_neg = scored["test"]
    result = {"environment": env, "splits": splits, "versions": {}}
    for version, key in (("0.1", "effective"), ("0.2", "effective_v02")):
        dp, dn, tp, tn = (as_version(x, key) for x in (dev_pos, dev_neg, test_pos, test_neg))
        dev_scores = np.array([r["effective"] for r in dn])
        ops = {}
        for label, fpr in (("dev_fpr_1pct", 0.01), ("dev_fpr_0.1pct", 0.001)):
            t = ev.threshold_at_fpr(dev_scores, fpr)
            ops[label] = {"dev": ev.at_threshold(dp, dn, t), "test": ev.at_threshold(tp, tn, t)}
        result["versions"][version] = {"operating_points": ops}
    errors = regression_check(result["versions"]["0.1"]["operating_points"]) if check_frozen else ["regression check not run (design seeds)"]
    result["regression_check_of_frozen_0.1"] = {"status": "PASS" if not errors else "ERROR", "differences": errors}
    result["per_classification_v02"] = per_kind(dev_pos, dev_neg, test_pos, test_neg)
    result["v01_v02_disagreements"] = [disagreements("dev", dev_pos, dev_neg), disagreements("test", test_pos, test_neg)]
    result["total_seconds"] = round(time.perf_counter() - t_all, 1)
    result["peak_rss_mib"] = round(peak_rss_mib(), 1)
    result["environment"]["load_average_at_end"] = os.getloadavg()
    os.makedirs(os.path.dirname(out_json), exist_ok=True)
    with open(out_json, "w", encoding="utf-8") as f:
        json.dump(result, f, indent=1, default=lambda o: o.tolist() if hasattr(o, "tolist") else str(o))
    for version, v in result["versions"].items():
        for op, x in v["operating_points"].items():
            t = x["test"]
            print(f"{version} {op}: threshold {t['threshold']:.6f}; TEST recall {t['recall']} ({t['tp']}/{t['tp'] + t['fn']}), FPR {t['fpr']} ({t['fp']}/{t['fp'] + t['tn']})")
    for kind, k in result["per_classification_v02"].items():
        for op, x in k["points"].items():
            print(f"{kind} {op}: " + (f"threshold {x['threshold']:.6f}; TEST recall {x['test']['recall']}, FPR {x['test']['fpr']}" if x["threshold"] else x["note"]))
    print(f"regression check of 0.1: {result['regression_check_of_frozen_0.1']}")
    print(f"disagreements: {result['v01_v02_disagreements']}")
    print(f"total {result['total_seconds']} s, peak RSS {result['peak_rss_mib']} MiB")
    return 0 if not errors or not check_frozen else 3


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--per-family", type=int, default=8)
    ap.add_argument("--out", default=os.path.join(HERE, "results", "pitch_variants_v02.json"))
    ap.add_argument("--design-seeds", action="store_true", help="design seeds 398 and 399 (smoke tests only; no regression check)")
    ap.add_argument("--cross-negatives", type=int, default=ev.CROSS_NEGATIVES)
    a = ap.parse_args(argv)
    seeds = (398, 399) if a.design_seeds else (ev.DEV_SEED, ev.TEST_SEED)
    return run(a.per_family, a.out, *seeds, cross_negatives=a.cross_negatives, check_frozen=not a.design_seeds)


if __name__ == "__main__":
    sys.exit(main())
