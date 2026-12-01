#!/usr/bin/env python3
"""Independent NumPy reference for sv_render 0.1.0 (Stream C).

Implements the stage definitions written in docs/research/editor/ARCHITECTURE.md and
modules/sv_dsp/include/sv/dsp/Fades.h from the text, with NumPy's own sin/exp/power (not the C++
deterministic maths), and writes the expected WAV bytes' SHA-256 for each case. The C++ test renders
the same integer source and compares output hashes, sample values, loop points and clip counts.

Sources are integer 16-bit signals, generated identically here and in EditorTestSupport.h, so the
decoded input (v / 32768 in float32) is exact on both sides.

Usage: python3 tests/streams/editor/tools/make_render_reference.py
"""
from __future__ import annotations

import hashlib
import json
import struct
import sys
from pathlib import Path

import numpy as np

DATA = Path(__file__).resolve().parents[1] / "data"


def integer_signal(kind: str, frames: int, channels: int, param: int) -> np.ndarray:
    out = np.zeros((frames, channels), dtype=np.int64)
    for c in range(channels):
        x = param + c
        for n in range(frames):
            if kind == "lcg":
                x = (1103515245 * x + 12345) % 2147483648
                s = (x >> 15) - 32768
            elif kind == "ramp":
                s = ((n * param + c * 7919) % 65535) - 32767
            elif kind == "pulse":
                a = (30000 if n % param < param // 4 else -20000) * (c + 1)
                s = a // channels if a >= 0 else -((-a) // channels)   # C++ integer division truncates
            else:
                raise ValueError(kind)
            out[n, c] = max(-32767, min(32767, s))
    return out


def curve(name: str, shape: float, x: np.ndarray) -> np.ndarray:
    x = np.clip(x, 0.0, 1.0)
    if name == "linear":
        return x
    if name == "equal_power":
        return np.sin(np.pi / 2 * x)
    if name == "s_curve":
        return np.sin(np.pi / 2 * x) ** 2
    k = 5.0 * 4.0 ** max(-1.0, min(1.0, shape))
    expo = lambda t: (np.exp(k * t) - 1.0) / (np.exp(k) - 1.0)
    if name == "exponential":
        return expo(x)
    if name == "logarithmic":
        return 1.0 - expo(1.0 - x)
    raise ValueError(name)


def render(src: np.ndarray, case: dict) -> tuple[np.ndarray, list | None]:
    frames = src.shape[0]
    p = case["recipe"]
    start, end = p.get("start", 0), p.get("end", frames)
    x = (src.astype(np.float32) / np.float32(32768.0)).astype(np.float64)   # the decoder's float32, then float64
    y = x[start:end].copy()
    if p.get("reverse", False):
        y = y[::-1].copy()
    n = y.shape[0]
    loop = None
    if p.get("loop"):
        s, e = p["loop"]
        loop = [end - e, end - s] if p.get("reverse", False) else [s - start, e - start]
    if p.get("fade_in"):
        N, name, shape = p["fade_in"]
        k = np.arange(min(N, n))
        y[k] *= curve(name, shape, k / N)[:, None]
    if p.get("fade_out"):
        N, name, shape = p["fade_out"]
        k = np.arange(min(N, n))
        y[n - 1 - k] *= curve(name, shape, k / N)[:, None]
    g = p.get("gain_db", 0.0)
    if g != 0:
        y *= 10.0 ** (g / 20.0)
    if p.get("normalise_peak") is not None:
        peak = np.abs(y).max()
        if peak > 0:
            y *= (10.0 ** (p["normalise_peak"] / 20.0)) / peak
    return y, loop


def wav_bytes(y: np.ndarray, rate: int, bits: int, is_float: bool) -> tuple[bytes, int, int]:
    frames, ch = y.shape
    clipped = overs = 0
    if is_float:
        overs = int(np.count_nonzero(np.abs(y) > 1.0))
        data = y.astype("<f4").tobytes()
    else:
        scale = 2.0 ** (bits - 1)
        q = np.rint(y * scale)
        clipped = int(np.count_nonzero(q > scale - 1) + np.count_nonzero(q < -scale))
        q = np.clip(q, -scale, scale - 1).astype(np.int64)
        u = (q & ((1 << bits) - 1)).astype(np.uint64).reshape(-1)
        data = b"".join(int(v).to_bytes(bits // 8, "little") for v in u)
    nbytes = bits // 8
    fmt = struct.pack("<HHIIHH", 3 if is_float else 1, ch, rate, rate * ch * nbytes, ch * nbytes, bits)
    chunks = b"fmt " + struct.pack("<I", len(fmt) + (2 if is_float else 0)) + fmt + (struct.pack("<H", 0) if is_float else b"")
    if is_float:
        chunks += b"fact" + struct.pack("<II", 4, frames)
    chunks += b"data" + struct.pack("<I", len(data)) + data + (b"\0" if len(data) % 2 else b"")
    return b"RIFF" + struct.pack("<I", 4 + len(chunks)) + b"WAVE" + chunks, clipped, overs


def sample_list(y: np.ndarray, bits: int, is_float: bool, idx) -> list:
    out = []
    for i in idx:
        row = []
        for v in y[i]:
            if is_float:
                row.append(float(np.float32(v)))
            else:
                scale = 2.0 ** (bits - 1)
                row.append(int(np.clip(np.rint(v * scale), -scale, scale - 1)))
        out.append(row)
    return out


CASES = [
    {"name": "identity, 16-bit stereo", "signal": ["lcg", 2, 20000, 7], "rate": 44100, "recipe": {}, "bits": 16, "float": False},
    {"name": "trim, 24-bit mono", "signal": ["ramp", 1, 20000, 97], "rate": 44100, "recipe": {"start": 1000, "end": 15000}, "bits": 24, "float": False},
    {"name": "crop and reverse, 24-bit stereo", "signal": ["lcg", 2, 12000, 11], "rate": 48000,
     "recipe": {"start": 2500, "end": 9001, "reverse": True}, "bits": 24, "float": False},
    {"name": "linear fades, 16-bit", "signal": ["lcg", 2, 10000, 3], "rate": 44100,
     "recipe": {"fade_in": [2000, "linear", 0.0], "fade_out": [3000, "linear", 0.0]}, "bits": 16, "float": False},
    {"name": "equal-power fades, 24-bit", "signal": ["lcg", 1, 10000, 5], "rate": 44100,
     "recipe": {"fade_in": [1234, "equal_power", 0.0], "fade_out": [4321, "equal_power", 0.0]}, "bits": 24, "float": False},
    {"name": "s-curve fades, float", "signal": ["ramp", 2, 9000, 131], "rate": 44100,
     "recipe": {"fade_in": [999, "s_curve", 0.0], "fade_out": [1001, "s_curve", 0.0]}, "bits": 32, "float": True},
    {"name": "exponential fade-in (shape 0.4), 24-bit", "signal": ["lcg", 2, 8000, 17], "rate": 44100,
     "recipe": {"fade_in": [2205, "exponential", 0.4], "fade_out": [441, "equal_power", 0.0]}, "bits": 24, "float": False},
    {"name": "logarithmic fade-out (shape -1), 24-bit", "signal": ["lcg", 1, 8000, 19], "rate": 44100,
     "recipe": {"fade_out": [3000, "logarithmic", -1.0], "fade_in": [500, "exponential", 1.0]}, "bits": 24, "float": False},
    {"name": "overlapping fades, 24-bit", "signal": ["lcg", 2, 10000, 23], "rate": 44100,
     "recipe": {"fade_in": [8000, "linear", 0.0], "fade_out": [8000, "s_curve", 0.0]}, "bits": 24, "float": False},
    {"name": "gain -6.02 dB, 24-bit", "signal": ["lcg", 2, 6000, 29], "rate": 44100, "recipe": {"gain_db": -6.02}, "bits": 24, "float": False},
    {"name": "gain +12 dB clips, 16-bit", "signal": ["lcg", 1, 6000, 31], "rate": 44100, "recipe": {"gain_db": 12.0}, "bits": 16, "float": False},
    {"name": "gain +6 dB overs kept, float", "signal": ["lcg", 2, 6000, 37], "rate": 44100, "recipe": {"gain_db": 6.0}, "bits": 32, "float": True},
    {"name": "peak normalise -0.3 dBFS after -20 dB gain, 24-bit", "signal": ["lcg", 2, 7000, 41], "rate": 44100,
     "recipe": {"gain_db": -20.0, "normalise_peak": -0.3}, "bits": 24, "float": False},
    {"name": "peak normalise 0 dBFS, 32-bit integer", "signal": ["pulse", 2, 5000, 400], "rate": 44100,
     "recipe": {"normalise_peak": 0.0}, "bits": 32, "float": False},
    {"name": "everything: region, reverse, loop, fades, gain, normalise, float", "signal": ["lcg", 2, 30000, 43], "rate": 48000,
     "recipe": {"start": 3000, "end": 27000, "reverse": True, "loop": [6000, 20000], "fade_in": [2400, "exponential", 0.4],
                "fade_out": [4800, "logarithmic", 0.25], "gain_db": 3.5, "normalise_peak": -1.0}, "bits": 32, "float": True},
    {"name": "loop points mapped forward, 24-bit", "signal": ["ramp", 1, 9000, 61], "rate": 44100,
     "recipe": {"start": 1000, "end": 8000, "loop": [2000, 7000]}, "bits": 24, "float": False},
]


def main() -> int:
    DATA.mkdir(parents=True, exist_ok=True)
    out = []
    for case in CASES:
        kind, ch, frames, param = case["signal"]
        src = integer_signal(kind, frames, ch, param)
        y, loop = render(src, case)
        b, clipped, overs = wav_bytes(y, case["rate"], case["bits"], case["float"])
        n = y.shape[0]
        idx = sorted(set([0, 1, 2, n // 3, n // 2, n - 3, n - 2, n - 1]))
        out.append(dict(case, expected={"sha256": hashlib.sha256(b).hexdigest(), "bytes": len(b), "frames": n, "loop": loop,
                                        "clipped": clipped, "overs": overs, "sample_index": idx,
                                        "samples": sample_list(y, case["bits"], case["float"], idx)}))
    meta = {"generator": "tests/streams/editor/tools/make_render_reference.py", "python": sys.version.split()[0], "numpy": np.__version__}
    (DATA / "render_reference.json").write_text(json.dumps({"meta": meta, "cases": out}, indent=1) + "\n", encoding="utf-8")
    print(f"{len(out)} render cases")
    return 0


if __name__ == "__main__":
    sys.exit(main())
