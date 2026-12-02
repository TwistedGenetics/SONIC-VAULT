"""Parity of the C++ ports (tempo/0.2.0, key/0.2.0, octave-check/0.2.0 in modules/sv_analysis/src/ml_*) with
the Python references (tempo/0.2.0-proto, key/0.2.0-proto, octave-check/0.2.0-proto).

    python prototypes/ai-dsp/port_parity.py --cli build/local/tests/sv_ai_dsp_cli --out DIR [--quick]

Each fixture is generated here, quantised to float32 (what C1 delivers), written as raw little-endian float32
for the C++ runner, and given as the same float32 values (in float64) to the Python reference. Parity is the
agreement of the two implementations; it is NOT correctness: the C++ port was written from the Python
reference, so their agreement says nothing about whether either is right. Correctness against analytic
references is the separate C++ validation report (sv_ai_dsp_report) and the Python validation runs.

Tolerances (stated before the run):
    categorical fields (gate, key, verdict, snapped, loop beats, onset count)   exact
    BPM                                                                         |difference| <= 1e-6 BPM
    scores, correlations, ratios, salience                                     |difference| <= 1e-9
    tuning (cents), sub-octave level (dB)                                       |difference| <= 1e-6
A missing value on one side only is FAIL; a crash of the runner is ERROR.
"""
from __future__ import annotations

import argparse
import json
import math
import os
import shlex
import subprocess
import sys
import tempfile
import time

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

from svproto import key as K            # noqa: E402
from svproto import pitch as P          # noqa: E402
from svproto import signals as S        # noqa: E402
from svproto import tempo as T          # noqa: E402
from svproto import validation as V     # noqa: E402

TOL_BPM, TOL_SCORE, TOL_FINE = 1e-6, 1e-9, 1e-6


def _run_cli(cli, mode, x32, sr, tmp, *extra):
    path = os.path.join(tmp, "fixture.f32")
    x32.astype("<f4").tofile(path)
    out = subprocess.run([cli, mode, path, str(sr), *map(str, extra)], capture_output=True, text=True, timeout=600)
    if out.returncode != 0:
        raise RuntimeError(f"runner exit {out.returncode}: {out.stderr.strip()}")
    return json.loads(out.stdout)


def _num(v):
    if isinstance(v, dict) and "status" in v:
        return {"nan": math.nan, "+inf": math.inf, "-inf": -math.inf}[v["status"]]
    return v


class Comparison:
    def __init__(self):
        self.diffs = []
        self.max_dev = {}

    def exact(self, name, a, b):
        if a != b:
            self.diffs.append(f"{name}: C++ {a!r}, Python {b!r}")

    def close(self, name, a, b, tol):
        a, b = _num(a), _num(b)
        if a is None and b is None:
            return
        if a is None or b is None:
            self.diffs.append(f"{name}: C++ {a!r}, Python {b!r} (missing on one side)")
            return
        if math.isinf(a) or math.isinf(b) or math.isnan(a) or math.isnan(b):
            if not (a == b or (math.isnan(a) and math.isnan(b))):
                self.diffs.append(f"{name}: C++ {a!r}, Python {b!r}")
            return
        d = abs(a - b)
        self.max_dev[name] = max(self.max_dev.get(name, 0.0), d)
        if d > tol:
            self.diffs.append(f"{name}: |C++ - Python| = {d:.3g} > {tol:g}")


def tempo_fixtures(quick):
    out = []
    seed = 9100
    for sr in (44100, 48000):
        for bpm in ((128, 174) if quick else (96, 128, 140, 165, 174)):
            for pat in (("break",) if quick else ("four_floor", "two_step", "break", "half_time")):
                seed += 1
                out.append((f"loop-{bpm}-{pat}-{sr}", S.drum_loop(bpm, 4, sr, pat, seed=seed), sr))
        for i, (bpm, pat) in enumerate(((172, "break"), (118, "two_step"), (140, "half_time"))[: 1 if quick else 3]):
            x = S.drum_loop(bpm, 8, sr, pat, swing=0.1, humanise_ms=3.0, seed=9200 + i)
            out.append((f"excerpt-{bpm}-{pat}-{sr}", x[int(0.37 * sr): int(0.37 * sr) + int(4.3 * sr)], sr))
    out += [("noise", S.white_noise(4.0, 44100, 9301), 44100), ("pad", S.progression(2, "minor", 44100), 44100),
            ("silence", np.zeros(3 * 44100), 44100), ("short", S.drum_loop(170, 1, 44100, seed=9302)[:60000], 44100)]
    return out


def key_fixtures(quick):
    out = []
    tonics = (0, 7) if quick else range(12)
    for sr, timbre in ((44100, "square"), (48000, "saw")):
        for mode in ("major", "minor"):
            for t in tonics:
                out.append((f"prog-{K.PITCH_CLASS_NAMES[t]}-{mode}-{timbre}-{sr}",
                            S.progression_varied(t, mode, sr, 9400 + t + 12 * (mode == "minor"), timbre=timbre), sr))
    out += [("drums", S.drum_loop(168, 2, 44100, "break", seed=9501), 44100), ("triad", S.chord([62, 66, 69], 3.0, 44100), 44100),
            ("noise", S.white_noise(3.0, 44100, 9502), 44100), ("silence", np.zeros(3 * 44100), 44100)]
    return out


