#!/usr/bin/env python3
"""DSP-Lab numerical validation of the editor's resampling outputs (D-16 proposal, rule 3; DSP-Lab
validation protocol step 2): DSP-Lab's own analyzers measure the production renderer's outputs, and
each reading is compared with the analytic expectation and with this repository's own measurement.

DSP-Lab is used read-only from a separate clone (never modified, never imported into the build). Its
analyzers are DSP-Lab's (dsp_lab.runner.analyse.analyse_audio, measurement configuration 1.0.0 by
default); this script only feeds them files and tabulates their results.

Inputs: the raw float64 outputs that test_resampling.cpp (SV_RESAMPLE_DUMP) and test_convert.cpp
(SV_CONVERT_DUMP) write, with their measures.tsv rows. Used rows:
  - the 1 kHz THD+N tones (thdn_*: repitch at every rate and transposition; cthdn_*: conversion at every
    rate pair; floor_*: the unprocessed float32 tones, the analysis floor), -1 dBFS peak: DSP-Lab's
    dominant frequency, dominant amplitude and THD+N (its 20 Hz - 20 kHz band);
  - kind "level" from the conversion test (24 tones per rate pair, 20 Hz to 0.9 x the lower Nyquist):
    DSP-Lab's dominant frequency and amplitude.
Each output is cut to its middle 80 % (the window this repository's sine fit uses, so filter start-up
and end are excluded alike) and written as a 64-bit float WAV (lossless; DSP-Lab reads it through its
own reader, dsp_lab.io.read_wav).

Usage:
  SV_RESAMPLE_DUMP=/tmp/r SV_CONVERT_DUMP=/tmp/c ctest ... -R "resampling|conversion"
  python3 tests/streams/editor/tools/check_dsplab.py --dsp-lab /path/to/dsp-lab /tmp/r /tmp/c

Prints one table per kind and a summary; exit status 0 when every reading is within the stated D-16
targets (frequency within 0.1 cent; level within 0.01 dB; THD+N, from the repitch and conversion rows,
at or below -100 dB), 1 when any is not, 2 when DSP-Lab returned an ERROR for any file (missing data is
never a pass).
"""
import argparse
import csv
import math
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np
import scipy.io.wavfile


def load_rows(d: Path):
    rows = []
    with open(d / "measures.tsv", newline="") as fh:
        for r in csv.reader(fh, delimiter="\t"):
            name, kind, rate, st, ct, hz, amp, value = r[:8]
            ratio = float(r[8]) if len(r) > 8 else None   # conversion rows (output rate in `rate`)
            rows.append(dict(dir=d, name=name, kind=kind, rate=int(float(rate)), st=float(st), ct=float(ct),
                             hz=float(hz), amp=float(amp), value=float(value), conversion=ratio is not None))
    return rows


