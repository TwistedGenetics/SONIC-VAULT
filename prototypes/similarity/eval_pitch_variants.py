"""Pitch-variant evaluation on generated audio (Stream E prototype, B-13).

    OPENBLAS_NUM_THREADS=1 python3 prototypes/similarity/eval_pitch_variants.py [--per-family 8]

Protocol, fixed before any DEV or TEST run (this file's first commit):
* Splits. DEV (seed 301) chooses the score threshold; TEST (seed 302) is reported. Seeds 398 and
  399 were used while designing the method (RHO_MIN, the generators) and are not used here. The
  near-duplicate evaluation's seeds (98, 99, 201, 202) are not used either.
* Originals. `per-family` generated originals of each of the 12 families (audio_gen.FAMILIES).
* Positives, kind "pitch_variant". Each original repitched by -12, -2, -1, +1, +2 and +12 semitones,
  each with time change (sampler-style varispeed, Hermite, no anti-alias filter) and without it
  (own phase vocoder, then a band-limited repitch), with a random gain of +/-6 dB: 12 per original.
  The pair's order is random (seeded), so the method sees the variant first half of the time.
* Negatives ("unrelated controls" and related but unshifted copies):
  - every pair of different originals ("same_family" and "other_family");
  - CROSS_NEGATIVES random (original, pitch variant of a different original) pairs ("cross_variant");
  - each original against its own gain, trim and sample-rate-conversion copies ("unshifted_copy"):
    these are near duplicates (or nothing), never pitch variants.
* Operating points. The score thresholds at which the DEV negatives have a false-positive rate of
  at most 1 % and 0.1 %. TEST recall (overall, by shift and mode, by family) and FPR (overall and by
  negative category) are reported at those thresholds, with the counts.
* Also reported, on TEST: the estimated shift's error in cents and the likely-mode accuracy on true
  positives; how many pitch variants the near-duplicate fingerprint alone would accept at its own
  DEV points (0.8748 and 0.9726, results/near_duplicates.json), alone and when a pair the shift
  explains better is left to the pitch-variant kind, which must stay low for the kinds to stay apart; and candidate recall@k of the 66-d summary vector (not pitch-invariant), as a pointer
  for candidate generation, which waits for real embeddings.
* Pitch variants are their own kind until the owner's decision 7. Nothing here groups them.

Everything is generated (no recordings, nothing from any library); nothing is written but the
result file. No FFmpeg is needed. Missing data is ERROR: an empty category stops the run.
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

import audio_gen as ag              # noqa: E402
import fingerprint as fpm           # noqa: E402
import pitch_variants as pv         # noqa: E402
from machine import environment, peak_rss_mib   # noqa: E402

DEV_SEED, TEST_SEED = 301, 302
CROSS_NEGATIVES = 3000
UNSHIFTED_RELATIONS = ("gain", "trim", "resample")
NEAR_DUP_THRESHOLDS = {"dev_fpr_1pct": 0.8747609942638624, "dev_fpr_0.1pct": 0.9726329876212781}


class Split:
    def __init__(self, seed: int, per_family: int, cross_negatives: int = CROSS_NEGATIVES):
        self.seed = seed
        rng = np.random.default_rng([seed, 1])
        t0 = time.perf_counter()
        self.items: dict[str, pv.Item] = {}
        self.summary: dict[str, np.ndarray] = {}
        originals = ag.make_originals(seed, per_family)
        self.originals = [o.name for o in originals]
        fam = {o.name: o.family for o in originals}
        self.positives, self.negatives = [], []
        pitched = []
        for o in originals:
            self._add(o)
            for st in ag.PITCH_SHIFTS:
                for mode in ag.PITCH_MODES:
                    v = ag.make_pitch_variant(o, st, mode, rng)
                    self._add(v)
                    pitched.append(v.name)
                    if rng.random() < 0.5:
                        self.positives.append({"a": o.name, "b": v.name, "true_st": st, "mode": mode, "family": o.family})
                    else:
                        self.positives.append({"a": v.name, "b": o.name, "true_st": -st, "mode": mode, "family": o.family})
            for rel in UNSHIFTED_RELATIONS:
                c = ag.make_variant(o, rel, rng)
                self._add(c)
                self.negatives.append({"a": o.name, "b": c.name, "category": "unshifted_copy", "detail": rel, "family": o.family})
        for i, a in enumerate(self.originals):
            for b in self.originals[i + 1:]:
                cat = "same_family" if fam[a] == fam[b] else "other_family"
                self.negatives.append({"a": a, "b": b, "category": cat, "detail": f"{fam[a]}/{fam[b]}", "family": fam[a]})
        source = {p["b"] if p["a"] in fam else p["a"]: p for p in self.positives}
        seen = set()
        while len(seen) < cross_negatives:
            a = self.originals[int(rng.integers(len(self.originals)))]
            v = pitched[int(rng.integers(len(pitched)))]
            src = source[v]["a"] if source[v]["a"] in fam else source[v]["b"]
            if src != a:
                seen.add((a, v))
        for a, v in sorted(seen):
            p = source[v]
            self.negatives.append({"a": a, "b": v, "category": "cross_variant",
                                   "detail": "same_family" if fam[a] == p["family"] else "other_family", "family": fam[a]})
        self.build_seconds = time.perf_counter() - t0

    def _add(self, s: ag.Sound):
        self.items[s.name] = pv.prepare(s.x, s.sr)
        self.summary[s.name] = fpm.summary_vector(s.x, s.sr)


def score(split: Split, pairs: list[dict]) -> float:
    t = time.perf_counter()
    for p in pairs:
        a, b = split.items[p["a"]], split.items[p["b"]]
        m = pv.verify(a, b)
        p.update(score=m.score, effective=m.effective, est_st=m.semitones, est_mode=m.mode, matched_as=m.matched_as,
                 source=m.source, rho=m.rho, candidates=m.candidates, kept=m.kept, near_dup_score=m.unshifted)
    return time.perf_counter() - t


def threshold_at_fpr(neg_scores: np.ndarray, fpr: float) -> float:
    """Smallest threshold t (positive when score >= t) with FPR <= fpr on these negatives."""
    s = np.sort(neg_scores)[::-1]
    allowed = int(np.floor(fpr * len(s)))
    return float(np.nextafter(s[allowed], np.inf)) if allowed < len(s) else float(s[-1])


def _rate(hits, total):
    return {"rate": round(hits / total, 4), "count": f"{hits}/{total}"}


def effective(r: dict) -> float:
    """The pair's score as a pitch variant (pitch_variants.PitchMatch.effective)."""
    return r["effective"]


