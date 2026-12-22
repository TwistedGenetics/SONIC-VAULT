"""near-duplicate/0.2-proto against 0.1 on generated audio (Stream E; protocol: docs/research/similarity/
NEAR-DUPLICATE-0.2-PROTOCOL.md, committed before this script).

    OPENBLAS_NUM_THREADS=1 python3 -I prototypes/similarity/eval_near_duplicates_v02.py --dev-grid --out FILE
    OPENBLAS_NUM_THREADS=1 python3 -I prototypes/similarity/eval_near_duplicates_v02.py --fresh --out FILE

0.2 = 0.1 (fingerprint/0.1-proto scores, the December thresholds) and a duration-consistency gate:
consistent(a, b) iff |d_a - d_b| <= max(slack, (1 - min_ratio) * max(d_a, d_b)), d the whole duration in seconds.

--dev-grid: builds the DEV split (seed 201) only, scores it with the fine fingerprint, evaluates 0.1 and every grid
setting of 0.2 at the medium and high thresholds, and names the setting the protocol's rule chooses.
--fresh: builds fresh set F1 (seed 601, fresh_sets.json) only, once, with the frozen gate (FROZEN below; refuses while
it is unset) and writes 0.1's and 0.2's results. It refuses to overwrite an existing result (a fresh set runs once).
Missing data is ERROR: without FFmpeg nothing is reported (status 2).
"""
from __future__ import annotations

import argparse
import json
import os
import sys
import time
from collections import Counter, defaultdict

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import audio_gen as ag                      # noqa: E402
import eval_near_duplicates as ev           # noqa: E402
import fingerprint as fpm                   # noqa: E402
from machine import environment, peak_rss_mib   # noqa: E402

METHOD_V01 = "near-duplicate/0.1-proto"
METHOD_V02 = "near-duplicate/0.2-proto"
# near-duplicate/0.1-proto's thresholds (DEV seed 201, 1 % and 0.1 % FPR; RESULTS.md section 1; the C++
# ClassificationThresholds nearMedium and nearHigh). Not re-chosen for 0.2.
MEDIUM = 0.8747609942638624
HIGH = 0.9726329876212781
GRID_MIN_RATIO = (0.50, 0.55, 0.60, 0.65, 0.70, 0.75, 0.80, 0.85)
GRID_SLACK = (0.05, 0.10, 0.15, 0.20)
DEV_SEED = ev.DEV_SEED
# Frozen after the DEV grid, in its own commit, before the fresh run: (min_ratio, slack_seconds).
FROZEN: tuple[float, float] | None = (0.70, 0.15)   # chosen by the rule on DEV seed 201 (results/near_duplicates_v02_dev_grid.json)


def consistent(da: float, db: float, min_ratio: float, slack: float) -> bool:
    return abs(da - db) <= max(slack, (1.0 - min_ratio) * max(da, db))


class TimedSplit(ev.Split):
    """eval_near_duplicates.Split with each item's duration kept (the fine fingerprint only)."""

    def _add(self, s: ag.Sound):
        super()._add(s)
        self.items[s.name]["duration"] = float(s.duration_s)


def build(seed: int, per_family: int, cross_negatives: int) -> TimedSplit:
    ev.METHODS = {"fine": fpm.DEFAULT}          # the Split computes only the fingerprint 0.1 and 0.2 share
    return TimedSplit(seed, per_family, cross_negatives)


def scored(split: TimedSplit):
    def add_d(rows):
        for r in rows:
            r["da"] = split.items[r["a"]]["duration"]
            r["db"] = split.items[r["b"]]["duration"]
        return rows
    return (add_d(ev.score_pairs(split, split.main, "fine")), add_d(ev.score_pairs(split, split.negatives, "fine")),
            add_d(ev.score_pairs(split, split.stress, "fine")))


def evaluate(pos, neg, stress, t: float, gate: tuple[float, float] | None) -> dict:
    def hit(r):
        return r["score"] >= t and (gate is None or consistent(r["da"], r["db"], *gate))
    tp = sum(hit(r) for r in pos); fp = sum(hit(r) for r in neg)
    per_rel = defaultdict(lambda: [0, 0]); fp_cat = Counter(); n_cat = Counter(); st = defaultdict(lambda: [0, 0])
    for r in pos:
        per_rel[r["category"]][0] += hit(r); per_rel[r["category"]][1] += 1
    for r in neg:
        n_cat[r["category"]] += 1; fp_cat[r["category"]] += hit(r)
    for r in stress:
        st[r["category"]][0] += hit(r); st[r["category"]][1] += 1
    return {"threshold": t, "gate": None if gate is None else {"min_ratio": gate[0], "slack_seconds": gate[1]},
            "tp": tp, "fn": len(pos) - tp, "fp": fp, "tn": len(neg) - fp,
            "recall": round(tp / len(pos), 4), "fpr": round(fp / len(neg), 5),
            "precision_in_this_set": round(tp / (tp + fp), 4) if tp + fp else None,
            "recall_by_relation": {k: round(v[0] / v[1], 4) for k, v in per_rel.items()},
            "fp_by_negative_category": {k: f"{fp_cat[k]}/{n_cat[k]}" for k in sorted(n_cat)},
            "stress_recall": {k: round(v[0] / v[1], 4) for k, v in st.items()},
            "positives_lost_to_the_gate": sorted([(round(r["score"], 4), r["b"], r["category"], round(r["da"], 3), round(r["db"], 3))
                                                  for r in pos if r["score"] >= t and not hit(r)])[:25]}


