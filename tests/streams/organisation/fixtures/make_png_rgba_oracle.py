#!/usr/bin/env python3
"""Independent oracle for png::toRgba8 and png::canonicalise: decodes every accepted fixture in png/ and
png-trns/ with a small pure-Python PNG reader written from the specification (zlib.decompress, unfilter,
unpack), converts it to 8-bit RGBA by the documented rules, and writes png-rgba8.json:
{ name: { file, fileSha256, width, height, rgba8Sha256 } }.

Rules (the ones Png.h documents): samples under 8 bits scale as v * 255 // (2^bits - 1); 16-bit samples
round as (v * 255 + 32767) // 65535; alpha from the alpha channel, else from tRNS (palette alpha; the
transparent grey or colour, compared on the original samples, gives 0), else 255.

For sources of 8 bits or fewer the result is also compared with Pillow's convert("RGBA") when Pillow is
installed (16-bit sources are not compared: Pillow truncates 16 -> 8 instead of rounding). One known
difference is reported, not compared: for grey of 1, 2 or 4 bits with tRNS, Pillow scales the samples to
8 bits but compares them with the unscaled tRNS value, so no pixel becomes transparent; the PNG
specification (tRNS, greyscale) gives that value in the image's own bit depth, as this oracle uses it.

Run:  python3 -I tests/streams/organisation/fixtures/make_png_rgba_oracle.py
"""
import hashlib
import json
import os
import struct
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
REFUSED = {"interlaced.png", "palette-index-out-of-range.png", "unknown-critical-chunk.png"}


def read_png(data):
    assert data[:8] == b"\x89PNG\r\n\x1a\n"
    pos, idat, ihdr, plte, trns = 8, b"", None, None, None
    while pos < len(data):
        n = struct.unpack(">I", data[pos:pos + 4])[0]
        t, d = data[pos + 4:pos + 8], data[pos + 8:pos + 8 + n]
        pos += 12 + n
        if t == b"IHDR":
            ihdr = struct.unpack(">IIBBBBB", d)
        elif t == b"PLTE":
            plte = d
        elif t == b"tRNS":
            trns = d
        elif t == b"IDAT":
            idat += d
    w, h, depth, ctype = ihdr[0], ihdr[1], ihdr[2], ihdr[3]
    channels = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[ctype]
    bpp = max(1, channels * depth // 8)
    stride = (w * channels * depth + 7) // 8
    raw = zlib.decompress(idat)
    rows, prev = [], bytearray(stride)
    for y in range(h):
        f = raw[y * (stride + 1)]
        line = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for x in range(stride):
            a = line[x - bpp] if x >= bpp else 0
            b = prev[x]
            c = prev[x - bpp] if x >= bpp else 0
            if f == 1:
                line[x] = (line[x] + a) & 255
            elif f == 2:
                line[x] = (line[x] + b) & 255
            elif f == 3:
                line[x] = (line[x] + (a + b) // 2) & 255
            elif f == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[x] = (line[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append(bytes(line))
        prev = line
    return w, h, depth, ctype, channels, rows, plte, trns


def samples(row, depth, count):
    if depth == 8:
        return list(row[:count])
    if depth == 16:
        return [struct.unpack(">H", row[2 * i:2 * i + 2])[0] for i in range(count)]
    out = []
    for i in range(count):
        bit = i * depth
        out.append((row[bit // 8] >> (8 - depth - bit % 8)) & ((1 << depth) - 1))
    return out


def to8(v, depth):
    if depth == 8:
        return v
    if depth == 16:
        return (v * 255 + 32767) // 65535
    return v * 255 // ((1 << depth) - 1)


def rgba8(data):
    w, h, depth, ctype, channels, rows, plte, trns = read_png(data)
    out = bytearray()
    for row in rows:
        s = samples(row, depth, w * channels)
        for x in range(w):
            px = s[x * channels:(x + 1) * channels]
            if ctype == 0:
                g = to8(px[0], depth)
                a = 0 if trns is not None and len(trns) == 2 and px[0] == struct.unpack(">H", trns)[0] else 255
                out += bytes([g, g, g, a])
            elif ctype == 2:
                key = struct.unpack(">HHH", trns) if trns is not None and len(trns) == 6 else None
                a = 0 if key is not None and tuple(px) == key else 255
                out += bytes([to8(px[0], depth), to8(px[1], depth), to8(px[2], depth), a])
            elif ctype == 3:
                i = px[0]
                a = trns[i] if trns is not None and i < len(trns) else 255
                out += plte[3 * i:3 * i + 3] + bytes([a])
            elif ctype == 4:
                g = to8(px[0], depth)
                out += bytes([g, g, g, to8(px[1], depth)])
            else:
                out += bytes(to8(v, depth) for v in px)
    return w, h, depth, bytes(out)


def main():
    try:
        from PIL import Image
        import io
    except ImportError:
        Image = None
    result, compared = {}, 0
    for folder in ("png", "png-trns"):
        for name in sorted(os.listdir(os.path.join(HERE, folder))):
            if not name.endswith(".png") or name in REFUSED:
                continue
            data = open(os.path.join(HERE, folder, name), "rb").read()
            w, h, depth, px = rgba8(data)
            if Image is not None and depth <= 8:
                ctype = data[25]
                if ctype == 0 and depth < 8 and b"tRNS" in data:
                    print(f"{folder}/{name}: not compared with Pillow (known difference: low-bit grey tRNS)")
                else:
                    im = Image.open(io.BytesIO(data)).convert("RGBA")
                    assert im.tobytes() == px, f"Pillow disagrees on {folder}/{name}"
                    compared += 1
            result[f"{folder}/{name}"] = {"fileSha256": hashlib.sha256(data).hexdigest(), "width": w, "height": h,
                                          "rgba8Sha256": hashlib.sha256(px).hexdigest()}
    with open(os.path.join(HERE, "png-rgba8.json"), "w") as f:
        json.dump(result, f, indent=1, sort_keys=True)
        f.write("\n")
    print(f"{len(result)} images; Pillow compared on {compared}" + ("" if Image else " (Pillow not installed)"))


main()
