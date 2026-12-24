#!/usr/bin/env python3
"""Review 05 section 3, step 2: the files exported and dragged out at 0, 100 and 200 % against their source file, by middle and side, without any
code of the app.   measure_exports.py OUT LIBRARY [--json FILE]
Criteria for 32-bit float (the review's): 0 %: L-R at most 1e-6 of full scale; 100 %: every sample the source's; 200 %: S/S0 = 2 within 0.01 dB with
S0 not zero; the middle within 1e-6. For integer files the app adds TPDF dither (the difference of two uniform values, under 1 step) and rounds
(half a step), apart in each channel: a channel is off by less than 1.5 steps, so the middle and the side too, and L-R by less than 3."""
import hashlib, json, struct, sys
from pathlib import Path
import numpy as np
out, lib = Path(sys.argv[1]), Path(sys.argv[2]); rows, bad = [], 0
def load(p):
    b = p.read_bytes(); at = 12; fmt = None
    assert b[:4] == b"RIFF" and b[8:12] == b"WAVE"
    while at + 8 <= len(b):
        k, size = b[at:at + 4], struct.unpack("<I", b[at + 4:at + 8])[0]; d = b[at + 8:at + 8 + size]
        if k == b"fmt ":
            tag, ch, rate, _, _, bits = struct.unpack("<HHIIHH", d[:16]); tag = struct.unpack("<H", d[24:26])[0] if tag == 0xFFFE else tag; fmt = (tag, ch, rate, bits)
        if k == b"data": raw = d
        at += 8 + size + (size & 1)
    tag, ch, rate, bits = fmt
    if tag == 3: x = np.frombuffer(raw, "<f4").astype(np.float64)
    elif bits == 24: q = np.frombuffer(raw, np.uint8).reshape(-1, 3).astype(np.int32); x = ((q[:, 0] | q[:, 1] << 8 | q[:, 2] << 16) << 8 >> 8) / 2.0 ** 23
    else: x = np.frombuffer(raw, f"<i{bits // 8}") / 2.0 ** (bits - 1)
    return rate, bits, tag == 3, x.reshape(-1, ch)
rms = lambda x: float(np.sqrt(np.mean(x ** 2))); sha = lambda p: hashlib.sha256(p.read_bytes()).hexdigest()
def note(ok, name, text): global bad; bad += not ok; print("PASS" if ok else "FAIL", f"{name}: {text}")
for l in (out / "exports.tsv").read_text().splitlines():
    name, file, w, kind, recipe = l.split("\t"); w = int(w); rate0, _, _, a = load(lib / file); rate, bits, isfloat, b = load(out / "exp" / name)
    if a.shape != b.shape or rate != rate0: note(False, name, f"{b.shape} at {rate} Hz, the source {a.shape} at {rate0}"); continue
    step = 0 if isfloat else 2.0 ** (1 - bits); one, two = (1e-6, 1e-6) if isfloat else (1.5 * step, 3 * step)
    m0, s0, m, s = (a[:, 0] + a[:, 1]) / 2, (a[:, 0] - a[:, 1]) / 2, (b[:, 0] + b[:, 1]) / 2, (b[:, 0] - b[:, 1]) / 2
    r = dict(name=name, width=w, format=("float" if isfloat else "int") + str(bits), source_sha256=sha(lib / file), file_sha256=sha(out / "exp" / name), recipe=recipe, S0_rms=rms(s0), middle_max=float(np.max(np.abs(m - m0))),
             LR_max=float(np.max(np.abs(b[:, 0] - b[:, 1]))), side_max=float(np.max(np.abs(s - s0 * w / 100))), side_db=(20 * np.log10(rms(s) / rms(s0)) if rms(s) > 0 else None), peak=float(np.max(np.abs(b))), same_as_source=bool(np.array_equal(a, b))); rows.append(r)
    note(r["S0_rms"] > 0.01 and r["peak"] < 1, name, f"{r['format']}, source side {r['S0_rms']:.4f} rms, peak {r['peak']:.4f}: nothing clips"); note(r["middle_max"] <= one, name, f"the middle is the source's: largest difference {r['middle_max']:.2e} (limit {one:.2e})")
    if w == 0: note(r["LR_max"] <= two, name, f"0 %: left minus right at most {r['LR_max']:.2e} (limit {two:.2e})")
    if w == 100: note(r["same_as_source"] if isfloat else r["side_max"] <= one, name, f"100 %: {'every sample is the source’s' if r['same_as_source'] else 'the samples are not all the same'}; side differs by {r['side_max']:.2e}")
    if w == 200: note(abs(r["side_db"] - 20 * np.log10(2)) <= 0.01 and r["side_max"] <= one, name, f"200 %: S/S0 = {r['side_db']:+.5f} dB (expected {20 * np.log10(2):+.5f}); largest difference {r['side_max']:.2e}")
if "--json" in sys.argv: Path(sys.argv[sys.argv.index("--json") + 1]).write_text(json.dumps(rows, indent=1) + "\n")
print(f"{len(rows)} files, {bad} checks FAIL"); sys.exit(1 if bad or len(rows) != 24 else 0)
