#!/usr/bin/env python3
"""Three-way visual comparison for the owner (§17): approved mockup, current macOS build, and the
macOS build with the proposed refinements. Writes a full-window comparison and zoomed regions.
usage: three_way.py MOCKUP.png CURRENT.png PROPOSED.png OUTDIR"""
import sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

# Regions of the 1600 x 1000 window (x0, y0, x1, y1) and the zoom used for each.
REGIONS = {
    "top-bar": ((0, 0, 820, 60), 2),
    "sidebar": ((58, 60, 310, 330), 2),
    "grid-tiles": ((318, 100, 1210, 270), 1),
    "inspector": ((1220, 60, 1600, 600), 1),
    "rack-and-audition": ((60, 590, 820, 1000), 1),
    "midi-and-keyboard-end": ((1180, 880, 1600, 1000), 2),
}
LABELS = ["Approved mockup", "macOS build now", "macOS + proposed refinements"]


def font(size):
    for name in ("DejaVuSans.ttf", "/System/Library/Fonts/Supplemental/Arial.ttf"):
        try:
            return ImageFont.truetype(name, size)
        except OSError:
            pass
    return ImageFont.load_default()


def row(images, labels, pad=16, label_h=40, size=22):
    w = sum(i.width for i in images) + pad * (len(images) + 1)
    h = max(i.height for i in images) + label_h + pad
    out = Image.new("RGB", (w, h), (255, 255, 255))
    d = ImageDraw.Draw(out)
    f = font(size)
    x = pad
    for img, text in zip(images, labels):
        out.paste(img, (x, label_h))
        d.text((x, 8), text, fill=(20, 20, 20), font=f)
        x += img.width + pad
    return out


def column(images, labels, pad=16, label_h=40, size=22):
    """Stacked vertically, for wide regions."""
    w = max(i.width for i in images) + 2 * pad
    h = sum(i.height + label_h for i in images) + pad * len(images)
    out = Image.new("RGB", (w, h), (255, 255, 255))
    d = ImageDraw.Draw(out)
    f = font(size)
    y = 0
    for img, text in zip(images, labels):
        d.text((pad, y + 8), text, fill=(20, 20, 20), font=f)
        out.paste(img, (pad, y + label_h))
        y += img.height + label_h + pad
    return out


def main():
    mock, cur, prop = (Image.open(p).convert("RGB") for p in sys.argv[1:4])
    out = Path(sys.argv[4])
    out.mkdir(parents=True, exist_ok=True)
    half = [i.resize((i.width // 2, i.height // 2), Image.LANCZOS) for i in (mock, cur, prop)]
    row(half, LABELS).save(out / "three-way-main-grid.png")
    for name, (box, zoom) in REGIONS.items():
        crops = [i.crop(box) for i in (mock, cur, prop)]
        if zoom != 1:
            crops = [c.resize((c.width * zoom, c.height * zoom), Image.LANCZOS) for c in crops]
        layout = column if crops[0].width > 700 else row
        layout(crops, LABELS, size=20 if zoom == 1 else 24).save(out / f"three-way-{name}.png")
    print("wrote", ", ".join(sorted(p.name for p in out.glob("three-way-*.png"))))


if __name__ == "__main__":
    main()
