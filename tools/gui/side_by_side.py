#!/usr/bin/env python3
"""Mockup next to the application screenshot, for the phase review package.
usage: side_by_side.py MOCKUP.png APP.png OUT.png"""
import sys
from PIL import Image, ImageDraw, ImageFont
a, b = Image.open(sys.argv[1]).convert("RGB"), Image.open(sys.argv[2]).convert("RGB")
h = max(a.height, b.height)
pad, label = 24, 56
out = Image.new("RGB", (a.width + b.width + 3 * pad, h + label + pad), (255, 255, 255))
out.paste(a, (pad, label)); out.paste(b, (a.width + 2 * pad, label))
d = ImageDraw.Draw(out)
try:
    f = ImageFont.truetype(sys.argv[4] if len(sys.argv) > 4 else "DejaVuSans.ttf", 28)
except OSError:
    f = ImageFont.load_default()
d.text((pad, 14), "Approved mockup (Concept 2, Modular)", fill=(20, 20, 20), font=f)
d.text((a.width + 2 * pad, 14), "SONIC-VAULT Phase 1 build", fill=(20, 20, 20), font=f)
out.save(sys.argv[3])
