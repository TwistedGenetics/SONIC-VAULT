"""(K) of S5-EVALUATION-PLAN.md section 11: why scipy.optimize.curve_fit gives no covariance for some fits of
check_channels.py. Repeats every (Cb) fit through scipy.optimize.leastsq with full output and records, per fit:
whether cov_x is returned, the parameters, the singular values of the analytic Jacobian at the solution and of the
forward-difference Jacobian with MINPACK's step (sqrt(eps) |x|, sqrt(eps) when x = 0), and whether the same fit
with the analytic Jacobian returns a covariance. Usage: diag_curve_fit_cov.py DUMP_DIR
"""
import os
import sys
import warnings

import numpy as np
from scipy import optimize


def read(d, name):
    meta = dict(l.split(None, 1) for l in open(os.path.join(d, name + ".txt")) if len(l.split()) >= 2)
    n = int(meta["frames"])
    cin = np.fromfile(os.path.join(d, name + ".in.f64"), dtype="<f8").reshape(int(meta["channels_in"]), n)
    cout = np.fromfile(os.path.join(d, name + ".out.f64"), dtype="<f8").reshape(int(meta["channels_out"]), n)
    return cin, cout, int(meta["rate"])


def model(t, A, B, C, f):
    return A * np.cos(2 * np.pi * f * t) + B * np.sin(2 * np.pi * f * t) + C


def jac(t, A, B, C, f):
    w = 2 * np.pi * f * t
    return np.column_stack([np.cos(w), np.sin(w), np.ones_like(t), 2 * np.pi * t * (-A * np.sin(w) + B * np.cos(w))])


def diagnose(label, y, fs, f0=1000.0):
    a, b = len(y) // 10, len(y) - len(y) // 10
    t = (np.arange(a, b) - 0.5 * (a + b - 1)) / fs
    seg = y[a:b]
    m = np.column_stack([np.cos(2 * np.pi * f0 * t), np.sin(2 * np.pi * f0 * t), np.ones_like(t)])
    c, *_ = np.linalg.lstsq(m, seg, rcond=None)
    p0 = np.array([c[0], c[1], c[2], f0])
    with warnings.catch_warnings(record=True) as caught:
        warnings.simplefilter("always")
        optimize.curve_fit(model, t, seg, p0=p0)
    warned = any("Covariance" in str(w.message) for w in caught)
    x, cov_x, info, mesg, ier = optimize.leastsq(lambda p: model(t, *p) - seg, p0, full_output=True)
    eps = np.sqrt(np.finfo(float).eps)
    base = model(t, *x) - seg
    fd = np.empty((len(t), 4))
    zero_cols = []
    for j in range(4):
        h = eps * abs(x[j]) if x[j] != 0 else eps
        xp = x.copy()
        xp[j] += h
        fd[:, j] = ((model(t, *xp) - seg) - base) / h
        if not np.any(fd[:, j]):
            zero_cols.append("ABCf"[j])
    sv_an = np.linalg.svd(jac(t, *x), compute_uv=False)
    sv_fd = np.linalg.svd(fd, compute_uv=False)
    with warnings.catch_warnings(record=True) as caught2:
        warnings.simplefilter("always")
        optimize.curve_fit(model, t, seg, p0=p0, jac=jac)
    warned_analytic = any("Covariance" in str(w.message) for w in caught2)
    print(f"{label}: curve_fit warns {warned}; leastsq cov_x {'None' if cov_x is None else 'returned'}, nfev {info['nfev']}, ier {ier}; "
          f"p0 = [{p0[0]:.6g}, {p0[1]:.6g}, {p0[2]:.3g}, {p0[3]:g}]; solution A {x[0]:.9g} B {x[1]:.9g} C {x[2]:.3g} f {x[3]:.9f}; "
          f"moved from p0: {bool(np.any(x != p0))}; residual RMS {np.sqrt(np.mean(base ** 2)):.3g}; "
          f"analytic Jacobian singular values {sv_an[0]:.3g} .. {sv_an[-1]:.3g}; finite-difference {sv_fd[0]:.3g} .. {sv_fd[-1]:.3g}; "
          f"all-zero finite-difference columns: {zero_cols if zero_cols else 'none'}; with the analytic Jacobian curve_fit warns {warned_analytic}")
    return warned, cov_x is None, bool(zero_cols), warned_analytic, sv_an[-1] / sv_an[0]


def main():
    d = sys.argv[1]
    rows = []
    for name in sorted(n[:-4] for n in os.listdir(d) if n.endswith(".txt") and n.startswith("cb-")):
        cin, cout, fs = read(d, name)
        phi_zero = name.endswith("-0")
        rows.append(diagnose(name + " input L", cin[0], fs))
        for k, out in enumerate(("mono_sum", "mid", "side")):
            if k == 2 and phi_zero:
                continue   # the all-zero side of phi = 0 is not fitted by check_channels.py
            rows.append(diagnose(name + " output " + out, cout[k], fs))
    warned = [r for r in rows if r[0]]
    quiet = [r for r in rows if not r[0]]
    print(f"\n{len(rows)} fits: {len(warned)} warn, {len(quiet)} do not")
    print(f"warning fits: cov_x None in {sum(r[1] for r in warned)}, an all-zero finite-difference column in {sum(r[2] for r in warned)}, "
          f"still warning with the analytic Jacobian in {sum(r[3] for r in warned)}; smallest/largest analytic singular value at least {min((r[4] for r in warned), default=float('nan')):.3g}")
    print(f"quiet fits:   cov_x None in {sum(r[1] for r in quiet)}, an all-zero finite-difference column in {sum(r[2] for r in quiet)}, "
          f"warning with the analytic Jacobian in {sum(r[3] for r in quiet)}")
    print("SciPy " + __import__("scipy").__version__ + ", NumPy " + np.__version__)
    return 0


if __name__ == "__main__":
    sys.exit(main())