def octave_fixtures(quick):
    out = []
    for sr in (44100, 48000):
        for timbre in (("saw",) if quick else ("saw", "square", "sine", "reese")):
            for midi in ((33, 57) if quick else (28, 40, 52, 64, 76)):
                f = S.midi_to_hz(midi + 0.07)
                x = (S.reese(f, 0.5, sr) if timbre == "reese" else S.tone(f, 0.5, sr, timbre))[int(0.05 * sr):]
                for tag, g in (("true", f), ("x2", 2 * f), ("half", f / 2)):
                    out.append((f"{timbre}-{midi}-{tag}-{sr}", x, sr, g))
        out.append((f"weak-41.2--20dB-{sr}", S.weak_fundamental_tone(41.2, 0.8, sr, -20.0)[int(0.05 * sr):], sr, 82.4))
        out.append((f"shepard-C-{sr}", S.shepard(0, 0.6, sr)[int(0.05 * sr):], sr, S.midi_to_hz(60)))
    return out


def run(cli, quick=False, out=None, command=""):
    repo = os.path.abspath(os.path.join(HERE, "..", ".."))
    rep = V.Report("Parity of the C++ ports with the Python references (synthetic fixtures)" + (" - quick" if quick else ""),
                   command, V.environment(repo), limitations=[
                       "Parity is agreement between two implementations by the same author, the C++ written from the Python: it is not evidence of correctness.",
                       "Fixtures are synthetic; float32-quantised as C1 delivers PCM.",
                       "Linux sandbox build (GCC, RelWithDebInfo); other compilers or -ffast-math could change the last bits (the project does not use fast-math)."])
    rep.env["cli"] = os.path.relpath(cli, repo) if os.path.isabs(cli) else cli
    maxdev = {}
    t0 = time.time()
    with tempfile.TemporaryDirectory() as tmp:
        def record(tid, method, stim, sr, cmp_or_exc, expected, measured):
            if isinstance(cmp_or_exc, Exception):
                rep.add(V.Record(tid, method, stim, {"sr": sr}, "Python reference on the same float32 input", expected, None,
                                 "-", "see module docstring", "ERROR", reason=f"{type(cmp_or_exc).__name__}: {cmp_or_exc}"))
                return
            for k, v in cmp_or_exc.max_dev.items():
                maxdev[k] = max(maxdev.get(k, 0.0), v)
            rep.add(V.Record(tid, method, stim, {"sr": sr}, "Python reference on the same float32 input", expected, measured,
                             "-", "see module docstring", "PASS" if not cmp_or_exc.diffs else "FAIL",
                             reason="; ".join(cmp_or_exc.diffs[:4])))

        for name, x, sr in tempo_fixtures(quick):
            x32 = np.asarray(x, dtype=np.float32)
            try:
                c = _run_cli(cli, "tempo", x32, sr, tmp)
                p = T.estimate_tempo(x32.astype(np.float64), sr, version=T.V020)
                cmp = Comparison()
                cmp.exact("gate", c["gate"], p.gate)
                cmp.exact("snapped", c["snapped"], bool(p.snapped))
                cmp.exact("loop_beats", c["loop_beats"], p.loop_beats or 0)
                cmp.exact("onsets", c["onsets"], p.onsets)
                cmp.close("bpm", c["bpm"], p.bpm, TOL_BPM)
                cmp.close("unsnapped_bpm", c["unsnapped_bpm"], getattr(p, "unsnapped_bpm", None), TOL_BPM)
                cmp.close("score", c["score"], p.score, TOL_SCORE)
                cmp.close("family_score", c["family_score"], p.family_score, TOL_SCORE)
                cmp.close("seam_correlation", c["seam_correlation"], p.seam_correlation, TOL_SCORE)
                record(f"PARITY-TEMPO-{name}", "tempo/0.2.0 vs tempo/0.2.0-proto", name, sr, cmp,
                       f"{p.gate} {p.bpm}", f"{c['gate']} {c['bpm']}")
            except Exception as exc:
                record(f"PARITY-TEMPO-{name}", "tempo/0.2.0 vs tempo/0.2.0-proto", name, sr, exc, None, None)

        for name, x, sr in key_fixtures(quick):
            x32 = np.asarray(x, dtype=np.float32)
            try:
                c = _run_cli(cli, "key", x32, sr, tmp)
                p = K.detect_key(x32.astype(np.float64), sr, version=K.V020)
                cmp = Comparison()
                cmp.exact("gate", c["gate"], p.gate)
                cmp.exact("key", c["name"], p.name)
                for fld, pv, tol in (("score", p.score, TOL_SCORE), ("margin", p.margin, TOL_SCORE),
                                     ("tuning_cents", p.tuning_cents, TOL_FINE), ("harmonic_ratio", p.harmonic_ratio, TOL_SCORE),
                                     ("harmonic_change", p.harmonic_change, TOL_SCORE)):
                    cmp.close(fld, c[fld], pv, tol)
                if p.candidates and c["candidates"]:
                    cmp.exact("top candidates", [(t, m) for t, m, _ in c["candidates"][:3]], [(t, m) for t, m, _ in p.candidates[:3]])
                record(f"PARITY-KEY-{name}", "key/0.2.0 vs key/0.2.0-proto", name, sr, cmp, f"{p.gate} {p.name}", f"{c['gate']} {c['name']}")
            except Exception as exc:
                record(f"PARITY-KEY-{name}", "key/0.2.0 vs key/0.2.0-proto", name, sr, exc, None, None)

        for name, x, sr, g in octave_fixtures(quick):
            x32 = np.asarray(x, dtype=np.float32)
            try:
                c = _run_cli(cli, "octave", x32, sr, tmp, repr(float(g)))
                p = P.octave_check(x32.astype(np.float64), sr, float(g), version=P.OCT_V020)
                cmp = Comparison()
                cmp.exact("verdict", c["verdict"], p.verdict)
                cmp.exact("shift", c["shift"], p.shift_semitones)
                cmp.exact("partials", c["partials"], p.evidence.get("partials", 0) if p.evidence else 0)
                cmp.exact("octave_stack", c["octave_stack"], bool(p.evidence.get("octave_stack", False)) if p.evidence else False)
                for fld, pv, tol in (("sub_ratio", p.sub_ratio, TOL_SCORE), ("odd_ratio", p.odd_ratio, TOL_SCORE),
                                     ("explained", p.explained, TOL_SCORE),
                                     ("explained_half", (p.evidence or {}).get("explained_half"), TOL_SCORE),
                                     ("explained_double", (p.evidence or {}).get("explained_double"), TOL_SCORE),
                                     ("sub_octave_db", (p.evidence or {}).get("sub_octave_db"), TOL_FINE)):
                    cmp.close(fld, c[fld], pv, tol)
                record(f"PARITY-OCT-{name}", "octave-check/0.2.0 vs octave-check/0.2.0-proto", name, sr, cmp, p.verdict, c["verdict"])
            except Exception as exc:
                record(f"PARITY-OCT-{name}", "octave-check/0.2.0 vs octave-check/0.2.0-proto", name, sr, exc, None, None)

    rep.summaries["parity"] = {"max_abs_deviation": {k: float(f"{v:.3g}") for k, v in sorted(maxdev.items())},
                               "seconds": round(time.time() - t0, 1)}
    if out:
        os.makedirs(out, exist_ok=True)
        with open(os.path.join(out, "parity.json"), "w") as f:
            f.write(rep.to_json())
        with open(os.path.join(out, "parity.md"), "w") as f:
            f.write(markdown(rep))
    return rep