def choose(rows: list[dict], v01_recall: float) -> dict | None:
    """The protocol's rule: admissible = DEV recall at the medium threshold >= 0.1's - 0.005; the fewest DEV false
    positives; ties to the larger slack, then the smaller min_ratio."""
    ok = [r for r in rows if r["medium"]["recall"] >= v01_recall - 0.005]
    if not ok:
        return None
    return sorted(ok, key=lambda r: (r["medium"]["fp"], -r["slack"], r["min_ratio"]))[0]


def write(out: str, data: dict, refuse_existing: bool):
    if refuse_existing and os.path.exists(out):
        raise SystemExit(f"ERROR: {out} exists: a fresh set is run once (protocol)")
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    with open(out, "w", encoding="utf-8") as f:
        json.dump(data, f, indent=1, default=lambda o: o.tolist() if hasattr(o, "tolist") else str(o))


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    mode = ap.add_mutually_exclusive_group(required=True)
    mode.add_argument("--dev-grid", action="store_true")
    mode.add_argument("--fresh", action="store_true")
    ap.add_argument("--out", required=True)
    ap.add_argument("--smoke", action="store_true", help="DEV only: 1 original per family, 50 cross negatives (a code check, not a result)")
    a = ap.parse_args(argv)
    if a.smoke and a.fresh:
        print("ERROR: --smoke is for --dev-grid only", file=sys.stderr)
        return 2
    if not ag.ffmpeg_available():
        print("ERROR: ffmpeg not found; MP3/AAC variants cannot be made. No result is reported.", file=sys.stderr)
        return 2
    with open(os.path.join(HERE, "fresh_sets.json"), encoding="utf-8") as f:
        f1 = json.load(f)["near_duplicate_v02"]["F1"]
    if a.fresh:
        if FROZEN is None:
            print("ERROR: the gate is not frozen (FROZEN is unset): the fresh set is not run.", file=sys.stderr)
            return 2
        seed, label = f1["seed"], "F1 (fresh)"
    else:
        seed, label = DEV_SEED, "DEV"
    t0 = time.perf_counter()
    env = environment({"script": "eval_near_duplicates_v02.py", "mode": "fresh" if a.fresh else "dev-grid", "seed": seed,
                       "per_family": f1["per_family"], "cross_negatives": f1["cross_negatives"]})
    split = build(seed, 1 if a.smoke else f1["per_family"], 50 if a.smoke else f1["cross_negatives"])
    pos, neg, stress = scored(split)
    result = {"environment": env, "set": label, "seed": seed,
              "originals": len(split.originals), "main_positives": len(pos), "stress_positives": len(stress), "negatives": len(neg),
              "negative_categories": dict(Counter(r["category"] for r in neg)),
              "v01": {"method": METHOD_V01, "medium": evaluate(pos, neg, stress, MEDIUM, None), "high": evaluate(pos, neg, stress, HIGH, None)}}
    if a.fresh:
        result["v02"] = {"method": METHOD_V02, "gate": {"min_ratio": FROZEN[0], "slack_seconds": FROZEN[1]},
                         "medium": evaluate(pos, neg, stress, MEDIUM, FROZEN), "high": evaluate(pos, neg, stress, HIGH, FROZEN)}
    else:
        rows = []
        for mr in GRID_MIN_RATIO:
            for sl in GRID_SLACK:
                rows.append({"min_ratio": mr, "slack": sl, "medium": evaluate(pos, neg, stress, MEDIUM, (mr, sl)),
                             "high": evaluate(pos, neg, stress, HIGH, (mr, sl))})
        result["grid"] = rows
        best = choose(rows, result["v01"]["medium"]["recall"])
        result["chosen_by_the_rule"] = None if best is None else {"min_ratio": best["min_ratio"], "slack_seconds": best["slack"]}
    result["seconds"] = round(time.perf_counter() - t0, 1)
    result["peak_rss_mib"] = round(peak_rss_mib(), 1)
    write(a.out, result, refuse_existing=a.fresh)
    v = result["v01"]["medium"]
    print(f"{label} seed {seed}: {len(pos)} positives, {len(neg)} negatives")
    print(f"0.1 medium: recall {v['recall']}, FP {v['fp']}, FPR {v['fpr']}, precision in set {v['precision_in_this_set']}")
    if a.fresh:
        for lvl in ("medium", "high"):
            for ver in ("v01", "v02"):
                r = result[ver][lvl]
                print(f"{ver} {lvl}: TP {r['tp']} FN {r['fn']} FP {r['fp']} TN {r['tn']} recall {r['recall']} FPR {r['fpr']} precision {r['precision_in_this_set']}")
    else:
        for r in result["grid"]:
            m = r["medium"]
            print(f"0.2 min_ratio {r['min_ratio']:.2f} slack {r['slack']:.2f}: recall {m['recall']}, FP {m['fp']}, precision {m['precision_in_this_set']}")
        print("chosen by the protocol's rule:", result["chosen_by_the_rule"])
    return 0


if __name__ == "__main__":
    sys.exit(main())
