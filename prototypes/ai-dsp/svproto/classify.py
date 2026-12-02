"""Baseline sample-type classifier from DSP features, method version classifier/0.1.0-proto (Stream D).

PROTOTYPE ON GENERATED CLASSES. Its purpose is the evaluation machinery that doc 07 section 4 requires before
any accuracy claim (grouped splits without leakage, per-class precision, recall and F1, confusion, expected
calibration error, temperature scaling, abstention), not the accuracy itself: eleven synthetic classes made
by this repository's own generators are far easier to separate than real samples, so the numbers it produces
say nothing about real libraries.

Classes: kick, snare, clap, hat_closed, hat_open, sub_bass, reese_bass, bass_808, pluck, pad, riser.
Each class has synthesis families (a base parameter set); examples are jittered members of a family. Splits
are grouped by family (GroupKFold), so the test families are never seen in training (the D-14 rule: no
duplicate or near-duplicate leakage, grouped by source or synthesis family).
Model: standardised features, multinomial logistic regression (scikit-learn). Calibration: one temperature
fitted on a held-out family group inside the training folds (Guo et al. 2017), applied to the test fold.
"""
from __future__ import annotations

import math
from dataclasses import dataclass, field

import numpy as np
from scipy.optimize import minimize_scalar

from . import pitch, signals as S, spectral

METHOD_VERSION = "classifier/0.1.0-proto"
FEATURES_VERSION = "dsp-features/0.1.0-proto"
SR = 22050
CLASSES = ("kick", "snare", "clap", "hat_closed", "hat_open", "sub_bass", "reese_bass", "bass_808", "pluck", "pad", "riser")
FEATURE_NAMES = ("log_duration", "log_attack_ms", "log_decay_ms", "temporal_centroid", "crest_db", "log_centroid",
                 "log_bandwidth", "flatness", "log_rolloff", "zcr", "e_low", "e_mid", "e_high", "centroid_slope",
                 "pitched", "log_f0", "glide_oct", "voiced_prob", "am_depth")


def _riser(sr, seconds, f_lo, f_hi, seed):
    rng = np.random.default_rng(seed)
    n = int(seconds * sr)
    nz = rng.standard_normal(n)
    out = np.zeros(n)
    y = 0.0
    for i in range(n):            # one-pole low-pass sweeping up
        fc = f_lo * (f_hi / f_lo) ** (i / n)
        a = math.exp(-2 * math.pi * fc / sr)
        y = (1 - a) * nz[i] + a * y
        out[i] = y
    return S.normalise(out * np.linspace(0.2, 1.0, n), 0.8)


def generate(cls: str, family: int, member: int):
    """One example of a class from a family (family parameters fixed by (cls, family); jitter by member)."""
    fam = np.random.default_rng([CLASSES.index(cls), family])
    rng = np.random.default_rng([CLASSES.index(cls), family, member, 7])
    j = lambda v, r=0.05: v * (1 + rng.uniform(-r, r))  # noqa: E731
    seed = int(rng.integers(1, 2**31))
    if cls == "kick":
        return S.kick(SR, f_start=j(fam.uniform(110, 200)), f_end=j(fam.uniform(40, 65)), decay=j(fam.uniform(0.12, 0.4)),
                      seconds=j(fam.uniform(0.3, 0.6)), click=fam.uniform(0.1, 0.5), seed=seed)
    if cls == "snare":
        return S.snare(SR, tone_hz=j(fam.uniform(150, 260)), seconds=j(fam.uniform(0.18, 0.35)),
                       noise_decay=j(fam.uniform(0.04, 0.1)), seed=seed)
    if cls == "clap":
        return S.clap(SR, seconds=j(fam.uniform(0.2, 0.4)), seed=seed)
    if cls == "hat_closed":
        return S.hat(SR, seconds=j(fam.uniform(0.05, 0.12)), decay=j(fam.uniform(0.008, 0.025)), seed=seed)
    if cls == "hat_open":
        return S.hat(SR, seconds=j(fam.uniform(0.3, 0.6)), decay=j(fam.uniform(0.08, 0.2)), seed=seed)
    if cls == "sub_bass":
        f = j(fam.uniform(35, 70), 0.02)
        x = S.additive(f, j(fam.uniform(0.4, 1.5)), SR, [1.0, fam.uniform(0, 0.2)])
        return S.normalise(x * S.adsr(len(x), SR, attack=0.01, decay=0.2, sustain=0.9))
    if cls == "reese_bass":
        return S.reese(j(fam.uniform(40, 90), 0.02), j(fam.uniform(0.6, 1.5)), SR, detune_cents=j(fam.uniform(8, 25)))
    if cls == "bass_808":
        return S.glide(j(fam.uniform(100, 180)), j(fam.uniform(40, 60), 0.02), j(fam.uniform(0.6, 1.5)), SR,
                       tau=j(fam.uniform(0.02, 0.08)))
    if cls == "pluck":
        f = j(S.midi_to_hz(fam.uniform(48, 84)), 0.02)
        x = S.additive(f, j(fam.uniform(0.3, 0.8)), SR, S.saw_amps(30))
        t = np.arange(len(x)) / SR
        return S.normalise(x * np.exp(-t / j(fam.uniform(0.05, 0.2))) * np.minimum(1, t / 0.002))
    if cls == "pad":
        root = int(fam.integers(48, 64))
        x = S.chord([root, root + 4 - int(fam.integers(0, 2)), root + 7], j(fam.uniform(1.0, 2.0)), SR, timbre="saw", n_harm=12)
        n = len(x)
        a = int(j(fam.uniform(0.2, 0.5)) * SR)
        env = np.ones(n)
        env[:a] = np.linspace(0, 1, a)
        return S.normalise(x * env)
    if cls == "riser":
        return _riser(SR, j(fam.uniform(1.0, 2.0)), j(fam.uniform(200, 600)), j(fam.uniform(4000, 9000)), seed)
    raise ValueError(cls)


