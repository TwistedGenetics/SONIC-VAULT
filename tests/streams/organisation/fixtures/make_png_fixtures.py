#!/usr/bin/env python3
"""Generates the PNG fixtures for Stream B's icon tests, with an independent decoder reference.

Each image is built from known pixels, filtered row by row with a chosen PNG filter (so every filter
type is exercised), compressed with Python's zlib (an implementation independent of the decoder under
test) using several strategies (stored, fixed Huffman, dynamic Huffman, run-length), and written with
correct CRCs. expected.json records, for each file, the SHA-256 of the unfiltered scanlines (the
`pixels` the decoder must return) and the image's properties. Synthetic content only.

Run:  python3 tests/streams/organisation/fixtures/make_png_fixtures.py
"""
import hashlib
import json
import os
import struct
import zlib

HERE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "png")


def chunk(t, d):
    return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)


def paeth(a, b, c):
    p = a + b - c
    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    return b if pb <= pc else c


def filter_rows(rows, bpp, filters):
    out = b""
    prev = bytes(len(rows[0]))
    for y, row in enumerate(rows):
        f = filters[y % len(filters)]
        line = bytearray()
        for x in range(len(row)):
            a = row[x - bpp] if x >= bpp else 0
            b = prev[x]
            c = prev[x - bpp] if x >= bpp else 0
            pred = [0, a, b, (a + b) // 2, paeth(a, b, c)][f]
            line.append((row[x] - pred) & 0xFF)
        out += bytes([f]) + bytes(line)
        prev = row
    return out


def compress(data, how):
    if how == "stored":
        o = zlib.compressobj(0)
    elif how == "fixed":
        o = zlib.compressobj(9, zlib.DEFLATED, 15, 9, zlib.Z_FIXED)
    elif how == "rle":
        o = zlib.compressobj(9, zlib.DEFLATED, 15, 9, zlib.Z_RLE)
    elif how == "huffman":
        o = zlib.compressobj(9, zlib.DEFLATED, 15, 9, zlib.Z_HUFFMAN_ONLY)
    else:
        o = zlib.compressobj(9)
    return o.compress(data) + o.flush()


def png(width, height, depth, ctype, rows, filters, how, palette=None, extra_chunks=(), split_idat=1, interlace=0):
    channels = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[ctype]
    bpp = max(1, channels * depth // 8)
    z = compress(filter_rows(rows, bpp, filters), how)
    out = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, depth, ctype, 0, 0, interlace))
    for c in extra_chunks:
        out += c
    if palette is not None:
        out += chunk(b"PLTE", palette)
    step = max(1, (len(z) + split_idat - 1) // split_idat)
    for i in range(0, len(z), step):
        out += chunk(b"IDAT", z[i:i + step])
    out += chunk(b"IEND", b"")
    return out, b"".join(rows)


def pattern(width, height, row_bytes, seed):
    rows = []
    for y in range(height):
        rows.append(bytes(((x * 7 + y * 13 + seed * (x ^ y)) // 3) & 0xFF for x in range(row_bytes)))
    return rows


def main():
    os.makedirs(HERE, exist_ok=True)
    cases = {}

    def add(name, data, raw, **props):
        with open(os.path.join(HERE, name), "wb") as f:
            f.write(data)
        cases[name] = dict(props, pixelsSha256=hashlib.sha256(raw).hexdigest(), bytes=len(data))

    w = h = 32
    add("rgba8-dynamic-allfilters.png", *png(w, h, 8, 6, pattern(w, h, w * 4, 3), [0, 1, 2, 3, 4], "dynamic"), width=w, height=h, bitDepth=8, colourType=6)
    add("rgba8-fixed-paeth.png", *png(w, h, 8, 6, pattern(w, h, w * 4, 5), [4], "fixed"), width=w, height=h, bitDepth=8, colourType=6)
    add("rgb8-stored-sub.png", *png(w, h, 8, 2, pattern(w, h, w * 3, 9), [1], "stored"), width=w, height=h, bitDepth=8, colourType=2)
    add("rgb16-rle-up.png", *png(20, 18, 16, 2, pattern(20, 18, 20 * 6, 11), [2, 3], "rle"), width=20, height=18, bitDepth=16, colourType=2)
    add("grey8-huffman-avg.png", *png(17, 16, 8, 0, pattern(17, 16, 17, 2), [3], "huffman"), width=17, height=16, bitDepth=8, colourType=0)
    add("grey1-dynamic.png", *png(19, 16, 1, 0, pattern(19, 16, 3, 4), [0, 2], "dynamic"), width=19, height=16, bitDepth=1, colourType=0)
    add("greyalpha16-dynamic.png", *png(16, 16, 16, 4, pattern(16, 16, 16 * 4, 6), [4, 1], "dynamic"), width=16, height=16, bitDepth=16, colourType=4)
    pal = bytes(range(0, 48))  # 16 RGB entries
    rows4 = [bytes(((2 * x + y) % 16) << 4 | ((2 * x + 1 + y) % 16) for x in range(10)) for y in range(16)]   # 20 px wide, 4-bit
    add("palette4-dynamic.png", *png(20, 16, 4, 3, rows4, [0, 1, 4], "dynamic", palette=pal), width=20, height=16, bitDepth=4, colourType=3)
    text = chunk(b"tEXt", b"Comment\x00synthetic icon fixture")
    add("rgba8-split-idat-text.png", *png(w, h, 8, 6, pattern(w, h, w * 4, 8), [0, 4], "dynamic", extra_chunks=[text], split_idat=5),
        width=w, height=h, bitDepth=8, colourType=6)
    big = 400
    add("rgba8-large-400.png", *png(big, big, 8, 6, pattern(big, big, big * 4, 1), [1, 2, 4], "dynamic"), width=big, height=big, bitDepth=8, colourType=6)

    # Refusals (the expected error code is checked by the tests).
    add("interlaced.png", *png(w, h, 8, 6, pattern(w, h, w * 4, 3), [0], "dynamic", interlace=1), width=w, height=h, bitDepth=8, colourType=6, refuse="unsupported")
    bad_index = [bytes([0x0F] * 10) for _ in range(16)]                # colour 15 with a 2-entry palette
    add("palette-index-out-of-range.png", *png(20, 16, 4, 3, bad_index, [0], "dynamic", palette=bytes(6)), width=20, height=16, bitDepth=4, colourType=3, refuse="damaged")
    add("unknown-critical-chunk.png", *png(w, h, 8, 6, pattern(w, h, w * 4, 3), [0], "dynamic", extra_chunks=[chunk(b"ABCD", b"x")]),
        width=w, height=h, bitDepth=8, colourType=6, refuse="unsupported")

    with open(os.path.join(HERE, "expected.json"), "w") as f:
        json.dump(cases, f, indent=1, sort_keys=True)
        f.write("\n")
    print(len(cases), "fixtures")


if __name__ == "__main__":
    main()