def markdown(rep):
    e = rep.env
    c = rep.counts()
    lines = [f"# {rep.title}", "", "Generated by `prototypes/ai-dsp/port_parity.py`; do not edit by hand.", "",
             f"- Command: `{rep.command}`", f"- Commit: `{e.get('commit')}` (working tree clean: {e.get('working_tree_clean')})",
             f"- Runner: `{e.get('cli')}`; Python {e.get('python')}, NumPy {e.get('numpy')}, SciPy {e.get('scipy')}; {e.get('platform')}", "",
             f"**{c['PASS']} PASS, {c['FAIL']} FAIL, {c['ERROR']} ERROR** of {len(rep.records)} fixtures.", "",
             "Tolerances: categorical fields exact; BPM 1e-6; scores, correlations and ratios 1e-9; tuning cents and dB 1e-6.", "",
             "## Largest deviation observed per quantity", "", "| Quantity | max abs(C++ - Python) |", "|---|---|"]
    for k, v in rep.summaries["parity"]["max_abs_deviation"].items():
        lines.append(f"| {k} | {v:.3g} |")
    bad = [r for r in rep.records if r.verdict != "PASS"]
    lines += ["", "## Fixtures that did not pass", ""]
    lines += ["None."] if not bad else ["| ID | Verdict | Reason |", "|---|---|---|"] + [f"| {r.test_id} | {r.verdict} | {r.reason} |" for r in bad]
    lines += ["", "## Limitations", ""] + [f"- {x}" for x in rep.limitations] + [""]
    return "\n".join(lines)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--cli", required=True, help="path of the built sv_ai_dsp_cli")
    ap.add_argument("--out")
    ap.add_argument("--quick", action="store_true")
    a = ap.parse_args()
    cmd = "python " + " ".join(shlex.quote(x) for x in [os.path.relpath(sys.argv[0])] + sys.argv[1:])
    rep = run(a.cli, a.quick, a.out, cmd)
    print(rep.counts(), rep.summaries["parity"])
    for r in rep.records:
        if r.verdict != "PASS":
            print("NOT PASSED:", r.test_id, r.verdict, r.reason)
    sys.exit(0 if all(r.verdict == "PASS" for r in rep.records) and rep.records else 1)


if __name__ == "__main__":
    main()