def features(x: np.ndarray, sr: int = SR) -> np.ndarray:
    n = len(x)
    dur = n / sr
    env = np.sqrt(np.convolve(x * x, np.ones(64) / 64, mode="same"))
    pk = int(np.argmax(env))
    peak = float(env[pk]) + 1e-12
    i10 = int(np.argmax(env >= 0.1 * peak))
    i90 = int(np.argmax(env >= 0.9 * peak))
    attack_ms = max(1000.0 * (i90 - i10) / sr, 0.1)
    after = np.nonzero(env[pk:] < 0.1 * peak)[0]
    decay_ms = 1000.0 * (after[0] if len(after) else n - pk) / sr
    tc = float(np.sum(np.arange(n) * env) / (np.sum(env) + 1e-12)) / n
    crest = 20 * math.log10(float(np.max(np.abs(x))) / (math.sqrt(float(np.mean(x * x))) + 1e-12) + 1e-12)
    Smag = spectral.stft_mag(x, 1024, 256)
    freqs = np.fft.rfftfreq(1024, 1 / sr)
    P = Smag ** 2
    w = P.sum(axis=1) + 1e-20
    cent = (P @ freqs) / w
    bw = np.sqrt((P @ (freqs ** 2)) / w - cent ** 2 + 1e-9)
    flat = np.exp(np.mean(np.log(P + 1e-20), axis=1)) / (np.mean(P, axis=1) + 1e-20)
    cum = np.cumsum(P, axis=1)
    roll = freqs[np.argmax(cum >= 0.85 * cum[:, -1:], axis=1)]
    wt = w / w.sum()
    tot = P.sum()
    e_low = P[:, freqs < 200].sum() / tot
    e_high = P[:, freqs > 4000].sum() / tot
    t = np.arange(len(cent)) * 256 / sr
    active = w > 1e-3 * w.max()
    slope = float(np.polyfit(t[active], np.log(cent[active] + 1), 1)[0]) if active.sum() > 2 else 0.0
    zcr = float(np.mean(np.abs(np.diff(np.sign(x))) > 0))
    r = pitch.root_note(x, sr, correct_octave=False, version=pitch.ROOT_V010)   # pinned: dsp-features/0.1.0-proto
    pitched = 1.0 if r.gate == "ok" else 0.0
    f0 = r.settled_hz if r.settled_hz else 0.0
    glide = (r.glide_cents or 0.0) / 1200.0
    vprob = r.score or 0.0
    # amplitude modulation depth in 1-12 Hz (beating of detuned saws)
    e2 = env[:: 64]
    e2 = e2 - e2.mean()
    am = 0.0
    if len(e2) > 16:
        spec = np.abs(np.fft.rfft(e2 * np.hanning(len(e2))))
        fr = np.fft.rfftfreq(len(e2), 64 / sr)
        band = (fr >= 1) & (fr <= 12)
        am = float(spec[band].max() / (spec.sum() + 1e-12)) if band.any() else 0.0
    return np.array([math.log(dur), math.log(attack_ms), math.log(max(decay_ms, 0.1)), tc, crest,
                     math.log(float(np.sum(cent * wt)) + 1), math.log(float(np.sum(bw * wt)) + 1), float(np.sum(flat * wt)),
                     math.log(float(np.sum(roll * wt)) + 1), zcr, e_low, 1 - e_low - e_high, e_high, slope,
                     pitched, math.log(f0 + 1), glide, vprob, am])


