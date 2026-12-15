#!/usr/bin/env python3
"""Side-by-side comparisons of the editor's GUI components with the approved mockups (D-34, D-36).

Each image puts the crop of the mockup PNG (design/editor at 7bb705f) on the left and the JUCE render
(sv_editor_gui_gallery) on the right, at 1x and at 2x, with labels. The crop boxes are the elements'
CSS boxes in the mockups (measured with Playwright from the mockup HTML; listed below). Output goes to a
comparison folder; screenshot baselines are never touched.

Usage: gui_compare.py MOCKUP_DIR RENDER_DIR OUT_DIR [--window WINDOW_OUT_DIR]
  MOCKUP_DIR holds variant-a-studio.png, variant-a-studio@2x.png, variant-b-modular.png, ... (from git
  show 7bb705f:design/editor/...); RENDER_DIR is the gallery's output.
  --window: also the variant A window (D-42): the whole window at 1680 x 1050 and 3360 x 2100 beside the
  mockup, crops of each area at 2x, and a difference image at 1x (|mockup - implementation| x 4).
"""
from __future__ import annotations

import math
import sys
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFont

# component: (mockup variant, x, y, w, h) in CSS pixels; the render is the same size
BOXES = {
    "waveform": ("variant-a-studio", 312.0, 246.0, 950.0, 424.0),
    "keyboard": ("variant-a-studio", 608.0, 985.5 - 12, 652.0, 54.5 + 12),
    "knob": ("variant-b-modular", 240.36, 635.0, 68.53, 92.98),
    "module-header": ("variant-a-studio", 1288.0, 325.1, 380.0, 34.0),
    "segmented": ("variant-a-studio", 312.0, 107.0, 207.5, 34.0),
    "chip": ("variant-b-modular", 716.1, 53.0, 143.0, 28.0),
    "transport": ("variant-a-studio", 314.0, 953.0, 264.0, 80.0),
    "history": ("variant-a-studio", 14.0, 142.1, 270.0, 308.0),
    "versions": ("variant-a-studio", 14.0, 490.2, 270.0, 85.0),
    "wav-tile": ("variant-a-studio", 14.0, 970.0, 270.0, 68.0),
    "midi-line": ("variant-a-studio", 834.9, 909.2, 255.2, 19.5),
}


def crop(img: Image.Image, box, scale: int) -> Image.Image:
    _, x, y, w, h = box
    return img.crop((math.floor(x * scale), math.floor(y * scale), math.floor(x * scale) + round(w * scale), math.floor(y * scale) + round(h * scale)))


def side_by_side(a: Image.Image, b: Image.Image, title: str) -> Image.Image:
    pad, head = 16, 40
    out = Image.new("RGB", (a.width + b.width + 3 * pad, max(a.height, b.height) + head + pad), (40, 43, 50))
    out.paste(a, (pad, head))
    out.paste(b, (a.width + 2 * pad, head))
    d = ImageDraw.Draw(out)
    try:
        f = ImageFont.truetype("DejaVuSans.ttf", 16)
    except OSError:
        f = ImageFont.load_default()
    d.text((pad, 10), f"{title}: approved mockup (left) | JUCE implementation (right)", fill=(243, 245, 248), font=f)
    return out


# areas of the variant A window for the crops (CSS px)
WINDOW_CROPS = {
    "toolbar": (0, 0, 1680, 100),
    "left-history": (0, 100, 298, 528),
    "left-new-variation": (0, 626, 298, 424),
    "centre-head-overview-ruler": (300, 100, 974, 146),
    "centre-waveform": (300, 246, 974, 424),
    "centre-strip-zoom": (300, 670, 974, 222),
    "rack-stages-pitch": (1276, 100, 404, 402),
    "rack-time-effects": (1276, 500, 404, 404),
    "rack-later-stages": (1276, 900, 404, 150),
    "dock": (300, 894, 974, 156),
}


