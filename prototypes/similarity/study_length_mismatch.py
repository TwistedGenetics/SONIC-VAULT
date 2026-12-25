"""SV-BETA-010 (c): why a short sample and a much longer recording can score as very similar (Stream E).

    OPENBLAS_NUM_THREADS=1 python3 -I prototypes/similarity/study_length_mismatch.py --out FILE

DEVELOPMENT data only: seed 701 (fresh_sets.json, d52_near_duplicate_validation.class_set.development). Generated audio:
nothing here is real-world accuracy, and nothing here changes a score or a threshold in the application.

Short sounds: every one-shot of audio_gen's originals. Long recordings: 20 to 60 s sequences of newly generated sounds
(other parameters than any short sound). "one family" = many different sounds of one family at random times; "mixed" =
four families; "sustained" = overlapping pads or reeses without a gap. A pair is UNRELATED when no sound of the short
one's family is in the long one, and SAME CHARACTER when the long one is made only of that family.

What is measured, with the application's own methods (fp-summary/0.1-proto, pitch-invariant-summary/0.1-proto and
fingerprint/0.1-proto with its thresholds):
  1. the cosine of short-short, short-long and long-long pairs, unrelated or not: is the score high BECAUSE of length?
  2. each short sound's 20 closest matches in the pool, as the Similar tab lists them: how many are long recordings,
     against their share of the pool; and how high the best unrelated one scores
  3. one short sound against the same recording cut to 1, 2, 5, 10, 20 and 40 s: does the score fall as length grows?
  4. near duplicates: fingerprint scores of short-long pairs, with and without 0.2's frozen duration gate
  5. candidate corrections, PROTOTYPES for the proposal only: listing much longer or shorter sounds apart (by length
     ratio), and multiplying the score by ratio^p; what each does to the long entries and to same-family matches
"""
from __future__ import annotations

import argparse
import json
import os
import sys
import time

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import audio_gen as ag            # noqa: E402
import fingerprint as fpm         # noqa: E402
import pitch_invariant as pi      # noqa: E402
from machine import environment   # noqa: E402

SEED, PER_FAMILY, TOP = 701, 12, 20
MEDIUM, HIGH = 0.8747609942638624, 0.9726329876212781
GATE02 = (0.70, 0.15)
CUTS = (1, 2, 5, 10, 20, 40)
RATIO_LIMITS = (0.5, 0.25, 0.1)
POWERS = (0.05, 0.1, 0.2)
SHORT_FAMILIES = tuple(f for f in ag.FAMILIES if f != "loop")


def mono(x):
    x = np.asarray(x, dtype=np.float64)
    return x.mean(axis=1) if x.ndim == 2 else x


def recording(rng, families, seconds, sustained):
    n = int(seconds * ag.SR)
    out = np.zeros(n)
    t = 0.0
    while t < seconds - 0.2:
        fam = families[int(rng.integers(len(families)))]
        ps, ns = (int(v) for v in rng.integers(1, 2**31, 2))
        s = mono(ag.make_sound(fam, ps, ns).x)
        i = int(t * ag.SR)
        m = min(len(s), n - i)
        out[i:i + m] += s[:m] * rng.uniform(0.5, 1.0)
        t += (len(s) / ag.SR) * 0.5 if sustained else rng.uniform(0.15, 0.6)
    return (out / max(1e-9, np.abs(out).max()) * 0.9).astype(np.float32)


