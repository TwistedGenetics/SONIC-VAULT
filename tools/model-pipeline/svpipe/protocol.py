"""The D-13 evaluation protocol (doc 07 section 4; decisions D-13 and D-14), to be run on the reference Mac with the
owner's reference set. Nothing here makes a claim by itself: it produces the report that any claim must cite.

For one embedding adapter and one label key (default 'category'):
  1. Grouped split of the reference set (refset.grouped_split): train / validation / test, whole pack or
     synthesis-family groups (merged through near-duplicates) in one split.
  2. Embeddings of every item, timed (latency p50/p95, items per hour, model load time, peak resident memory).
  3. Conditions:
       audio_only         a linear probe (multinomial logistic regression) on the embeddings: filename evidence
                          removed (the probe never sees names)
       filename_only      the name parser's evidence alone; items without evidence get a uniform distribution
                          (coverage and accuracy on covered items are reported too)
       combined           audio probe and filename evidence fused log-linearly, the filename weight fitted on
                          the validation split
       randomised_labels  the probe trained on permuted training labels: must fall to chance, or something leaks
     Probabilities are temperature-scaled on the validation split; the test split is scored.
  4. Metrics per condition: top-1, top-3, macro F1, per-class precision/recall/F1, confusion, ECE with
     reliability bins, Brier score, risk-coverage (abstention). Similarity recall@10 on owner-judged pairs
     when given.
Items appear in the report by opaque id only; paths and file names never do.
"""
from __future__ import annotations

import json
import math
import os
import platform
import resource
import subprocess
import sys
import time
import wave

import numpy as np

from . import metrics as MX
from . import refset as RS

CONDITIONS = ("audio_only", "filename_only", "combined", "randomised_labels")
# Evidence kinds are kept apart in every report (independent review 01): measured audio evidence (an AI
# prediction here: embedding + probe), filename assertions, and their fusion are never mixed silently.
EVIDENCE_KIND = {"audio_only": "ai_prediction (audio embedding + probe; no filename evidence)",
                 "filename_only": "filename_assertion (name parser evidence only)",
                 "combined": "fused (ai_prediction + filename_assertion, weight fitted on validation)",
                 "randomised_labels": "control (probe trained on permuted labels)"}


def load_wav(path: str):
    """Mono float32 PCM and sample rate from an integer PCM WAV (16, 24 or 32 bit), opened read-only."""
    with wave.open(path, "rb") as w:
        ch, width, sr, n = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
        raw = w.readframes(n)
    if width == 2:
        x = np.frombuffer(raw, dtype="<i2").astype(np.float32) / 32768.0
    elif width == 3:
        b = np.frombuffer(raw, dtype=np.uint8).reshape(-1, 3)
        v = (b[:, 0].astype(np.int32) | (b[:, 1].astype(np.int32) << 8) | (b[:, 2].astype(np.int32) << 16))
        v = np.where(v >= 1 << 23, v - (1 << 24), v)
        x = v.astype(np.float32) / float(1 << 23)
    elif width == 4:
        x = np.frombuffer(raw, dtype="<i4").astype(np.float32) / float(1 << 31)
    else:
        raise ValueError(f"unsupported sample width {width}")
    return x.reshape(-1, ch).mean(axis=1), sr


def _peak_rss_bytes() -> int:
    r = resource.getrusage(resource.RUSAGE_SELF).ru_maxrss
    return int(r) if sys.platform == "darwin" else int(r) * 1024   # bytes on macOS, KiB on Linux


def environment() -> dict:
    import numpy
    import scipy
    import sklearn
    env = {"python": sys.version.split()[0], "numpy": numpy.__version__, "scipy": scipy.__version__,
           "scikit-learn": sklearn.__version__, "platform": platform.platform(), "machine": platform.machine()}
    if sys.platform == "darwin":   # local command, no network
        try:
            env["cpu"] = subprocess.run(["sysctl", "-n", "machdep.cpu.brand_string"], capture_output=True, text=True, timeout=5).stdout.strip()
        except Exception:
            env["cpu"] = "unknown"
    return env


def _softmax(z):
    z = z - z.max(axis=1, keepdims=True)
    e = np.exp(z)
    return e / e.sum(axis=1, keepdims=True)


def _fit_temperature(logits, y) -> float:
    from scipy.optimize import minimize_scalar
    y = np.asarray(y)

    def nll(lt):
        p = _softmax(logits / math.exp(lt))
        return -float(np.mean(np.log(p[np.arange(len(y)), y] + 1e-12)))
    return math.exp(minimize_scalar(nll, bounds=(-3, 3), method="bounded").x)


def _probe(Xtr, ytr, k):
    from sklearn.linear_model import LogisticRegression
    from sklearn.preprocessing import StandardScaler
    sc = StandardScaler().fit(Xtr)
    m = LogisticRegression(max_iter=3000).fit(sc.transform(Xtr), ytr)

    def logits(X):
        # Classes absent from the training split get -1e9 (probability ~0).
        z = np.full((len(X), k), -1e9)
        d = m.decision_function(sc.transform(X))
        z[:, m.classes_] = d if d.ndim == 2 else np.column_stack([np.zeros(len(d)), d])   # binary: logit of classes_[1]
        return z
    return logits


def _filename_logits(evidence, classes, strength: float = 4.0):
    z = np.zeros((len(evidence), len(classes)))
    for i, e in enumerate(evidence):
        if e in classes:
            z[i, classes.index(e)] = strength
    return z


def _score(probs, y, k) -> dict:
    conf = MX.confusion(y, probs.argmax(axis=1), k)
    e, bins = MX.ece(probs, y)
    return {"top1": float((probs.argmax(axis=1) == np.asarray(y)).mean()), "top3": MX.top_k_accuracy(probs, y, min(3, k)),
            "macro_f1": MX.macro_f1(conf), "per_class": MX.per_class(conf), "confusion": conf.tolist(),
            "ece": e, "reliability_bins": bins, "brier": MX.brier(probs, y), "risk_coverage": MX.risk_coverage(probs, y)}