def dataset(families: int = 6, members: int = 6):
    X, y, g = [], [], []
    for ci, cls in enumerate(CLASSES):
        for f in range(families):
            for m in range(members):
                X.append(features(generate(cls, f, m)))
                y.append(ci)
                g.append(ci * 1000 + f)
    return np.array(X), np.array(y), np.array(g)


def ece(probs: np.ndarray, y: np.ndarray, bins: int = 15) -> float:
    """Expected calibration error of the top-1 probability (Naeini et al. 2015; equal-width bins)."""
    conf = probs.max(axis=1)
    pred = probs.argmax(axis=1)
    e = 0.0
    edges = np.linspace(0, 1, bins + 1)
    for lo, hi in zip(edges[:-1], edges[1:]):
        m = (conf > lo) & (conf <= hi)
        if m.any():
            e += m.mean() * abs(float((pred[m] == y[m]).mean()) - float(conf[m].mean()))
    return float(e)


def _softmax(z):
    z = z - z.max(axis=1, keepdims=True)
    e = np.exp(z)
    return e / e.sum(axis=1, keepdims=True)


def fit_temperature(logits: np.ndarray, y: np.ndarray) -> float:
    def nll(logt):
        p = _softmax(logits / math.exp(logt))
        return -float(np.mean(np.log(p[np.arange(len(y)), y] + 1e-12)))
    return math.exp(minimize_scalar(nll, bounds=(-3, 3), method="bounded").x)


@dataclass
class EvalResult:
    method: str
    n: int
    folds: int
    leakage_free: bool
    accuracy: float
    macro_f1: float
    per_class: dict = field(default_factory=dict)     # class -> (precision, recall, f1, support)
    confusion: list = field(default_factory=list)
    ece_raw: float = 0.0
    ece_temperature: float = 0.0
    temperatures: list = field(default_factory=list)
    abstain_threshold: float = 0.8
    abstention_rate: float = 0.0
    accuracy_when_answered: float = 0.0
    probabilities_valid: bool = True


def evaluate(X, y, groups, folds: int = 3, seed: int = 0) -> EvalResult:
    from sklearn.linear_model import LogisticRegression
    from sklearn.metrics import confusion_matrix, f1_score, precision_recall_fscore_support
    from sklearn.model_selection import GroupKFold
    from sklearn.preprocessing import StandardScaler

    k = len(CLASSES)
    raw = np.zeros((len(y), k))
    cal = np.zeros((len(y), k))
    leakage_free = True
    temps = []
    for tr, te in GroupKFold(n_splits=folds).split(X, y, groups):
        leakage_free &= not (set(groups[tr]) & set(groups[te]))
        # Hold out one family per class inside the training folds to fit the temperature.
        fam_tr = np.unique(groups[tr])
        hold = {g for g in fam_tr if g % 1000 == min(h % 1000 for h in fam_tr if h // 1000 == g // 1000)}
        inner_tr = np.array([i for i in tr if groups[i] not in hold])
        inner_va = np.array([i for i in tr if groups[i] in hold])
        sc = StandardScaler().fit(X[inner_tr])
        m = LogisticRegression(max_iter=2000, C=1.0).fit(sc.transform(X[inner_tr]), y[inner_tr])
        t = fit_temperature(m.decision_function(sc.transform(X[inner_va])), y[inner_va])
        temps.append(t)
        sc2 = StandardScaler().fit(X[tr])
        m2 = LogisticRegression(max_iter=2000, C=1.0).fit(sc2.transform(X[tr]), y[tr])
        z = m2.decision_function(sc2.transform(X[te]))
        raw[te] = _softmax(z)
        cal[te] = _softmax(z / t)
    pred = raw.argmax(axis=1)
    p, r, f, s = precision_recall_fscore_support(y, pred, labels=range(k), zero_division=0)
    res = EvalResult(METHOD_VERSION, int(len(y)), folds, bool(leakage_free), float((pred == y).mean()),
                     float(f1_score(y, pred, average="macro")),
                     {c: (float(p[i]), float(r[i]), float(f[i]), int(s[i])) for i, c in enumerate(CLASSES)},
                     confusion_matrix(y, pred, labels=range(k)).tolist(), ece(raw, y), ece(cal, y), temps)
    conf = cal.max(axis=1)
    answered = conf >= res.abstain_threshold
    res.abstention_rate = float(1 - answered.mean())
    res.accuracy_when_answered = float((cal.argmax(axis=1)[answered] == y[answered]).mean()) if answered.any() else float("nan")
    res.probabilities_valid = bool(np.all(np.isfinite(raw)) and np.allclose(raw.sum(axis=1), 1.0) and np.allclose(cal.sum(axis=1), 1.0))
    return res
