"""Independent reference measurements behind the two revised C++ resampling bounds (Review 02, D-35).

    python prototypes/ai-dsp/reference_bounds.py [--cli build/local/tests/sv_ai_dsp_cli] [--out DIR]

The Catch2 test "Polyphase resampling keeps length, DC, in-band tones and rejects aliases"
(tests/streams/ai-dsp/test_ml_dsp.cpp) has two bounds that were revised after a first measurement:
    DC through the resampler      from exact            to within -80 dB  (|y - 0.25| <= 0.25e-4)
    1,050 Hz tone gain            from +/-0.01 dB       to +/-0.02 dB
Review 02 accepts them as provisional numerical tolerances provided the independent reference measurements
are retained. This script keeps those measurements reproducible and visible, on the test's own signals:

  * SciPy's scipy.signal.resample_poly (an independent implementation of the same polyphase Kaiser design),
  * the filter design itself (scipy.signal.firwin with a Kaiser window, beta 5, as resample_poly designs it):
    the DC gain of every polyphase branch and the design's magnitude response at 1,050 Hz,
  * and, with --cli, the C++ port (sv_ai_dsp_cli resample), which is the thing under test, not a reference.

Rates 44.1 and 48 kHz to 22.05 kHz, one second of input, the test's index ranges. Writes DIR/resample-reference.md
and .json. Exit 1 if a reference measurement lies outside the test's bound (the bound would then be wrong).
"""
from __future__ import annotations

import argparse
import json
import math
import os
import platform
import subprocess
import tempfile

import numpy as np
import scipy
from scipy.signal import firwin, freqz, resample_poly

TARGET = 22050
RATES = (44100, 48000)
DC_BOUND_DB = 20 * math.log10(1e-4)    # the test: |y - 0.25| <= 0.25 * 1e-4
PASSBAND_BOUND_DB = 0.02
ALIAS_BOUND_DB = -40.0
PASSBAND_HZ = 9000.0                   # the design's ripple is reported from 0 to this frequency


def signals(rate: int):
    n = rate
    t = np.arange(n, dtype=np.float64) / rate
    return {"dc": np.full(n, 0.25), "tone1050": np.sin(2 * np.pi * 1050.0 * t), "tone16000": np.sin(2 * np.pi * 16000.0 * t)}


def measure(y_dc, y_1050, y_16000):
    """The test's own measurements: DC over [200, len - 200), tone RMS over 900 x 21 samples from index 1050."""
    dev = float(np.max(np.abs(np.asarray(y_dc[200:len(y_dc) - 200]) - 0.25)))

    def rms_db(y):
        seg = np.asarray(y[1050:1050 + 900 * 21], dtype=np.float64)
        return 20 * math.log10(math.sqrt(float(np.mean(seg * seg))) / math.sqrt(0.5))
    return {"dc_deviation_db": (20 * math.log10(dev / 0.25)) if dev > 0 else None, "dc_exact": dev == 0.0,
            "tone1050_gain_db": rms_db(y_1050), "tone16000_gain_db": rms_db(y_16000)}


def design(rate: int):
    """resample_poly's filter: up/down reduced by their gcd; half_len = 10 * max(up, down); firwin cutoff
    1 / max(up, down); Kaiser beta 5; gain up."""
    g = math.gcd(rate, TARGET)
    up, down = TARGET // g, rate // g
    h = firwin(2 * 10 * max(up, down) + 1, 1.0 / max(up, down), window=("kaiser", 5.0)) * up
    branch = np.array([h[p::up].sum() for p in range(up)])
    worst = float(np.max(np.abs(branch - 1.0)))
    _, H = freqz(h, worN=[2 * np.pi * 1050.0 / (rate * up)])
    band = np.linspace(0.0, PASSBAND_HZ, 2001)
    _, Hb = freqz(h, worN=2 * np.pi * band / (rate * up))
    db = 20 * np.log10(np.abs(Hb) / up)
    return {"up": up, "down": down, "taps": int(len(h)),
            "branch_dc_worst_db": (20 * math.log10(worst)) if worst > 0 else None,
            "response_1050_db": float(20 * math.log10(abs(H[0]) / up)),
            "passband_max_db": float(db.max()), "passband_min_db": float(db.min())}


def port(cli: str, x: np.ndarray, rate: int):
    with tempfile.NamedTemporaryFile(suffix=".f32", delete=False) as f:
        f.write(x.astype("<f4").tobytes())
        path = f.name
    try:
        out = subprocess.run([cli, "resample", path, str(rate)], capture_output=True, text=True, check=True).stdout
    finally:
        os.unlink(path)
    return json.loads(out)["y"]