def run(rs: RS.RefSet, audio_root: str, adapter, label_key: str = "category", seed: int = 0,
        similar_pairs: list | None = None) -> dict:
    split = RS.grouped_split(rs, seed=seed)
    labels = rs.labels(label_key)
    classes = sorted({l for l in labels if l is not None})
    if len(classes) < 2:
        raise ValueError("at least two classes are needed")
    keep = [i for i, l in enumerate(labels) if l is not None]
    y_all = np.array([classes.index(labels[i]) if labels[i] is not None else -1 for i in range(len(labels))])

    X, lat = [], []
    for it in rs.items:
        pcm, sr = load_wav(os.path.join(audio_root, it.path))
        t0 = time.perf_counter()
        X.append(adapter.embed(pcm, sr))
        lat.append(time.perf_counter() - t0)
    X = np.vstack(X)
    idx = {s: [i for i in keep if split[i] == s] for s in ("train", "val", "test")}
    if not all(idx.values()):
        raise ValueError("every split needs items; the reference set is too small for this grouping")
    k = len(classes)
    tr, va, te = idx["train"], idx["val"], idx["test"]
    evidence = [it.filename_evidence for it in rs.items]

    probe = _probe(X[tr], y_all[tr], k)
    za_va, za_te = probe(X[va]), probe(X[te])
    t_audio = _fit_temperature(za_va, y_all[va])
    zf_va, zf_te = _filename_logits([evidence[i] for i in va], classes), _filename_logits([evidence[i] for i in te], classes)
    best_w, best_nll = 0.0, math.inf
    for w in np.linspace(0, 2, 21):
        p = _softmax(za_va / t_audio + w * zf_va)
        nll = -float(np.mean(np.log(p[np.arange(len(va)), y_all[va]] + 1e-12)))
        if nll < best_nll:
            best_w, best_nll = float(w), nll
    rng = np.random.default_rng(seed + 1)
    rprobe = _probe(X[tr], rng.permutation(y_all[tr]), k)
    zr_va, zr_te = rprobe(X[va]), rprobe(X[te])
    t_rand = _fit_temperature(zr_va, y_all[va])

    conditions = {
        "audio_only": _score(_softmax(za_te / t_audio), y_all[te], k),
        "filename_only": _score(_softmax(zf_te), y_all[te], k),
        "combined": _score(_softmax(za_te / t_audio + best_w * zf_te), y_all[te], k),
        "randomised_labels": _score(_softmax(zr_te / t_rand), y_all[te], k),
    }
    for name in conditions:
        conditions[name]["evidence_kind"] = EVIDENCE_KIND[name]
    conditions["audio_only"]["temperature"] = t_audio
    conditions["combined"]["filename_weight"] = best_w
    conditions["randomised_labels"]["chance_level"] = 1.0 / k
    covered = [j for j, i in enumerate(te) if evidence[i] in classes]
    conditions["filename_only"]["coverage"] = len(covered) / len(te)
    conditions["filename_only"]["accuracy_on_covered"] = (
        float(np.mean([zf_te[j].argmax() == y_all[te[j]] for j in covered])) if covered else None)
    total = sum(lat)
    report = {
        "protocol": "D-13/1", "environment": environment(), "model": adapter.model_id(), "runtime": adapter.runtime,
        "refset": {"sha256": rs.file_sha256, "items": len(rs.items), "label_key": label_key, "classes": classes,
                   "split_counts": {s: len(v) for s, v in idx.items()}, "seed": seed},
        "test_item_ids": [rs.items[i].id for i in te],
        "conditions": conditions,
        "similarity_recall_at_10": MX.recall_at_k(X, similar_pairs or [], 10),
        "costs": {"model_load_seconds": adapter.load_seconds, "model_bytes": adapter.model_bytes,
                  "latency_seconds": MX.percentiles(lat), "items_per_hour": 3600.0 * len(lat) / total if total else None,
                  "peak_rss_bytes": _peak_rss_bytes()},
        "limitations": ["Costs are measured on the machine named in 'environment' only.",
                        "The reference set's labels are the owner's; results hold for this set and split only."],
    }
    return report


def write(report: dict, out_dir: str) -> None:
    os.makedirs(out_dir, exist_ok=True)
    with open(os.path.join(out_dir, "d13-report.json"), "w") as f:
        json.dump(report, f, indent=1, sort_keys=True)
    lines = [f"# D-13 evaluation: {report['model']['name']} {report['model']['version']}", "",
             f"- Weights SHA-256: `{report['model']['weights_sha256']}`; runtime {report['runtime']}",
             f"- Reference set: `{report['refset']['sha256']}`, {report['refset']['items']} items, splits {report['refset']['split_counts']}",
             f"- Environment: {report['environment']}", "",
             "Evidence kinds are reported separately: an AI prediction is not a filename assertion, and neither is a measurement.", "",
             "| Condition | Evidence | top-1 | top-3 | macro F1 | ECE | Brier |", "|---|---|---|---|---|---|---|"]
    for name, c in report["conditions"].items():
        lines.append(f"| {name} | {c['evidence_kind']} | {c['top1']:.3f} | {c['top3']:.3f} | {c['macro_f1']:.3f} | {c['ece']:.3f} | {c['brier']:.3f} |")
    lines += ["", f"Costs: {report['costs']}", "", "Limitations:"] + [f"- {x}" for x in report["limitations"]] + [""]
    with open(os.path.join(out_dir, "d13-report.md"), "w") as f:
        f.write("\n".join(lines))
