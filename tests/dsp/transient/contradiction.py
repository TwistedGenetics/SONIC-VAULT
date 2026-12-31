"""Why 48 of 672 runs fail "no result between 0 and 2^-126" on the separate sounds, and whether ANY shaper could pass it (D-74, Review 13 ruling 7).
    contradiction.py [SV_EFFECT_TOOL]     without the tool: the independent reference instead of the product
Two rules are taken as they were written:
  W  SPEC-TRANSIENT-1, addendum 1: on the separate sounds no result lies between 0 and 2^-126 (in magnitude)
  S  Reviews 10 and 11 (addenda 2 and 3): a tiny value of the source is not set to 0; at 0 dB nothing is touched
A gain is at most 12 dB (T3). So a source value v with 0 < |v| < 2^-126 / 10^(12/20) gives 0 (breaks S) or a tiny result (breaks W), whatever the method is.
A value between that and 2^-126 could be lifted over the border by a gain above 0 dB, but not with attack and sustain both at -12, and S leaves it alone at 0 dB.
It judges the rules, not the product: exit 1 only when a number below is not as explained."""
import os, sys; sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'effects'))
import numpy as np
from tool import Tool, shaper, load
F = load("fixtures", "fixtures.py"); R = load("r", "..", "transient", "reference.py"); LEAST = 2.0 ** -126; REACH = LEAST / 10 ** .6
tool = Tool(sys.argv[1]) if len(sys.argv) > 1 else None; print("measured on", "the product" if tool else "the reference"); tiny = lambda v: (v != 0) & (np.abs(v) < LEAST); odd = 0; failing = 0; runs = 0
def out(x, fs, a, s, p):
    y, g = R.apply(x, fs, a, s, p); return (tool.render(shaper(a, s, p), x, fs) if tool else y), g
for name, (fs, x, drawn, hits) in F.make().items():
    src = x.astype(float); own = tiny(src); bad = 0; gains = 0.0; new = 0; changed = 0; count = set()
    for p in (0, .5, 1):
        for a, s in ((12, 12), (12, -12), (-12, 12), (-12, -12)):
            y, g = out(x, fs, a, s, p); t = tiny(y); runs += 1; bad += bool(t.any()); new += int((t & ~own).sum()); changed += int((t & (y != src)).sum()); count.add(int(t.sum()))
            if own.any(): gains = max(gains, np.abs(g[own.any(0)]).max())
    failing += bad; odd += new + changed + (bad not in (0, 12)) + bool(bad and not own.any())
    if own.any():
        v = np.abs(src[own]); at = np.flatnonzero(own.any(0)); d = drawn[0]; h = hits[0]; none = int((v < REACH).sum())
        print(f"{name}: {fs} Hz, tone {d['tone']:.0f} Hz, decay {d['decay_ms']:.2f} ms, level {d['level']:.3f}; {bad} of 12 runs fail. Tiny values in the SOURCE: {len(v)}, frames {at[0]} to {at[-1]} ({(at[0]-h)/fs*1000:.0f} to {(at[-1]-h)/fs*1000:.0f} ms after the hit), "
              f"2^{np.log2(v.min()):.1f} to 2^{np.log2(v.max()):.1f}. Tiny results per run {sorted(count)}, new {new}, changed {changed}; largest gain there {gains:g} dB. {none} of them stay tiny under any gain up to 12 dB, all {len(v)} under any gain up to 0 dB")
print(f"{failing} of {runs} runs have a tiny result; every one is a value of the source, unchanged: {odd == 0}")
print("the smallest contradiction: one channel, ONE frame, x = 2^-130, attack 12")
for by in (-12, 0, 12): v = 2.0 ** -130 * 10 ** (by / 20); print(f"   gain {by:+d} dB: 2^{np.log2(v):.2f}, still under 2^-126: rule W broken")
print("   result 0: rule S broken (and T9, 'a sound that stays under -60 dBFS is bit-identical')")
y, _ = out(np.array([[2.0 ** -130]], np.float32), 44100, 12, 0, .5); print(f"   what comes out: {'the source, bit for bit' if y[0, 0] == 2.0 ** -130 else repr(y)}"); odd += y[0, 0] != 2.0 ** -130
sys.exit(bool(odd))