def at_threshold(pos: list[dict], neg: list[dict], t: float) -> dict:
    def accepted(r):
        return effective(r) >= t
    tp = sum(accepted(r) for r in pos)
    fp = sum(accepted(r) for r in neg)
    by_shift, by_fam, by_cat, by_detail = defaultdict(lambda: [0, 0]), defaultdict(lambda: [0, 0]), defaultdict(lambda: [0, 0]), defaultdict(lambda: [0, 0])
    for r in pos:
        k = f"{r['mode']} {abs(r['true_st'])}"
        by_shift[k][0] += accepted(r); by_shift[k][1] += 1
        by_fam[r["family"]][0] += accepted(r); by_fam[r["family"]][1] += 1
    for r in neg:
        by_cat[r["category"]][0] += accepted(r); by_cat[r["category"]][1] += 1
        if r["category"] in ("unshifted_copy", "cross_variant"):
            k = f"{r['category']}:{r['detail']}"
            by_detail[k][0] += accepted(r); by_detail[k][1] += 1
    tps = [r for r in pos if accepted(r)]
    cents = np.array([abs(r["est_st"] - r["true_st"]) * 100.0 for r in tps]) if tps else np.array([])
    return {
        "threshold": t, "tp": tp, "fn": len(pos) - tp, "fp": fp, "tn": len(neg) - fp,
        "recall": round(tp / len(pos), 4), "fpr": round(fp / len(neg), 5),
        "precision_at_this_ratio": round(tp / (tp + fp), 4) if tp + fp else None,
        "recall_by_mode_and_shift": {k: _rate(*v) for k, v in sorted(by_shift.items())},
        "recall_by_family": {k: _rate(*v) for k, v in sorted(by_fam.items())},
        "fpr_by_negative_category": {k: _rate(*v) for k, v in sorted(by_cat.items())},
        "fpr_by_negative_detail": {k: _rate(*v) for k, v in sorted(by_detail.items())},
        "true_positive_shift_error_cents": {"median": round(float(np.median(cents)), 2), "p95": round(float(np.quantile(cents, 0.95)), 2),
                                            "max": round(float(cents.max()), 2), "over_50_cents": int((cents > 50).sum())} if tps else None,
        "true_positive_mode": dict(Counter(f"{r['mode']} -> {r['est_mode']}" for r in tps)),
        "false_positives": sorted([(round(r["score"], 4), round(r["est_st"], 2), r["category"], r["detail"]) for r in neg if accepted(r)], reverse=True)[:30],
    }