def metric(records, test_prefix, name):
    for rec in records:
        if rec.get("test_id", "").startswith(test_prefix):
            for m in rec.get("metrics", []):
                if m.get("metric") == name:
                    return m.get("value")
    return None


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--dsp-lab", required=True, help="root of a read-only DSP-Lab clone (its src/ is imported)")
    ap.add_argument("dumps", nargs="+", type=Path)
    a = ap.parse_args()
    lab = Path(a.dsp_lab).resolve()
    sys.path.insert(0, str(lab / "src"))
    import dsp_lab
    from dsp_lab import config
    from dsp_lab.io import read_wav
    from dsp_lab.runner.analyse import analyse_audio
    commit = subprocess.run(["git", "-C", str(lab), "rev-parse", "HEAD"], capture_output=True, text=True).stdout.strip() or "unknown"
    cfg = config.load(None)
    print(f"DSP-Lab {dsp_lab.__version__} at {commit}, measurement configuration {cfg.version}; "
          f"Python {sys.version.split()[0]}, NumPy {np.__version__}, SciPy {scipy.__version__}")

    rows = [r for d in a.dumps for r in load_rows(d)]
    tones = ("thdn_", "floor_", "cthdn_")   # the 1 kHz THD+N tones (not the image-rejection residuals, cimage_)
    used = [r for r in rows if (r["kind"] == "thdn" and r["name"].startswith(tones)) or (r["kind"] == "level" and r["conversion"])]
    errors = 0
    out = {"thdn": [], "level": []}
    with tempfile.TemporaryDirectory() as tmp, config.use(cfg):
        for r in used:
            y = np.fromfile(r["dir"] / (r["name"] + ".f64"), dtype="<f8")
            n = len(y)
            a0, b0 = int(n * 0.1), int(n * 0.9)
            wav = Path(tmp) / (r["name"] + ".wav")
            scipy.io.wavfile.write(wav, r["rate"], y[a0:b0].astype(np.float64))
            af = read_wav(wav)
            ratio = 2.0 ** ((r["st"] + r["ct"] / 100.0) / 12.0)
            expected_hz = r["hz"] * (1.0 if r["conversion"] else ratio)
            # THD+N only for the 1 kHz tones: DSP-Lab's THD band is 20 Hz - 20 kHz (configuration 1.0.0), and the
            # level tones reach 0.9 x the lower Nyquist (21.6 kHz at 48 kHz), outside it
            groups = ("frequency", "distortion") if r["kind"] == "thdn" else ("frequency",)
            recs = analyse_audio(af, groups=groups, channels=[0])
            bad = [rec for rec in recs if rec.get("verdict") == "ERROR"]
            f = metric(recs, "MEAS-FRQ", "dominant_frequency_hz")
            amp = metric(recs, "MEAS-FRQ", "dominant_amplitude")
            thdn = metric(recs, "MEAS-THD", "thdn_db")
            if bad or f is None or amp is None:
                errors += 1
                print(f"ERROR {r['name']}: " + "; ".join(str(rec.get("error") or rec.get("verdict")) for rec in bad))
                continue
            row = dict(name=r["name"], rate=r["rate"], expected_hz=expected_hz,
                       cents=1200.0 * math.log2(f / expected_hz), level_db=20.0 * math.log10(amp / r["amp"]),
                       thdn_db=thdn, ours=r["value"], floor=r["name"].startswith("floor_"))
            out["thdn" if r["kind"] == "thdn" else "level"].append(row)

    fail = False
    print("\nkind thdn (1 kHz tone, -1 dBFS peak): name | expected Hz | DSP-Lab cents | DSP-Lab level dB | DSP-Lab THD+N dB | this repository's THD+N dB")
    for x in out["thdn"]:
        print(f"{x['name']} | {x['expected_hz']:.6f} | {x['cents']:+.2e} | {x['level_db']:+.2e} | "
              f"{x['thdn_db'] if x['thdn_db'] is not None else float('nan'):.2f} | {x['ours']:.2f}")
    print("\nkind level (conversion tones, 0.5 peak): name | expected Hz | DSP-Lab cents | DSP-Lab level dB | this repository's level dB")
    for x in out["level"]:
        print(f"{x['name']} | {x['expected_hz']:.4f} | {x['cents']:+.2e} | {x['level_db']:+.2e} | {x['ours']:+.2e}")

    def worst(rows, key):
        vals = [abs(x[key]) for x in rows if x[key] is not None]
        return max(vals) if vals else float("nan")

    processed = [x for x in out["thdn"] if not x["floor"]]
    floors = [x for x in out["thdn"] if x["floor"]]
    allrows = out["thdn"] + out["level"]
    wc, wl = worst(allrows, "cents"), worst(allrows, "level_db")
    thdn_vals = [x["thdn_db"] for x in processed if x["thdn_db"] is not None]
    wt = max(thdn_vals) if thdn_vals else float("nan")
    floor_vals = [x["thdn_db"] for x in floors if x["thdn_db"] is not None]
    agree = [abs(x["thdn_db"] - x["ours"]) for x in out["thdn"] if x["thdn_db"] is not None]
    print(f"\nfiles measured: {len(allrows)} ({len(processed)} processed tones for THD+N, {len(floors)} unprocessed floors, "
          f"{len(out['level'])} conversion level tones); DSP-Lab ERRORs: {errors}")
    print(f"worst |frequency error| {wc:.3e} cents (target 0.1); worst |level error| {wl:.3e} dB (target 0.01)")
    print(f"worst THD+N of a processed tone {wt:.2f} dB (target <= -100); unprocessed float32 floors "
          f"{', '.join(f'{v:.2f}' for v in floor_vals)} dB")
    if agree:
        print(f"DSP-Lab THD+N against this repository's: largest difference {max(agree):.2f} dB")
    fail = not (wc <= 0.1 and wl <= 0.01 and wt <= -100.0)
    if errors:
        return 2
    return 1 if fail else 0


if __name__ == "__main__":
    sys.exit(main())
