#!/usr/bin/env python3
"""Composes the side-by-side comparisons of design/organisation/compare/ (D-34): for each implemented screen
org-NN-*.png (1x) and org-NN-*@2x.png (2x), an image with the approved mockup on the left and the
implementation on the right, labelled, plus a difference image (the per-pixel colour difference of the two at
1x, brighter = more different) to help find deviations. The mockups exist at 1x only: for the 2x comparison
the mockup is enlarged (smooth) and labelled so.

Usage: python3 -I compose.py MOCKUP_DIR RENDER_DIR OUT_DIR
"""
import os
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFont

mockups, renders, out = sys.argv[1], sys.argv[2], sys.argv[3]
os.makedirs(out, exist_ok=True)


def font(size):
    for f in ("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/usr/share/fonts/dejavu/DejaVuSans.ttf"):
        if os.path.exists(f):
            return ImageFont.truetype(f, size)
    return ImageFont.load_default()


def side_by_side(left, right, left_label, right_label, scale):
    band = 44 * scale
    w, h = right.size
    canvas = Image.new("RGB", (w * 2 + 16 * scale, h + band), (18, 20, 24))
    canvas.paste(left.convert("RGB").resize((w, h), Image.LANCZOS), (0, band))
    canvas.paste(right.convert("RGB"), (w + 16 * scale, band))
    d = ImageDraw.Draw(canvas)
    f = font(22 * scale)
    d.text((12 * scale, 10 * scale), left_label, fill=(243, 245, 248), font=f)
    d.text((w + 28 * scale, 10 * scale), right_label, fill=(243, 245, 248), font=f)
    return canvas


made = []
for name in sorted(os.listdir(renders)):
    if not name.startswith("org-") or not name.endswith(".png") or "@2x" in name:
        continue
    stem = name[len("org-"):-len(".png")]                 # 01-sidebar-overview, or 05-smart-folder-editor-any
    # A variant (a state the approved screen does not draw, e.g. "-any" for D-38) is composed beside its
    # screen's mockup and labelled as a variant: the mockup is the nearest approved reference, not its design.
    mock_stem, variant = stem, ""
    while not os.path.exists(os.path.join(mockups, mock_stem + ".png")) and "-" in mock_stem:
        mock_stem, tail = mock_stem.rsplit("-", 1)
        variant = tail + ("-" + variant if variant else "")
    mock_path = os.path.join(mockups, mock_stem + ".png")
    if not os.path.exists(mock_path) or not mock_stem[:2].isdigit():
        print(f"ERROR: no mockup for {name}")
        continue
    mock = Image.open(mock_path)
    one = Image.open(os.path.join(renders, name))
    right = "Implementation (1x)" + (f", variant \"{variant}\" (not drawn in the mockup)" if variant else "")
    side_by_side(mock, one, f"Approved mockup {mock_stem}.png (1x)", right, 1).save(os.path.join(out, f"{stem}-1x.png"))
    two_path = os.path.join(renders, f"org-{stem}@2x.png")
    if os.path.exists(two_path):
        two = Image.open(two_path)
        side_by_side(mock, two, f"Approved mockup {stem}.png (1x, enlarged 2x)", "Implementation (2x)", 2).save(os.path.join(out, f"{stem}-2x.png"))
    diff = ImageChops.difference(mock.convert("RGB").resize(one.size), one.convert("RGB"))
    diff = diff.point(lambda v: min(255, v * 3))
    diff.save(os.path.join(out, f"{stem}-difference.png"))
    made.append(stem)
print("composed: " + (", ".join(made) if made else "nothing"))