def run(cli: str | None = None):
    rows = []
    for rate in RATES:
        s = signals(rate)
        g = math.gcd(rate, TARGET)
        sp = measure(*(resample_poly(s[k], TARGET // g, rate // g) for k in ("dc", "tone1050", "tone16000")))
        row = {"rate": rate, "scipy": sp, "design": design(rate)}
        if cli:
            row["port"] = measure(*(port(cli, s[k], rate) for k in ("dc", "tone1050", "tone16000")))
            row["port_input"] = "float32 (the CLI reads float32); DC 0.25 is exact in float32"
        rows.append(row)
    return rows


def within(m):
    """Whether one measurement set lies inside the test's bounds."""
    dc_ok = m["dc_exact"] or m["dc_deviation_db"] <= DC_BOUND_DB
    return dc_ok and abs(m["tone1050_gain_db"]) < PASSBAND_BOUND_DB and m["tone16000_gain_db"] < ALIAS_BOUND_DB


def markdown(rows, env):
    f = lambda v, d=4: "exact" if v is None else f"{v:+.{d}f}"
    lines = ["# Reference measurements for the two revised resampling bounds", "",
             f"Commit `{env['commit']}`; Python {env['python']}, NumPy {env['numpy']}, SciPy {env['scipy']}; {env['platform']}.", "",
             "Command: `python prototypes/ai-dsp/reference_bounds.py --cli build/local/tests/sv_ai_dsp_cli --out DIR`.", "",
             "Bounds in `tests/streams/ai-dsp/test_ml_dsp.cpp` (provisional numerical tolerances, Review 02): DC within "
             f"{DC_BOUND_DB:.0f} dB (first written as exact); 1,050 Hz gain within ±{PASSBAND_BOUND_DB} dB (first written as ±0.01 dB); "
             f"16 kHz below {ALIAS_BOUND_DB:.0f} dB (unchanged).", "",
             "| Rate | Quantity | Bound | SciPy `resample_poly` (reference) | Filter design (reference) | C++ port (under test) |",
             "|---|---|---|---|---|---|"]
    for r in rows:
        p = r.get("port")
        lines.append(f"| {r['rate']} | DC deviation (dB re 0.25) | ≤ {DC_BOUND_DB:.0f} | {f(r['scipy']['dc_deviation_db'], 1)} | "
                     f"worst branch DC gain {f(r['design']['branch_dc_worst_db'], 1)} | {f(p['dc_deviation_db'], 1) if p else 'not run'} |")
        lines.append(f"| {r['rate']} | 1,050 Hz gain (dB) | ±{PASSBAND_BOUND_DB} | {f(r['scipy']['tone1050_gain_db'])} | "
                     f"response {f(r['design']['response_1050_db'])} | {f(p['tone1050_gain_db']) if p else 'not run'} |")
        lines.append(f"| {r['rate']} | 16 kHz gain (dB) | < {ALIAS_BOUND_DB:.0f} | {f(r['scipy']['tone16000_gain_db'], 1)} | - | "
                     f"{f(p['tone16000_gain_db'], 1) if p else 'not run'} |")
    lines += ["", "The design's passband ripple from 0 to " + f"{PASSBAND_HZ:,.0f} Hz: " + "; ".join(
        f"{r['rate']} Hz {r['design']['passband_min_db']:+.4f} to {r['design']['passband_max_db']:+.4f} dB" for r in rows)
        + ". The ±0.02 dB bound holds at 1,050 Hz, the test's frequency, not across the whole passband.",
        "", "The filter has " + ", ".join(f"{r['design']['taps']} taps at {r['rate']} Hz (up {r['design']['up']}, down "
                                                 f"{r['design']['down']})" for r in rows) + ".",
              "Synthetic test signals; these numbers describe the resampler's numerical behaviour, nothing about music."]
    return "\n".join(lines) + "\n"


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--cli")
    ap.add_argument("--out")
    a = ap.parse_args()
    rows = run(a.cli)
    try:
        commit = subprocess.run(["git", "rev-parse", "--short", "HEAD"], capture_output=True, text=True,
                                cwd=os.path.dirname(os.path.abspath(__file__))).stdout.strip()
    except Exception:
        commit = "not available"
    env = {"commit": commit, "python": platform.python_version(), "numpy": np.__version__, "scipy": scipy.__version__,
           "platform": platform.platform()}
    md = markdown(rows, env)
    print(md)
    if a.out:
        os.makedirs(a.out, exist_ok=True)
        with open(os.path.join(a.out, "resample-reference.json"), "w") as f:
            json.dump({"environment": env, "rows": rows}, f, indent=1)
        with open(os.path.join(a.out, "resample-reference.md"), "w") as f:
            f.write(md)
    bad = [r["rate"] for r in rows if not within(r["scipy"])]
    if bad:
        print("REFERENCE OUTSIDE THE TEST BOUND at", bad)
        raise SystemExit(1)


if __name__ == "__main__":
    main()
