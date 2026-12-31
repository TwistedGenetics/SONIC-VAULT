"""Review 10, decision 6: the filter's slow silence is a decay of its state inside the render's length, never extra audio. Criteria, written before the first run:
  L  the result has exactly the source's frames, for every setting and sound           N  nothing is not finite
  Q  digital silence in gives exact 0, also when it follows loud sound for longer than the bound of SPEC-SVF-1 section 12 (that part: measure.py, F7)
  C  renderAudio takes at most 1.5 times as long for silence after sound, and for a source of tiny numbers after sound, as for noise (the limit of F9)
What is left at the end of 10 s is reported. The times are of this machine and offline; they say nothing about a real-time version.
    quiet.py SV_EFFECT_TOOL"""
import math, os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from tool import Tool, Table, filt, shaper
tool = Tool(sys.argv[1]); T = Table(); rng = np.random.default_rng(7010); db = lambda v: 20 * math.log10(v) if v > 0 else -math.inf
length = finite = silent = 0; worst = (0, ""); left = []
for fs in (44100, 96000, 192000):
    n = 10 * fs; noise = rng.uniform(-1, 1, n).astype(np.float32); after = noise.copy(); after[fs:] = 0; small = noise.copy(); small[fs:] = (rng.uniform(.1, 1, n - fs) * 2.0 ** -127).astype(np.float32)
    for name, e in [(f"{s} {fc} Hz r {r} {sl}", filt(s, fc, r, sl)) for s in ("lowpass", "highpass", "bandpass", "notch") for fc in (20, 1000) for r in (0, 1) for sl in (12, 24)] + [(f"shaper {a} {s} p {p}", shaper(a, s, p)) for a, s in ((12, 12), (-12, -12)) for p in (0, 1)] + [("no effect", "none")]:
        took = {}
        for kind, x in (("noise", noise), ("silence after noise", after), ("tiny numbers after noise", small)):
            x.tofile(tool.a); t, out, src = (float(v) for v in tool.ask(f"cost {fs} 1 {tool.a} {e}")); took[kind] = t; length += out != src
            if kind != "noise" and e != "none":
                y = tool.render(e, x, fs)[0]; finite += not np.isfinite(y).all(); length += len(y) != n
                if kind == "silence after noise" and name.startswith(("lowpass", "highpass", "bandpass", "notch")): left.append((np.abs(y[-fs // 10:]).max(), f"{name} at {fs}"))
        if e != "none":
            r = max(took["silence after noise"], took["tiny numbers after noise"]) / took["noise"]; worst = max(worst, (r, f"{name} at {fs}")); silent += bool(tool.render(e, np.zeros(fs, np.float32), fs).any())
            if fs == 44100 and (name.startswith("shaper 12") or name in ("lowpass 20 Hz r 1 24", "lowpass 1000 Hz r 0 12")): T.report("time", f"{name}, 10 s at {fs}, one channel: noise {took['noise'] * 1000:.0f} ms, silence after it {took['silence after noise'] * 1000:.0f}, tiny numbers after it {took['tiny numbers after noise'] * 1000:.0f}")
        elif fs == 44100: T.report("time", f"no effect: noise {took['noise'] * 1000:.0f} ms, silence after it {took['silence after noise'] * 1000:.0f}, tiny numbers {took['tiny numbers after noise'] * 1000:.0f}")
T.verdict("L length", length == 0, f"{length} results of another length than the source"); T.verdict("N finite", finite == 0, f"{finite} results with something not finite"); T.verdict("Q silence", silent == 0, f"{silent} settings give anything but 0 for silence")
T.verdict("C time", worst[0] <= 1.5, f"at most {worst[0]:.2f} of the time for noise (limit 1.5): {worst[1]}")
left.sort(reverse=True); T.report("left", "9 s after full-scale noise, highest value in the last 0.1 s: " + "; ".join(f"{w} {db(v):.0f} dBFS" for v, w in left[:4]) + f"; exact 0 in {sum(v == 0 for v, _ in left)} of {len(left)}")
print(f"{len(T.failed)} FAIL", *T.failed); sys.exit(bool(T.failed))