def q(v):
    v = np.asarray(v, dtype=float)
    if v.size == 0:
        return {"n": 0}
    return {"n": int(v.size), **{f"p{int(p * 100):02d}": round(float(np.quantile(v, p)), 4) for p in (0.05, 0.5, 0.95, 0.99)},
            "max": round(float(v.max()), 4), "at_0.90": round(float(np.mean(v >= 0.90)), 4), "at_0.95": round(float(np.mean(v >= 0.95)), 4)}


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--out", required=True)
    a = ap.parse_args(argv)
    t0 = time.perf_counter()
    rng = np.random.default_rng([SEED, 10])
    items = []                    # name, families, kind, duration, samples
    for s in ag.make_originals(SEED, PER_FAMILY):
        if s.family in SHORT_FAMILIES:
            items.append((s.name, {s.family}, "short", float(s.duration_s), s.x, s.sr))
    for fam in SHORT_FAMILIES:
        for k in range(3):
            d = float(rng.uniform(20, 60))
            items.append((f"long-one-{fam}-{k}", {fam}, "one family", d, recording(rng, [fam], d, False), ag.SR))
    for k in range(24):
        fams = [SHORT_FAMILIES[int(i)] for i in rng.choice(len(SHORT_FAMILIES), 4, replace=False)]
        d = float(rng.uniform(20, 60))
        items.append((f"long-mixed-{k}", set(fams), "mixed", d, recording(rng, fams, d, False), ag.SR))
    for fam in ("pad", "reese"):
        for k in range(4):
            d = float(rng.uniform(20, 60))
            items.append((f"long-sustained-{fam}-{k}", {fam}, "sustained", d, recording(rng, [fam], d, True), ag.SR))

    n = len(items)
    dur = np.array([i[3] for i in items])
    short = np.array([i[2] == "short" for i in items])
    S = {"spectral": np.stack([fpm.summary_vector(i[4], i[5]) for i in items]),
         "pitch_independent": np.stack([pi.summary_from_audio(i[4], i[5]) for i in items])}
    related = np.array([[bool(x[1] & y[1]) for y in items] for x in items])
    ratio = np.minimum.outer(dur, dur) / np.maximum.outer(dur, dur)
    out = {"seed": SEED, "data": "development, generated", "items": {"short": int(short.sum()), "long": int((~short).sum()),
           "short_seconds": [round(float(dur[short].min()), 2), round(float(np.median(dur[short])), 2), round(float(dur[short].max()), 2)],
           "long_seconds": [round(float(dur[~short].min()), 1), round(float(np.median(dur[~short])), 1), round(float(dur[~short].max()), 1)]},
           "environment": environment(), "methods": {}}

    iu = np.triu_indices(n, 1)
    kinds = {"short-short": short[iu[0]] & short[iu[1]], "short-long": short[iu[0]] ^ short[iu[1]], "long-long": ~short[iu[0]] & ~short[iu[1]]}
    for name, V in S.items():
        C = V @ V.T
        np.fill_diagonal(C, -2)
        res = {"pairs": {}, "top20": {}, "corrections": []}
        for k, m in kinds.items():
            c, r = C[iu][m], related[iu][m]
            res["pairs"][k] = {"unrelated": q(c[~r]), "sharing a family": q(c[r])}

        def top_stats(score, allowed=None):
            longs = unrel_long = same = 0
            best_unrel_long, slots = [], 0
            for i in np.flatnonzero(short):
                s = score[i].copy()
                if allowed is not None:
                    s[~allowed[i]] = -2
                s[i] = -2
                order = np.argsort(-s, kind="stable")[:TOP]
                order = order[s[order] > -2]
                slots += len(order)
                longs += int((~short[order]).sum())
                unrel_long += int((~short[order] & ~related[i, order]).sum())
                same += int((short[order] & related[i, order]).sum())
                ul = np.flatnonzero(~short & ~related[i] & (s > -2))
                if ul.size:
                    best_unrel_long.append(float(s[ul].max()))
            return {"slots": slots, "long_share": round(longs / slots, 4), "unrelated_long_share": round(unrel_long / slots, 4),
                    "same_family_short_recall": round(same / (int(short.sum()) * (PER_FAMILY - 1)), 4),
                    "best_unrelated_long": q(best_unrel_long)}

        base = top_stats(C)
        base["long_share_of_pool"] = round(float((~short).mean()), 4)
        res["top20"] = base
        for lim in RATIO_LIMITS:
            res["corrections"].append({"rule": f"list apart when shorter/longer < {lim}", **top_stats(C, ratio >= lim)})
        for p in POWERS:
            res["corrections"].append({"rule": f"score * ratio^{p}", **top_stats(C * ratio ** p)})
        out["methods"][name] = res

    # 3. the same recording, cut
    cut = {c: [] for c in CUTS}
    cut_unrel = {c: [] for c in CUTS}
    Vs = S["spectral"][short]
    shorts = [i for i in items if i[2] == "short"]
    for it in [i for i in items if i[2] != "short"]:
        for c in CUTS:
            if it[3] < c:
                continue
            v = fpm.summary_vector(it[4][:int(c * it[5])], it[5])
            for s, w in zip(shorts, Vs):
                (cut if s[1] & it[1] else cut_unrel)[c].append(float(v @ w))
    out["same_recording_cut"] = {f"{c} s": {"unrelated": q(cut_unrel[c]), "sharing a family": q(cut[c])} for c in CUTS}

    # 4. near duplicates
    fps = [fpm.fingerprint(i[4], i[5], fpm.DEFAULT) for i in items]
    rows = []
    for i in np.flatnonzero(short):
        for j in np.flatnonzero(~short):
            m = fpm.compare(fps[i], fps[j])
            ok = abs(dur[i] - dur[j]) <= max(GATE02[1], (1 - GATE02[0]) * max(dur[i], dur[j]))
            rows.append((m.score, m.comparable, ok))
    sc = np.array([r[0] for r in rows]); cmpb = np.array([r[1] for r in rows]); g = np.array([r[2] for r in rows])
    out["near_duplicates_short_long"] = {"pairs": len(rows), "comparable": int(cmpb.sum()), "at_medium": int((sc >= MEDIUM).sum()),
                                         "at_high": int((sc >= HIGH).sum()), "at_medium_with_0.2_gate": int(((sc >= MEDIUM) & g).sum())}
    out["seconds"] = round(time.perf_counter() - t0, 1)
    with open(a.out, "w", encoding="utf-8") as f:
        json.dump(out, f, indent=1)
        f.write("\n")
    print(json.dumps(out, indent=1))
    return 0


if __name__ == "__main__":
    sys.exit(main())
