"""Evaluation metrics for the D-13 protocol (doc 07 section 4). NumPy only; every function is checked against
analytic cases in test_metrics.py."""
from __future__ import annotations

import numpy as np


def confusion(y_true, y_pred, n_classes: int) -> np.ndarray:
    c = np.zeros((n_classes, n_classes), dtype=int)
    for t, p in zip(y_true, y_pred):
        c[int(t), int(p)] += 1
    return c


def per_class(conf: np.ndarray) -> list:
    """[(precision, recall, f1, support), ...]; 0 where undefined (no predictions or no support)."""
    out = []
    for k in range(conf.shape[0]):
        tp = conf[k, k]
        pred = conf[:, k].sum()
        sup = conf[k, :].sum()
        p = tp / pred if pred else 0.0
        r = tp / sup if sup else 0.0
        f = 2 * p * r / (p + r) if p + r else 0.0
        out.append((float(p), float(r), float(f), int(sup)))
    return out


def macro_f1(conf: np.ndarray) -> float:
    pcs = [f for _, _, f, s in per_class(conf) if s > 0]
    return float(np.mean(pcs)) if pcs else 0.0


def top_k_accuracy(probs: np.ndarray, y_true, k: int) -> float:
    top = np.argsort(-probs, axis=1, kind="stable")[:, :k]
    return float(np.mean([int(t) in row for t, row in zip(y_true, top)]))


def ece(probs: np.ndarray, y_true, bins: int = 15):
    """Expected calibration error of the top-1 probability with equal-width bins; returns (ece, bins) where bins
    are (low, high, count, accuracy, mean confidence) for the reliability diagram (counts reported, since the
    estimator is biased with few items)."""
    y = np.asarray(y_true)
    conf = probs.max(axis=1)
    pred = probs.argmax(axis=1)
    edges = np.linspace(0, 1, bins + 1)
    total, rows = 0.0, []
    for lo, hi in zip(edges[:-1], edges[1:]):
        m = (conf > lo) & (conf <= hi) if lo > 0 else (conf >= lo) & (conf <= hi)
        n = int(m.sum())
        if n:
            acc, mc = float((pred[m] == y[m]).mean()), float(conf[m].mean())
            total += n / len(y) * abs(acc - mc)
            rows.append((float(lo), float(hi), n, acc, mc))
    return float(total), rows


def brier(probs: np.ndarray, y_true) -> float:
    y = np.zeros_like(probs)
    y[np.arange(len(probs)), np.asarray(y_true, dtype=int)] = 1.0
    return float(np.mean(np.sum((probs - y) ** 2, axis=1)))


def risk_coverage(probs: np.ndarray, y_true, thresholds=(0.5, 0.6, 0.7, 0.8, 0.9, 0.95)) -> list:
    """(threshold, coverage, accuracy of the answered items) for abstention at each confidence threshold."""
    y = np.asarray(y_true)
    conf, pred = probs.max(axis=1), probs.argmax(axis=1)
    out = []
    for t in thresholds:
        m = conf >= t
        out.append((float(t), float(m.mean()), float((pred[m] == y[m]).mean()) if m.any() else None))
    return out


def recall_at_k(embeddings: np.ndarray, pairs: list, k: int = 10) -> float | None:
    """Similarity relevance: for each owner-judged pair (i, j), whether j is among i's k nearest neighbours by
    cosine (excluding i). None when there are no pairs."""
    if not pairs:
        return None
    e = embeddings / np.maximum(np.linalg.norm(embeddings, axis=1, keepdims=True), 1e-12)
    sims = e @ e.T
    np.fill_diagonal(sims, -np.inf)
    hits = 0
    for i, j in pairs:
        nn = np.argsort(-sims[i], kind="stable")[:k]
        hits += int(j in nn)
    return hits / len(pairs)


def percentiles(values, qs=(50, 95)) -> dict:
    v = np.asarray(values, dtype=float)
    return {f"p{q}": float(np.percentile(v, q)) for q in qs} if len(v) else {}
