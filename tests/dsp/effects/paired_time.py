"""Review 11, section 5: the time offline of silence and of tiny numbers against noise, in pairs. The rule is docs/research/editor/D71-D-TIME-RULE.md, committed before
the first run, and this does what it says and nothing else.
    paired_time.py SV_EFFECT_TOOL RAW_FILE      the run, once
    paired_time.py SV_EFFECT_TOOL --check       short sounds, one round: does it work; prints no ratio"""
import os, sys, time
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from tool import Tool, filt, shaper
LIMIT, ROUNDS, QUIET, IDLE = 1.5, 15, 1.10, 0.95
check = sys.argv[2] == "--check"; seconds, rounds = (0.2, 1) if check else (10, ROUNDS)
def stat():
    v = [int(x) for x in open("/proc/stat").readline().split()[1:9]]; return v[3] + v[4], v[7], sum(v)      # idle and waiting, stolen, all
if not check:
    a = stat(); time.sleep(5); b = stat(); idle = (b[0] - a[0]) / (b[2] - a[2]); print(f"before: {idle:.1%} idle over 5 s, load {os.getloadavg()}")
    if idle < IDLE: print("NOT STARTED: the machine is not quiet"); sys.exit(2)
tool = Tool(sys.argv[1]); rng = np.random.default_rng(7111)
cases = [(f"{s} {fc} Hz r {r} {sl}", filt(s, fc, r, sl)) for s in ("lowpass", "highpass", "bandpass", "notch") for fc in (20, 1000) for r in (0, 1) for sl in (12, 24)] \
      + [(f"shaper {a} {s} p {p}", shaper(a, s, p)) for a, s in ((12, 12), (-12, -12)) for p in (0, 1)] + [("no effect", "none")]
raw = None if check else open(sys.argv[2], "x"); kinds = ("noise", "silence", "tiny"); judged, control, single, noise_time, all_wall, all_cpu = [], [], [], {}, 0, 0
if raw: raw.write("rate;case;sound;wall seconds of rounds 1 to 15;processor seconds of rounds 1 to 15\n")
start = stat()
for fs in (44100, 96000, 192000):
    n, one = int(seconds * fs), int(seconds * fs) // 10
    noise = rng.uniform(-1, 1, n).astype(np.float32); silence = noise.copy(); silence[one:] = 0; tiny = noise.copy(); tiny[one:] = (rng.uniform(.1, 1, n - one) * 2.0 ** -127).astype(np.float32)
    files = []
    for k, x in zip(kinds, (noise, silence, tiny)): files.append(os.path.join(tool.dir.name, f"{k}{fs}")); x.tofile(files[-1])
    for name, effect in cases:
        v = np.array([float(x) for x in tool.ask(f"pairs {fs} 1 {rounds} {' '.join(files)} {effect}")]).reshape(3, 2, rounds)          # sound, wall or processor, round
        assert (v > 0).all()
        if check: continue
        all_wall += v[:, 0].sum(); all_cpu += v[:, 1].sum(); noise_time.setdefault(fs, []).append(np.median(v[0, 1]))
        for i, k in enumerate(kinds): raw.write(f"{fs};{name};{k};" + ";".join(" ".join(f"{t:.6f}" for t in v[i, c]) for c in (0, 1)) + "\n")
        raw.flush()
        for i in (1, 2):
            for c, clock in enumerate(("wall", "processor")):
                q = v[i, c] / v[0, c]; where = f"{name} at {fs}, {kinds[i]}, {clock}"; (control if effect == "none" else judged).append((np.median(q), where))
                single += [(t, effect == "none", f"{where}, round {r + 1}: {v[i, c, r] * 1000:.1f} ms against {v[0, c, r] * 1000:.1f}") for r, t in enumerate(q)]
if check: print(f"--check: {3 * len(cases)} cases answered with {rounds} round"); sys.exit(0)
end = stat(); ratio = all_wall / all_cpu; bad = [j for j in judged if j[0] > LIMIT]; judged.sort(reverse=True); control.sort(reverse=True)
over = sorted((s for s in single if s[0] > LIMIT), reverse=True)
print(f"judged {len(judged)} middles of {ROUNDS} pairs: {len(bad)} above {LIMIT}; the largest:"); [print(f"  {m:.3f}  {w}") for m, w in judged[:6]]
for clock in ("wall", "processor"): print(f"  {clock}: middle of the middles {np.median([m for m, w in judged if w.endswith(clock)]):.3f}")
print("control, no effect (not judged), the largest:"); [print(f"  {m:.3f}  {w}") for m, w in control[:4]]
print(f"outliers, single pairs above {LIMIT}, none removed: {sum(not s[1] for s in over)} of {sum(not s[1] for s in single)} with an effect, {sum(s[1] for s in over)} of {sum(s[1] for s in single)} without"); [print(f"  {t:.2f}  {w}") for t, _, w in over[:10]]
print("processor time for 10 s of noise, middle, ms: " + ", ".join(f"{fs}: {min(t) * 1000:.0f} to {max(t) * 1000:.0f}" for fs, t in noise_time.items()))
quiet = ratio <= QUIET; print(f"the machine: wall / processor time {ratio:.3f} (limit {QUIET}), stolen {(end[1] - start[1]) / (end[2] - start[2]):.2%}: {'quiet' if quiet else 'NOT quiet'}")
verdict = "FAIL" if bad else "PASS" if quiet else "INCONCLUSIVE"; print(f"PAIRED TIME: {verdict}. The 1.58 of D-70 stays FAIL."); sys.exit(verdict != "PASS")
