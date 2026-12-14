"""Near-duplicate evaluation on generated audio (Stream E prototype, deliverable 2a).

    OPENBLAS_NUM_THREADS=1 python3 prototypes/similarity/eval_near_duplicates.py [--per-family 12]

Protocol
* Two splits with disjoint seeds: DEV (thresholds are chosen here) and TEST (reported). Seeds 98 and
  99 were used while designing the fingerprint and are not used here.
* Each split: `per-family` originals of each of 12 synthetic families (audio_gen.FAMILIES).
* Positives ("main"): one variant per original for each of gain, trim, sample-rate conversion, MP3
  and AAC re-encoding (FFmpeg as a tool), added white noise (25-40 dB SNR), mild EQ (+/-3-6 dB shelf
  or peak) and a combination. Stress positives (varispeed +/-1 semitone, 10 dB SNR noise, 1 kHz
  low-pass) are reported separately and are outside the fingerprint's design.
* Negatives: every pair of different originals (same family = hard, other family), noise twins
  (same parameters, different noise render; hat, snare, clap), and a random sample of
  (original, variant of a different original) pairs.
* Operating points: the score thresholds at which the DEV negatives have a false-positive rate of
  at most 1 % and 0.1 %. TEST precision, recall and FPR are reported at those thresholds, with the
  counts, so precision can be recomputed for any other ratio of duplicates to non-duplicates.
* Candidate generation (scaling): rank of the original among the nearest neighbours of each main
  variant by the 66-d summary vector, over everything generated in the split.

Missing data is ERROR: if FFmpeg is missing, the re-encoding variants cannot be made and the script
exits with status 2 instead of reporting a result without them.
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

import audio_gen as ag            # noqa: E402
import fingerprint as fpm         # noqa: E402
from machine import environment, peak_rss_mib   # noqa: E402

METHODS = {"fine": fpm.DEFAULT, "philips": fpm.PHILIPS}
DEV_SEED, TEST_SEED = 201, 202


class Split:
    def __init__(self, seed: int, per_family: int, cross_negatives: int):
        self.seed = seed
        rng = np.random.default_rng([seed, 1])
        t0 = time.perf_counter()
        self.items: dict[str, dict] = {}              # name -> {family, relation, source, fps, summary}
        self.audio_seconds = {k: 0.0 for k in METHODS}
        self.extract_seconds = {k: 0.0 for k in METHODS}
        originals = ag.make_originals(seed, per_family)
        self.originals = [o.name for o in originals]
        self.main, self.stress, self.twins = [], [], []
        for o in originals:
            self._add(o)
            for rel in ag.MAIN_RELATIONS:
                v = ag.make_variant(o, rel, rng); self._add(v); self.main.append((o.name, v.name, rel, o.family))
            for rel in ag.STRESS_RELATIONS:
                v = ag.make_variant(o, rel, rng); self._add(v); self.stress.append((o.name, v.name, rel, o.family))
            if o.family in ag.NOISE_FAMILIES:
                t = ag.noise_twin(o, seed); self._add(t); self.twins.append((o.name, t.name, "noise_twin", o.family))
        fam = {n: self.items[n]["family"] for n in self.originals}
        self.negatives = []
        for i, a in enumerate(self.originals):
            for b in self.originals[i + 1:]:
                self.negatives.append((a, b, "same_family" if fam[a] == fam[b] else "other_family", fam[a]))
        self.negatives += self.twins
        variants = [m[1] for m in self.main]
        src = {m[1]: m[0] for m in self.main}
        seen = set()
        while len(seen) < cross_negatives:
            a = self.originals[int(rng.integers(len(self.originals)))]
            v = variants[int(rng.integers(len(variants)))]
            if src[v] != a:
                seen.add((a, v))
        self.negatives += [(a, v, "cross_variant", fam[a]) for a, v in sorted(seen)]
        self.build_seconds = time.perf_counter() - t0

    def _add(self, s: ag.Sound):
        rec = {"family": s.family, "relation": s.relation, "source": s.source, "fps": {}}
        for k, p in METHODS.items():
            t = time.perf_counter()
            rec["fps"][k] = fpm.fingerprint(s.x, s.sr, p)
            self.extract_seconds[k] += time.perf_counter() - t
            self.audio_seconds[k] += min(s.duration_s, p.max_seconds)
        rec["summary"] = fpm.summary_vector(s.x, s.sr)
        self.items[s.name] = rec                      # the audio itself is not kept


def score_pairs(split: Split, pairs, method: str):
    out = []
    for a, b, cat, fam in pairs:
        m = fpm.compare(split.items[a]["fps"][method], split.items[b]["fps"][method])
        out.append({"a": a, "b": b, "category": cat, "family": fam, "score": m.score, "comparable": m.comparable})
    return out


def threshold_at_fpr(neg_scores: np.ndarray, fpr: float) -> float:
    """Smallest threshold t (a score is positive when score >= t) with FPR <= fpr on these negatives."""
    s = np.sort(neg_scores)[::-1]
    allowed = int(np.floor(fpr * len(s)))
    return float(np.nextafter(s[allowed], np.inf)) if allowed < len(s) else float(s[-1])


def at_threshold(pos, neg, stress, t):
    tp = sum(r["score"] >= t for r in pos); fn = len(pos) - tp
    fp = sum(r["score"] >= t for r in neg); tn = len(neg) - fp
    per_rel = defaultdict(lambda: [0, 0]); per_fam = defaultdict(lambda: [0, 0]); fp_cat = Counter(); n_cat = Counter()
    for r in pos:
        per_rel[r["category"]][0] += r["score"] >= t; per_rel[r["category"]][1] += 1
        per_fam[r["family"]][0] += r["score"] >= t; per_fam[r["family"]][1] += 1
    for r in neg:
        n_cat[r["category"]] += 1; fp_cat[r["category"]] += r["score"] >= t
    st = defaultdict(lambda: [0, 0])
    for r in stress:
        st[r["category"]][0] += r["score"] >= t; st[r["category"]][1] += 1
    return {
        "threshold": t, "tp": tp, "fn": fn, "fp": fp, "tn": tn,
        "precision": tp / (tp + fp) if tp + fp else None, "recall": tp / len(pos), "fpr": fp / len(neg),
        "recall_by_relation": {k: v[0] / v[1] for k, v in per_rel.items()},
        "recall_by_family": {k: v[0] / v[1] for k, v in sorted(per_fam.items())},
        "fp_by_negative_category": {k: f"{fp_cat[k]}/{n_cat[k]}" for k in n_cat},
        "stress_recall": {k: v[0] / v[1] for k, v in st.items()},
        "false_positives": sorted([(round(r["score"], 4), r["a"], r["b"], r["category"]) for r in neg if r["score"] >= t], reverse=True)[:25],
        "false_negatives": sorted([(round(r["score"], 4), r["b"], r["category"]) for r in pos if r["score"] < t])[:25],
    }


def candidate_recall(split: Split, ks=(1, 5, 10, 20, 50)):
    names = list(split.items)
    idx = {n: i for i, n in enumerate(names)}
    S = np.stack([split.items[n]["summary"] for n in names])
    res = defaultdict(lambda: np.zeros(len(ks)))
    cnt = Counter()
    for orig, var, rel, _ in split.main:
        sims = S @ S[idx[var]]
        sims[idx[var]] = -np.inf
        rank = int(np.sum(sims > sims[idx[orig]]))         # 0 = nearest
        res[rel] += np.array([rank < k for k in ks], dtype=float); cnt[rel] += 1
    tot = sum(res.values()) / sum(cnt.values())
    return {"pool_size": len(names), "k": list(ks), "recall_at_k": dict(zip(map(str, ks), tot.round(4).tolist())),
            "by_relation": {r: dict(zip(map(str, ks), (v / cnt[r]).round(4).tolist())) for r, v in res.items()}}


def run(per_family: int, cross_negatives: int, out_json: str):
    if not ag.ffmpeg_available():
        print("ERROR: ffmpeg not found; MP3/AAC re-encoding variants cannot be made. No result is reported.", file=sys.stderr)
        return 2
    env = environment({"script": "eval_near_duplicates.py", "per_family": per_family, "cross_negatives": cross_negatives,
                       "dev_seed": DEV_SEED, "test_seed": TEST_SEED})
    t_all = time.perf_counter()
    splits = {"dev": Split(DEV_SEED, per_family, cross_negatives), "test": Split(TEST_SEED, per_family, cross_negatives)}
    result = {"environment": env, "methods": {}, "splits": {}}
    for name, sp in splits.items():
        result["splits"][name] = {"originals": len(sp.originals), "main_positives": len(sp.main), "stress_positives": len(sp.stress),
                                  "negatives": len(sp.negatives), "negative_categories": dict(Counter(n[2] for n in sp.negatives)),
                                  "generation_and_fingerprinting_seconds": round(sp.build_seconds, 2)}
    for method, params in METHODS.items():
        mres = {"method_version": params.method, "params": params.__dict__.copy()}
        scored = {}
        for name, sp in splits.items():
            t = time.perf_counter()
            pos = [dict(r, category=r["category"]) for r in score_pairs(sp, sp.main, method)]
            stress = score_pairs(sp, sp.stress, method)
            neg = score_pairs(sp, sp.negatives, method)
            n_pairs = len(pos) + len(stress) + len(neg)
            scored[name] = (pos, neg, stress)
            fps = [sp.items[n]["fps"][method] for n in sp.items]
            mres[f"{name}_cost"] = {
                "items": len(fps), "pairs_compared": n_pairs, "compare_seconds": round(time.perf_counter() - t, 2),
                "compare_ms_per_pair": round(1000 * (time.perf_counter() - t) / n_pairs, 3),
                "extract_ms_per_audio_second": round(1000 * sp.extract_seconds[method] / sp.audio_seconds[method], 3),
                "fingerprinted_audio_seconds": round(sp.audio_seconds[method], 1),
                "packed_bytes_per_audio_second": round(sum(f.packed_bytes for f in fps) / sp.audio_seconds[method], 1),
                "sparse_bytes_per_audio_second_computed": round(sum(f.sparse_bytes for f in fps) / sp.audio_seconds[method], 1),
                "mask_density": round(float(sum(int(f.mask.sum()) for f in fps) / sum(f.mask.size for f in fps)), 4),
                "not_comparable_positive_pairs": sum(not r["comparable"] for r in pos),
            }
            mres[f"{name}_score_quantiles"] = {
                "positives_by_relation": {rel: np.quantile([r["score"] for r in pos if r["category"] == rel], [0.0, 0.05, 0.5]).round(4).tolist() for rel in ag.MAIN_RELATIONS},
                "negatives_by_category": {c: np.quantile([r["score"] for r in neg if r["category"] == c], [0.5, 0.99, 1.0]).round(4).tolist()
                                          for c in sorted({r["category"] for r in neg})},
            }
        dev_neg = np.array([r["score"] for r in scored["dev"][1]])
        ops = {}
        for label, fpr in (("dev_fpr_1pct", 0.01), ("dev_fpr_0.1pct", 0.001)):
            t = threshold_at_fpr(dev_neg, fpr)
            ops[label] = {"dev": at_threshold(*_unpack(scored["dev"]), t), "test": at_threshold(*_unpack(scored["test"]), t)}
        mres["operating_points"] = ops
        test_pos, test_neg, _ = scored["test"]
        mres["test_sweep"] = [{"threshold": t, "recall": round(float(np.mean([r["score"] >= t for r in test_pos])), 4),
                               "fp": int(sum(r["score"] >= t for r in test_neg)), "fpr": round(float(np.mean([r["score"] >= t for r in test_neg])), 5)}
                              for t in np.round(np.arange(0.60, 0.981, 0.02), 2).tolist()]
        result["methods"][method] = mres
    result["candidate_generation_summary_vector"] = {name: candidate_recall(sp) for name, sp in splits.items()}
    result["total_seconds"] = round(time.perf_counter() - t_all, 1)
    result["peak_rss_mib"] = round(peak_rss_mib(), 1)
    result["environment"]["load_average_at_end"] = os.getloadavg()
    os.makedirs(os.path.dirname(out_json), exist_ok=True)
    with open(out_json, "w", encoding="utf-8") as f:
        json.dump(result, f, indent=1, default=lambda o: o.tolist() if hasattr(o, "tolist") else str(o))
    print(summary_markdown(result))
    return 0


def _unpack(t):
    pos, neg, stress = t
    return pos, neg, stress


def summary_markdown(r: dict) -> str:
    L = []
    e = r["environment"]
    L.append(f"Machine: {e['machine']}; {e['cpu']}, {e['logical_cpus']} logical CPUs, {e['mem_total_mib']} MiB; "
             f"Python {e['python']}, NumPy {e['numpy']}, SciPy {e['scipy']}; BLAS threads {e['blas_threads_env']}; commit {e['git_commit']}.")
    for name, s in r["splits"].items():
        L.append(f"{name}: {s['originals']} originals, {s['main_positives']} main positives, {s['stress_positives']} stress positives, "
                 f"{s['negatives']} negatives {s['negative_categories']}")
    for m, res in r["methods"].items():
        L.append(f"\n### {res['method_version']}")
        c = res["test_cost"]
        L.append(f"cost (test split): extract {c['extract_ms_per_audio_second']} ms per audio second; compare {c['compare_ms_per_pair']} ms per pair; "
                 f"{c['packed_bytes_per_audio_second']} B per audio second packed ({c['sparse_bytes_per_audio_second_computed']} sparse, computed); "
                 f"mask density {c['mask_density']}; positives not comparable {c['not_comparable_positive_pairs']}")
        for op, v in res["operating_points"].items():
            t = v["test"]
            L.append(f"- {op}: threshold {t['threshold']:.4f} -> TEST recall {t['recall']:.4f}, precision {t['precision']}, FPR {t['fpr']:.5f} "
                     f"(TP {t['tp']}, FN {t['fn']}, FP {t['fp']}, TN {t['tn']})")
            L.append("  recall by relation: " + ", ".join(f"{k} {x:.3f}" for k, x in t["recall_by_relation"].items()))
            L.append("  FP by negative category: " + ", ".join(f"{k} {x}" for k, x in t["fp_by_negative_category"].items()))
            L.append("  stress recall: " + ", ".join(f"{k} {x:.3f}" for k, x in t["stress_recall"].items()))
    cg = r["candidate_generation_summary_vector"]["test"]
    L.append(f"\ncandidate generation (summary vector, test pool {cg['pool_size']}): recall@k {cg['recall_at_k']}")
    L.append(f"total {r['total_seconds']} s, peak RSS {r['peak_rss_mib']} MiB")
    return "\n".join(L)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--per-family", type=int, default=12)
    ap.add_argument("--cross-negatives", type=int, default=10000)
    ap.add_argument("--out", default=os.path.join(HERE, "results", "near_duplicates.json"))
    a = ap.parse_args(argv)
    return run(a.per_family, a.cross_negatives, a.out)


if __name__ == "__main__":
    sys.exit(main())
