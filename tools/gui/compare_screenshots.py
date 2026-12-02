#!/usr/bin/env python3
"""Compare rendered screenshots with approved baselines (ADR-0008).

usage: compare_screenshots.py BASELINE_DIR RENDERED_DIR [--report FILE]
Status per image: PASS, FAIL (differs beyond tolerance) or ERROR (baseline or rendering missing).
Missing data is ERROR, never PASS (DSP-Lab rule). Exit code 0 only if every image passes.
Tolerance: mean absolute channel difference <= 1.5 and at most 0.5 % of pixels differing by more
than 48 in any channel (absorbs font-rasteriser differences, not layout or colour changes).
"""
import json, sys
from pathlib import Path
from PIL import Image, ImageChops

def compare(a, b):
    if a.size != b.size:
        return None, None, f"size {b.size} != baseline {a.size}"
    diff = ImageChops.difference(a.convert("RGB"), b.convert("RGB"))
    hist = diff.histogram()
    total = a.size[0] * a.size[1]
    mean = sum(i * n for c in range(3) for i, n in enumerate(hist[c * 256:(c + 1) * 256])) / (3 * total)
    r, g, b = diff.split()
    worst = ImageChops.lighter(ImageChops.lighter(r, g), b).histogram()   # per-pixel max channel difference
    big = sum(worst[49:]) / total * 100
    return mean, big, ""

def main():
    base, rendered = Path(sys.argv[1]), Path(sys.argv[2])
    report = sys.argv[sys.argv.index("--report") + 1] if "--report" in sys.argv else None
    names = sorted({p.name for p in base.glob("*.png")} | {p.name for p in rendered.glob("*.png")})
    results, ok = [], bool(names)
    for n in names:
        b, r = base / n, rendered / n
        if not b.exists() or not r.exists():
            status, detail, mean, big = "ERROR", "missing baseline" if not b.exists() else "not rendered", None, None
        else:
            mean, big, detail = compare(Image.open(b), Image.open(r))
            status = "FAIL" if mean is None or mean > 1.5 or big > 0.5 else "PASS"
        ok = ok and status == "PASS"
        results.append({"image": n, "status": status, "mean_abs_diff": mean, "pct_pixels_over_48": big, "detail": detail})
        print(f"{status:5} {n:28} mean {mean if mean is not None else '-':>8} big% {big if big is not None else '-':>8} {detail}")
    if not names:
        print("ERROR no images found")
    if report:
        Path(report).write_text(json.dumps({"ok": ok, "results": results}, indent=2) + "\n")
    sys.exit(0 if ok else 1)

if __name__ == "__main__":
    main()