def window(mock: Path, rend: Path, out: Path) -> int:
    out.mkdir(parents=True, exist_ok=True)
    missing = 0
    imgs = {}
    for scale in (1, 2):
        src = mock / ("variant-a-studio" + (".png" if scale == 1 else "@2x.png"))
        r = rend / f"window@{scale}x.png"
        if not src.exists() or not r.exists():
            print(f"MISSING {src if not src.exists() else r}")
            missing += 1
            continue
        m, im = Image.open(src).convert("RGB"), Image.open(r).convert("RGB")
        if m.size != im.size:
            print(f"SIZE MISMATCH at {scale}x: mockup {m.size}, implementation {im.size}")
            missing += 1
            continue
        imgs[scale] = (m, im)
        side_by_side(m, im, f"variant A window {m.width} x {m.height}").save(out / f"window@{scale}x.png", optimize=True)
        print(f"wrote window@{scale}x.png")
    if 2 in imgs:
        m, im = imgs[2]
        for name, (x, y, w, h) in WINDOW_CROPS.items():
            box = (2 * x, 2 * y, 2 * (x + w), 2 * (y + h))
            side_by_side(m.crop(box), im.crop(box), f"{name} 2x").save(out / f"crop-{name}@2x.png", optimize=True)
            print(f"wrote crop-{name}@2x.png")
    if 1 in imgs:
        m, im = imgs[1]
        diff = Image.eval(ImageChops.difference(m, im), lambda v: min(255, v * 4))
        diff.save(out / "window-difference@1x.png", optimize=True)
        print("wrote window-difference@1x.png")
        # the window bound to the engine (EditorBinding + EditorController): the mockup's recipe as the
        # engine shows it, before any edit (GUI-DEVIATIONS section 8)
        bound = rend / "window-bound@1x.png"
        if bound.exists():
            side_by_side(m, Image.open(bound).convert("RGB"), "variant A window bound to the engine, 1680 x 1050").save(
                out / "window-bound@1x.png", optimize=True)
            print("wrote window-bound@1x.png")
        # the window inside the app (E-6): the system title bar replaces the mockup's 36 px title bar, so the
        # mockup below its title bar is compared with the window drawn without one (GUI-DEVIATIONS I-1)
        in_app = rend / "window-in-app@1x.png"
        if in_app.exists():
            side_by_side(m.crop((0, 36, m.width, m.height)), Image.open(in_app).convert("RGB"),
                         "variant A window inside the app (below the system title bar), 1680 x 1014").save(out / "window-in-app@1x.png", optimize=True)
            print("wrote window-in-app@1x.png")
    return missing


def main() -> int:
    args = sys.argv[1:]
    windowOut = None
    if "--window" in args:
        i = args.index("--window")
        windowOut = Path(args[i + 1])
        del args[i:i + 2]
    mock, rend, out = (Path(p) for p in args[0:3])
    out.mkdir(parents=True, exist_ok=True)
    missing = 0
    for name, box in BOXES.items():
        for scale in (1, 2):
            src = mock / (box[0] + (".png" if scale == 1 else "@2x.png"))
            r = rend / f"{name}@{scale}x.png"
            if not src.exists() or not r.exists():
                print(f"MISSING {src if not src.exists() else r}")
                missing += 1
                continue
            m = crop(Image.open(src).convert("RGB"), box, scale)
            # a component is transparent where the mockup shows its parent: composite it on the parent's
            # colour, sampled from the mockup crop's top-left corner (a comparison step only)
            rgba = Image.open(r).convert("RGBA")
            bg = Image.new("RGBA", rgba.size, m.getpixel((1, 1)) + (255,))
            im = Image.alpha_composite(bg, rgba).convert("RGB")
            side_by_side(m, im, f"{name} {scale}x ({box[0]})").save(out / f"{name}@{scale}x.png")
            print(f"wrote {name}@{scale}x.png")
    if windowOut is not None:
        missing += window(mock, rend, windowOut)
    return 1 if missing else 0


if __name__ == "__main__":
    sys.exit(main())