def candidate_recall(split: Split, ks=(1, 5, 10, 20, 50)) -> dict:
    names = list(split.items)
    idx = {n: i for i, n in enumerate(names)}
    S = np.stack([split.summary[n] for n in names])
    res, cnt = defaultdict(lambda: np.zeros(len(ks))), Counter()
    for p in split.positives:
        orig, var = (p["a"], p["b"]) if p["a"] in split.originals else (p["b"], p["a"])
        sims = S @ S[idx[var]]
        sims[idx[var]] = -np.inf
        rank = int(np.sum(sims > sims[idx[orig]]))
        key = f"{p['mode']} {abs(p['true_st'])}"
        res[key] += np.array([rank < k for k in ks], dtype=float); cnt[key] += 1
    return {"pool_size": len(names), "k": list(ks), "by_mode_and_shift": {k: dict(zip(map(str, ks), (v / cnt[k]).round(4).tolist())) for k, v in sorted(res.items())}}


def run(per_family: int, out_json: str, dev_seed: int = DEV_SEED, test_seed: int = TEST_SEED,
        cross_negatives: int = CROSS_NEGATIVES) -> int:
    env = environment({"script": "eval_pitch_variants.py", "per_family": per_family, "dev_seed": dev_seed, "test_seed": test_seed,
                       "cross_negatives": cross_negatives, "method": pv.METHOD, "rho_min": pv.RHO_MIN,
                       "min_shift_st": pv.MIN_SHIFT_ST, "max_shift_st": pv.MAX_SHIFT_ST})
    t_all = time.perf_counter()
    result = {"environment": env, "kind": pv.KIND, "splits": {}}
    scored = {}
    for name, seed in (("dev", dev_seed), ("test", test_seed)):
        sp = Split(seed, per_family, cross_negatives)
        t_pos = score(sp, sp.positives)
        t_neg = score(sp, sp.negatives)
        cats = Counter(n["category"] for n in sp.negatives)
        for c in ("same_family", "other_family", "cross_variant", "unshifted_copy"):
            if cats[c] == 0:
                print(f"ERROR: no {c} negatives in {name}; no result is reported", file=sys.stderr)
                return 2
        result["splits"][name] = {
            "originals": len(sp.originals), "positives": len(sp.positives), "negatives": len(sp.negatives),
            "negative_categories": dict(cats), "items": len(sp.items),
            "generation_and_preparation_seconds": round(sp.build_seconds, 1),
            "verify_ms_per_pair": {"positives": round(1000 * t_pos / len(sp.positives), 1), "negatives": round(1000 * t_neg / len(sp.negatives), 1)},
            "negatives_with_a_kept_candidate": round(float(np.mean([n["kept"] > 0 for n in sp.negatives])), 4),
        }
        if name == "test":
            result["candidate_generation_summary_vector_test"] = candidate_recall(sp)
        scored[name] = (sp.positives, sp.negatives)
        del sp
    dev_pos, dev_neg = scored["dev"]
    test_pos, test_neg = scored["test"]
    dev_scores = np.array([effective(r) for r in dev_neg])
    ops = {}
    for label, fpr in (("dev_fpr_1pct", 0.01), ("dev_fpr_0.1pct", 0.001)):
        t = threshold_at_fpr(dev_scores, fpr)
        ops[label] = {"dev": at_threshold(dev_pos, dev_neg, t), "test": at_threshold(test_pos, test_neg, t)}
    result["operating_points"] = ops
    result["test_sweep"] = [{"threshold": t, "recall": round(float(np.mean([effective(r) >= t for r in test_pos])), 4),
                             "fp": int(sum(effective(r) >= t for r in test_neg)), "fpr": round(float(np.mean([effective(r) >= t for r in test_neg])), 5)}
                            for t in np.round(np.arange(0.60, 0.981, 0.02), 2).tolist()]
    result["near_duplicate_fingerprint_on_test_pitch_variants"] = {
        label: _rate(sum(r["near_dup_score"] >= t for r in test_pos), len(test_pos)) for label, t in NEAR_DUP_THRESHOLDS.items()}
    result["near_duplicate_fingerprint_on_test_pitch_variants_unless_the_shift_explains_them_better"] = {
        label: _rate(sum(r["near_dup_score"] >= t and r["near_dup_score"] >= r["score"] for r in test_pos), len(test_pos))
        for label, t in NEAR_DUP_THRESHOLDS.items()}
    result["near_duplicate_fingerprint_on_test_unshifted_copies"] = {
        label: _rate(sum(r["near_dup_score"] >= t for r in test_neg if r["category"] == "unshifted_copy"),
                     sum(r["category"] == "unshifted_copy" for r in test_neg)) for label, t in NEAR_DUP_THRESHOLDS.items()}
    result["total_seconds"] = round(time.perf_counter() - t_all, 1)
    result["peak_rss_mib"] = round(peak_rss_mib(), 1)
    result["environment"]["load_average_at_end"] = os.getloadavg()
    os.makedirs(os.path.dirname(out_json), exist_ok=True)
    with open(out_json, "w", encoding="utf-8") as f:
        json.dump(result, f, indent=1, default=lambda o: o.tolist() if hasattr(o, "tolist") else str(o))
    print(summary_markdown(result))
    return 0


