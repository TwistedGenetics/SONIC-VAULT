#!/usr/bin/env python3
"""Integration comparisons (D-48, "Organisation and editor GUI"): what the integrated app renders, beside the
approved mockups. Not baselines. Size-conscious: Stream B's own full-size comparisons
(design/organisation/compare/) stay the reference for the organisation screens, so each integrated screen is
first checked pixel for pixel against the implementation half of B's committed 1x comparison; only a screen
that differs gets a pair here (mockup | integrated, half size). Every integrated screen is shown once, small, on
a contact sheet. The editor opened from the main window is compared at 1x with variant A (below its 36 px
title bar, which the system's title bar replaces: GUI-DEVIATIONS I-1).

Usage: python3 -I compose_integration.py ROOT WORK OUT   (WORK as make_integration_compare.sh leaves it)
"""
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

root, work, out = sys.argv[1], sys.argv[2], sys.argv[3]
os.makedirs(out, exist_ok=True)


def font(size):
    for f in ("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/usr/share/fonts/dejavu/DejaVuSans.ttf"):
        if os.path.exists(f):
            return ImageFont.truetype(f, size)
    return ImageFont.load_default()


def pair(left, right, left_label, right_label, scale):
    w, h = round(right.width * scale), round(right.height * scale)
    band = 34
    canvas = Image.new("RGB", (2 * w + 12, h + band), (18, 20, 24))
    resize = (lambda im: im.convert("RGB").resize((w, h), Image.LANCZOS))
    canvas.paste(resize(left), (0, band))
    canvas.paste(right.convert("RGB") if scale == 1 else resize(right), (w + 12, band))
    d = ImageDraw.Draw(canvas)
    d.text((10, 8), left_label, fill=(243, 245, 248), font=font(16))
    d.text((w + 22, 8), right_label, fill=(243, 245, 248), font=font(16))
    return canvas


# Content that depends on where and when the screens were made, not on the code (x0, y0, x1, y1 at 1x): the
# inspector's file path (it names the scratch folder) and, on screen 08, the backup's time of day.
CONTENT = {"*": [(1350, 830, 1590, 875)], "08-backup-and-restore": [(655, 292, 1070, 318)]}


def difference(a, b, masks=()):
    """(pixels that differ, largest channel difference) outside masks, or None when the sizes differ."""
    if a.size != b.size:
        return None
    x = np.asarray(a.convert("RGB"), dtype=np.int16)
    y = np.asarray(b.convert("RGB"), dtype=np.int16)
    d = np.abs(x - y).max(axis=2)
    for (x0, y0, x1, y1) in masks:
        d[y0:y1, x0:x1] = 0
    return int((d > 0).sum()), int(d.max())


report, failures = [], 0
renders = os.path.join(work, "org", "out")
b_compare = os.path.join(root, "design", "organisation", "compare")
mockups = os.path.join(root, "design", "organisation", "png")
shots = sorted(n for n in os.listdir(renders) if n.startswith("org-") and n.endswith(".png") and "@2x" not in n) if os.path.isdir(renders) else []
if not shots:
    report.append("ERROR: no organisation screens were rendered")
    failures += 1
thumbs = []
for name in shots:
    stem = name[len("org-"):-len(".png")]
    one = Image.open(os.path.join(renders, name))
    thumbs.append((stem, one))
    committed = os.path.join(b_compare, f"{stem}-1x.png")
    if not os.path.exists(committed):
        report.append(f"{stem}: ERROR: no committed comparison {stem}-1x.png to check against")
        failures += 1
        continue
    b_impl = Image.open(committed).convert("RGB").crop((one.width + 16, 44, 2 * one.width + 16, 44 + one.height))
    diff = difference(b_impl, one)
    if diff is None:
        report.append(f"{stem}: ERROR: size {one.size} differs from Stream B's rendering")
        failures += 1
        continue
    count, worst = diff
    if count == 0:
        report.append(f"{stem}: identical to Stream B's committed rendering ({one.width} x {one.height})")
        continue
    masks = CONTENT["*"] + CONTENT.get(stem, [])
    rest, rest_worst = difference(b_impl, one, masks)
    if rest == 0:
        report.append(f"{stem}: identical to Stream B's committed rendering apart from where-and-when content "
                      f"({count} pixels: the inspector's file path{', the backup time' if stem in CONTENT else ''})")
        continue
    report.append(f"{stem}: {rest} pixels differ from Stream B's committed rendering outside the where-and-when content "
                  f"(largest channel difference {rest_worst})")
    mock_stem = stem
    while not os.path.exists(os.path.join(mockups, mock_stem + ".png")) and "-" in mock_stem:
        mock_stem = mock_stem.rsplit("-", 1)[0]
    mock = Image.open(os.path.join(mockups, mock_stem + ".png"))
    pair(mock, one, f"Approved mockup {mock_stem}.png", f"Integrated app, {stem} (half size)", 0.5).save(os.path.join(out, f"org-{stem}.png"), optimize=True)

if thumbs:
    cols, tw, th = 4, 400, 250
    rows = (len(thumbs) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * tw + (cols + 1) * 8, rows * (th + 26) + 8), (18, 20, 24))
    d = ImageDraw.Draw(sheet)
    for i, (stem, im) in enumerate(thumbs):
        x, y = 8 + (i % cols) * (tw + 8), 8 + (i // cols) * (th + 26)
        d.text((x, y), stem, fill=(243, 245, 248), font=font(13))
        sheet.paste(im.convert("RGB").resize((tw, th), Image.LANCZOS), (x, y + 20))
    sheet.save(os.path.join(out, "organisation-screens-integrated.png"), optimize=True)

# The editor opened with Command-E from the integrated main window (--integration-selftest), at 1x, beside variant A
mock_a = os.path.join(work, "variant-a-studio.png")
editor = os.path.join(work, "integration", "out", "integration-editor.png")
if os.path.exists(mock_a) and os.path.exists(editor):
    m = Image.open(mock_a)
    m = m.crop((0, 36, m.width, m.height))
    e = Image.open(editor)
    report.append(f"editor from the main window: {e.width} x {e.height} (variant A below its title bar: {m.width} x {m.height})")
    pair(m, e, "Approved variant A (7bb705f), below its 36 px title bar", "Integrated app: the editor opened with Command-E on a sample in a B collection", 1).save(
        os.path.join(out, "editor-from-main-window.png"), optimize=True)
else:
    report.append("ERROR: the editor opened from the main window was not rendered")
    failures += 1

# The main window after the editor's Save (the collection selected in B's sidebar), beside the approved screen 07
main = os.path.join(work, "integration", "out", "integration-main.png")
if os.path.exists(main):
    pair(Image.open(os.path.join(mockups, "07-collection.png")), Image.open(main), "Approved mockup 07-collection.png",
         "Integrated app: main window, the test's collection, after the editor's Save (half size)", 0.5).save(
        os.path.join(out, "main-window-collection.png"), optimize=True)
else:
    report.append("ERROR: the main window was not rendered")
    failures += 1

print("\n".join(report))
sys.exit(1 if failures else 0)
