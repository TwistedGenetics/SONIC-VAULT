"""Candidate generation for pitch variants on generated audio (Stream E prototype, A-11 and B-13).

    OPENBLAS_NUM_THREADS=1 python3 prototypes/similarity/eval_pitch_candidates.py [--per-family 8]

Protocol, fixed before any evaluation run (this file's first commit):
* Seeds. Two evaluation splits, seeds 501 and 502, never used for development. Both are reported and
  nothing is chosen on them. The vector's parameters (pitch_invariant.py) were chosen on the design
  seeds 498 and 499 only; earlier seeds (98, 99, 201, 202, 301, 302, 398, 399) are not used.
* Pool per split, all generated: `per-family` originals of each of the 12 families; each repitched by
  -12, -2, -1, +1, +2, +12 semitones with and without time change (as in eval_pitch_variants.py);
  each original's gain, trim and sample-rate copies; and, for the 7 families whose pitch is a MIDI
  note, two "other notes": the same patch rendered separately at offsets drawn from
  +/-2, 3, 4, 5, 7 semitones (one note of a multisampled instrument; limitation L6).
* Candidate sources, k nearest by cosine over the whole pool (exact, no index):
  - `fp-summary/0.1-proto` (the current 66-d summary vector);
  - `pitch-invariant-summary/0.1-proto` (the proposed 160-d vector);
  - "hybrid": the top 5 of each, merged without duplicates and filled to 10 alternately.
* Queries 1 (the main measure): every pitch variant. Its original is the target. Strict recall@k is
  whether the original is among the k nearest (k = 1, 5, 10, 20, 50), overall and by mode and shift.
  Related recall@10 (added in the ninth increment, after the runs in results/pitch_candidates.json):
  whether the original or one of its unshifted copies is among the 10.
* False candidates: the top 10 of each query, by what they are:
  - "related": the original's other pitch variants and its copies (not false);
  - "same_patch_other_note": an other-note render of the query's own patch (L6);
  - "same_family": anything from another original of the same family;
  - "other_family": anything from another family.
* End to end at k = 10: every (query, candidate) pair is verified with `pitch-variant/0.1-proto` at its
  DEV 1 % threshold, 0.9043 (results/pitch_variants.json). Reported: recall (the original is a
  candidate and is accepted), and accepted false candidates per 1,000 queries, by category.
* Queries 2 (L6): every other-note render, with its original as the target: candidate recall@10, and
  how the pitch-variant check classifies the (render, original) pair: accepted or not, and its likely
  mode. These are not pitch variants; how often they look like one is the measure.

Everything is generated (no recordings, nothing from any library); nothing is written but the result
file. Nothing here groups items. Missing data is ERROR: an empty query or category set stops the run.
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
import pitch_invariant as pi        # noqa: E402
import pitch_variants as pv         # noqa: E402
from machine import environment, peak_rss_mib   # noqa: E402

EVAL_SEEDS = (501, 502)
DESIGN_SEEDS = (498, 499)
PV_THRESHOLD = 0.9043062200956938          # pitch-variant/0.1-proto, DEV 1 % point (RESULTS.md section 4)
OTHER_NOTE_OFFSETS = (-7, -5, -4, -3, -2, 2, 3, 4, 5, 7)
UNSHIFTED_RELATIONS = ("gain", "trim", "resample")
KS = (1, 5, 10, 20, 50)
SOURCES = ("fp-summary", "pitch-invariant", "hybrid")


class Pool:
    def __init__(self, seed: int, per_family: int):
        rng = np.random.default_rng([seed, 1])
        t0 = time.perf_counter()
        self.names: list[str] = []
        self.meta: dict[str, dict] = {}          # name -> {origin, category, family, true_st, mode}
        self.items: dict[str, pv.Item] = {}
        summ, inv = [], []
        self.queries, self.note_queries = [], []
        for o in ag.make_originals(seed, per_family):
            self._add(o, o.name, "original", summ, inv)
            for st in ag.PITCH_SHIFTS:
                for mode in ag.PITCH_MODES:
                    v = ag.make_pitch_variant(o, st, mode, rng)
                    self._add(v, o.name, "pitch_variant", summ, inv, true_st=st, mode=mode)
                    self.queries.append(v.name)
            for rel in UNSHIFTED_RELATIONS:
                self._add(ag.make_variant(o, rel, rng), o.name, "copy", summ, inv)
            if o.family in ag.PITCHED_FAMILIES:
                for off in rng.choice(OTHER_NOTE_OFFSETS, 2, replace=False):
                    n = ag.other_note(o, int(off), seed)
                    self._add(n, o.name, "other_note", summ, inv, true_st=int(off))
                    self.note_queries.append(n.name)
        self.index = {n: i for i, n in enumerate(self.names)}
        self.vectors = {"fp-summary": np.stack(summ), "pitch-invariant": np.stack(inv)}
        self.build_seconds = time.perf_counter() - t0

    def _add(self, s: ag.Sound, origin: str, category: str, summ: list, inv: list, true_st=None, mode=None):
        it = pv.prepare(s.x, s.sr)
        self.items[s.name] = it
        self.names.append(s.name)
        self.meta[s.name] = {"origin": origin, "category": category, "family": s.family, "true_st": true_st, "mode": mode}
        summ.append(fpm.summary_vector(s.x, s.sr))
        inv.append(pi.summary(it.y))

    def ranked(self, source: str, q: str) -> np.ndarray:
        X = self.vectors[source]
        s = X @ X[self.index[q]]
        s[self.index[q]] = -np.inf
        return np.argsort(-s, kind="stable")

    def top(self, source: str, q: str, k: int = 10) -> list[int]:
        if source != "hybrid":
            return self.ranked(source, q)[:k].tolist()
        a, b = self.ranked("fp-summary", q)[:k].tolist(), self.ranked("pitch-invariant", q)[:k].tolist()
        out: list[int] = []
        for x in a[:k // 2] + b[:k // 2]:
            if x not in out:
                out.append(x)
        for x, y in zip(a[k // 2:], b[k // 2:]):
            for z in (x, y):
                if len(out) < k and z not in out:
                    out.append(z)
        return out[:k]

    def found(self, source: str, q: str, target: str, k: int) -> bool:
        """Whether target is among q's k candidates (for the hybrid: the top k // 2 of each source,
        merged and filled to k)."""
        t = self.index[target]
        if source == "hybrid":
            return t in self.top("hybrid", q, k)
        return int(np.nonzero(self.ranked(source, q) == t)[0][0]) < k

    def related(self, q: str) -> list[str]:
        """The query's original and the original's unshifted copies (gain, trim, sample rate)."""
        o = self.meta[q]["origin"]
        return [o] + [n for n in self.names if self.meta[n]["origin"] == o and self.meta[n]["category"] == "copy"]

    def category(self, q: str, c: str) -> str:
        mq, mc = self.meta[q], self.meta[c]
        if mc["origin"] == mq["origin"]:
            return "same_patch_other_note" if mc["category"] == "other_note" or mq["category"] == "other_note" else "related"
        return "same_family" if mc["family"] == mq["family"] else "other_family"


class Verifier:
    def __init__(self, pool: Pool):
        self.pool, self.cache, self.seconds = pool, {}, 0.0

    def __call__(self, q: str, c: str) -> pv.PitchMatch:
        key = (q, c)
        if key not in self.cache:
            t = time.perf_counter()
            self.cache[key] = pv.verify(self.pool.items[q], self.pool.items[c])
            self.seconds += time.perf_counter() - t
        return self.cache[key]


def evaluate(pool: Pool) -> dict:
    out: dict = {"pool": len(pool.names), "queries": len(pool.queries), "note_queries": len(pool.note_queries),
                 "pool_categories": dict(Counter(m["category"] for m in pool.meta.values()))}
    if not pool.queries or not pool.note_queries:
        raise RuntimeError("no queries")
    verify = Verifier(pool)
    for source in SOURCES:
        rec = defaultdict(lambda: np.zeros(len(KS)))
        cnt = Counter()
        seen, accepted = Counter(), Counter()
        rel_hits = 0
        e2e = 0
        for q in pool.queries:
            m = pool.meta[q]
            key = f"{m['mode']} {abs(m['true_st'])}"
            rec[key] += np.array([pool.found(source, q, m["origin"], k) for k in KS], dtype=float)
            rel_hits += any(pool.found(source, q, t, 10) for t in pool.related(q))
            cnt[key] += 1
            for c in pool.top(source, q, 10):
                name = pool.names[c]
                cat = pool.category(q, name)
                acc = verify(q, name).effective >= PV_THRESHOLD
                if name == m["origin"]:
                    e2e += acc
                    continue
                seen[cat] += 1
                accepted[cat] += acc
        nq = len(pool.queries)
        tot = sum(rec.values()) / nq
        notes = {"recall_at_10": 0, "accepted_as_pitch_variant": 0, "mode": Counter()}
        for q in pool.note_queries:
            o = pool.meta[q]["origin"]
            notes["recall_at_10"] += pool.found(source, q, o, 10)
            mt = verify(q, o)
            if mt.effective >= PV_THRESHOLD:
                notes["accepted_as_pitch_variant"] += 1
                notes["mode"][mt.mode] += 1
        nn = len(pool.note_queries)
        out[source] = {
            "recall_at_k": dict(zip(map(str, KS), tot.round(4).tolist())),
            # Related: the original or one of its unshifted copies among the 10 (RESULTS.md section 4.3, R); unlike the
            # strict figure it does not depend on which of these near-identical items wins the tenth place.
            "related_recall_at_10": round(rel_hits / nq, 4),
            "recall_at_k_by_mode_and_shift": {k: dict(zip(map(str, KS), (v / cnt[k]).round(4).tolist())) for k, v in sorted(rec.items())},
            # Candidates other than the original, by category; "related" ones (the original's other pitch
            # variants and copies) are true relations, every other category is a false candidate.
            "top10_per_query_by_category": {k: round(v / nq, 3) for k, v in sorted(seen.items())},
            "end_to_end_recall_at_10": round(e2e / nq, 4),
            "accepted_by_verification_per_1000_queries_by_category": {k: round(1000 * v / nq, 1) for k, v in sorted(accepted.items())},
            "other_note_queries": {"recall_at_10": round(notes["recall_at_10"] / nn, 4),
                                   "accepted_as_pitch_variant": f"{notes['accepted_as_pitch_variant']}/{nn}",
                                   "likely_mode_when_accepted": dict(notes["mode"])},
        }
    out["verified_pairs"] = len(verify.cache)
    out["verify_ms_per_pair"] = round(1000 * verify.seconds / max(1, len(verify.cache)), 1)
    out["build_seconds"] = round(pool.build_seconds, 1)
    return out


def run(per_family: int, out_json: str, seeds=EVAL_SEEDS) -> int:
    env = environment({"script": "eval_pitch_candidates.py", "per_family": per_family, "seeds": list(seeds),
                       "candidate_method": pi.METHOD, "verifier": pv.METHOD, "verifier_threshold": PV_THRESHOLD})
    t0 = time.perf_counter()
    result = {"environment": env, "splits": {}}
    for seed in seeds:
        try:
            pool = Pool(seed, per_family)
            result["splits"][str(seed)] = evaluate(pool)
        except RuntimeError as e:
            print(f"ERROR: {e} in split {seed}; no result is reported", file=sys.stderr)
            return 2
        del pool
    result["total_seconds"] = round(time.perf_counter() - t0, 1)
    result["peak_rss_mib"] = round(peak_rss_mib(), 1)
    result["environment"]["load_average_at_end"] = os.getloadavg()
    os.makedirs(os.path.dirname(out_json), exist_ok=True)
    with open(out_json, "w", encoding="utf-8") as f:
        json.dump(result, f, indent=1, default=lambda o: o.tolist() if hasattr(o, "tolist") else str(o))
    print(summary_markdown(result))
    return 0


def summary_markdown(r: dict) -> str:
    e = r["environment"]
    L = [f"Machine: {e['machine']}; {e['cpu']}, {e['logical_cpus']} logical CPUs; commit {e['git_commit']}."]
    for seed, s in r["splits"].items():
        L.append(f"\nsplit {seed}: pool {s['pool']} {s['pool_categories']}; {s['queries']} queries; {s['note_queries']} other-note queries; "
                 f"{s['verified_pairs']} pairs verified, {s['verify_ms_per_pair']} ms each")
        for src in SOURCES:
            x = s[src]
            L.append(f"- {src}: recall@10 {x['recall_at_k']['10']}; by mode and shift "
                     + ", ".join(f"{k} {v['10']}" for k, v in x["recall_at_k_by_mode_and_shift"].items()))
            L.append(f"  top 10 per query {x['top10_per_query_by_category']}; end-to-end recall {x['end_to_end_recall_at_10']}; "
                     f"accepted per 1000 queries {x['accepted_by_verification_per_1000_queries_by_category']}")
            L.append(f"  other notes: {x['other_note_queries']}")
    L.append(f"total {r['total_seconds']} s, peak RSS {r['peak_rss_mib']} MiB")
    return "\n".join(L)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--per-family", type=int, default=8)
    ap.add_argument("--out", default=os.path.join(HERE, "results", "pitch_candidates.json"))
    ap.add_argument("--design-seeds", action="store_true", help="use the design seeds 498 and 499 (smoke tests only)")
    a = ap.parse_args(argv)
    return run(a.per_family, a.out, DESIGN_SEEDS if a.design_seeds else EVAL_SEEDS)


if __name__ == "__main__":
    sys.exit(main())
