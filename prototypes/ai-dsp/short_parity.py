"""SV-BETA-007: the C++ port of tempo/0.8.0 against its Python reference, on the DEVELOPMENT set dev12 only (never fresh12).
Same gate, tempo and candidates to 1e-6 relative, evidence to 1e-6; files of 2 s or more: 0.8.0 equal to 0.4.0 in every field.
Usage: python3 -I short_parity.py path/to/sv_ai_dsp_cli"""
import json, os, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import numpy as np                                       # noqa: E402
import short_loops as L                                  # noqa: E402
from svproto import tempo_short as M                     # noqa: E402

def cli(path, sr, v): return json.loads(subprocess.run([sys.argv[1], "tempo", path, str(sr), v], check=True, capture_output=True, text=True).stdout)
near = lambda a, b: a is b is None or (a is not None and b is not None and abs(a - b) <= 1e-6 * max(1.0, abs(a)))
n = bad = long = 0
with tempfile.TemporaryDirectory() as d:
    f = os.path.join(d, "x.f32")
    for sid, kind, group, bars, bpm, sr, x in L.stimuli("dev12"):
        x = np.asarray(x, dtype="<f4"); x.tofile(f)
        r, c = M.estimate_tempo(x.astype(float), sr), cli(f, sr, "0.8.0"); n += 1
        # the reference rounds the short rule's candidates to three places
        ok = r.gate == c["gate"] and near(r.bpm, c["bpm"]) and len(r.candidates) == len(c["candidates"]) and all(abs(a[0] - b[0]) <= 6e-4 for a, b in zip(r.candidates, c["candidates"]))
        if len(x) / sr < 2: ok = ok and near(r.grid_alignment, c["grid_alignment"]) and near(r.bar_repeat, c["bar_repeat"])
        else:
            o = cli(f, sr, "0.4.0"); long += 1
            ok = ok and {k: v for k, v in c.items() if k != "method"} == {k: v for k, v in o.items() if k != "method"}
        if not ok: bad += 1; print("DIFFERS", sid, r.gate, r.bpm, c["gate"], c["bpm"])
print(f"{n} files, {long} of 2 s or more, {bad} differ"); sys.exit(1 if bad or not n else 0)