def summary_markdown(r: dict) -> str:
    e = r["environment"]
    L = [f"Machine: {e['machine']}; {e['cpu']}, {e['logical_cpus']} logical CPUs; Python {e['python']}, NumPy {e['numpy']}, "
         f"SciPy {e['scipy']}; BLAS threads {e['blas_threads_env']}; commit {e['git_commit']}."]
    for name, s in r["splits"].items():
        L.append(f"{name}: {s['originals']} originals, {s['positives']} positives, {s['negatives']} negatives {s['negative_categories']}; "
                 f"verify {s['verify_ms_per_pair']} ms per pair")
    for op, v in r["operating_points"].items():
        t = v["test"]
        L.append(f"- {op}: threshold {t['threshold']:.4f} -> TEST recall {t['recall']} ({t['tp']}/{t['tp'] + t['fn']}), "
                 f"FPR {t['fpr']} ({t['fp']}/{t['fp'] + t['tn']})")
        L.append("  by mode and shift: " + ", ".join(f"{k} {x['rate']}" for k, x in t["recall_by_mode_and_shift"].items()))
        L.append("  FPR by category: " + ", ".join(f"{k} {x['count']}" for k, x in t["fpr_by_negative_category"].items()))
        L.append(f"  shift error (cents): {t['true_positive_shift_error_cents']}; mode: {t['true_positive_mode']}")
    L.append(f"near-duplicate fingerprint alone on TEST pitch variants: {r['near_duplicate_fingerprint_on_test_pitch_variants']}")
    L.append("  ... unless the shift explains them better: "
             f"{r['near_duplicate_fingerprint_on_test_pitch_variants_unless_the_shift_explains_them_better']}")
    L.append(f"near-duplicate fingerprint on TEST unshifted copies: {r['near_duplicate_fingerprint_on_test_unshifted_copies']}")
    L.append(f"total {r['total_seconds']} s, peak RSS {r['peak_rss_mib']} MiB")
    return "\n".join(L)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--per-family", type=int, default=8)
    ap.add_argument("--out", default=os.path.join(HERE, "results", "pitch_variants.json"))
    ap.add_argument("--design-seeds", action="store_true",
                    help="use the design seeds 398 and 399 instead of DEV and TEST (smoke tests and method design only)")
    ap.add_argument("--cross-negatives", type=int, default=CROSS_NEGATIVES)
    a = ap.parse_args(argv)
    seeds = (398, 399) if a.design_seeds else (DEV_SEED, TEST_SEED)
    return run(a.per_family, a.out, *seeds, cross_negatives=a.cross_negatives)


if __name__ == "__main__":
    sys.exit(main())
