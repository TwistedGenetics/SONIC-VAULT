#!/usr/bin/env python3
"""PNG fixtures with transparency (tRNS) and 16-bit samples for the canonical re-encoding tests (Review 02,
E-115). Built from known pixels with Python's zlib (independent of the decoder under test); filter 0;
synthetic content only. Writes fixtures/png-trns/*.png.

Run:  python3 -I tests/streams/organisation/fixtures/make_png_trns_fixtures.py
"""
import os
import struct
import zlib

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "png-trns")


def chunk(t, d):
    return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)


def png(w, h, depth, ctype, rows, extra=()):
    raw = b"".join(b"\x00" + r for r in rows)
    body = chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, depth, ctype, 0, 0, 0))
    for t, d in extra:
        body += chunk(t, d)
    body += chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")
    return b"\x89PNG\r\n\x1a\n" + body


def pack(samples, depth):
    if depth == 8:
        return bytes(samples)
    if depth == 16:
        return b"".join(struct.pack(">H", s) for s in samples)
    out, acc, n = bytearray(), 0, 0
    for s in samples:
        acc = (acc << depth) | s
        n += depth
        if n == 8:
            out.append(acc)
            acc, n = 0, 0
    if n:
        out.append(acc << (8 - n))
    return bytes(out)


def main():
    os.makedirs(OUT, exist_ok=True)
    files = {}
    # Palette, 4 bits, 9 colours; tRNS shorter than the palette (entries 0-4 have alpha, 5-8 are opaque).
    pal = bytes(sum(([(i * 29) % 256, (i * 71) % 256, (i * 113) % 256] for i in range(9)), []))
    rows = [pack([(x + y) % 9 for x in range(20)], 4) for y in range(18)]
    files["palette4-trns.png"] = png(20, 18, 4, 3, rows, [(b"PLTE", pal), (b"tRNS", bytes([0, 64, 128, 192, 255]))])
    # Grey, 8 bits, transparent grey 37.
    rows = [pack([(x * 7 + y * 3) % 64 + (37 if (x + y) % 5 == 0 else 0) for x in range(17)], 8) for y in range(16)]
    files["grey8-trns.png"] = png(17, 16, 8, 0, rows, [(b"tRNS", struct.pack(">H", 37))])
    # Grey, 2 bits, transparent grey 1 (scaling 0..3 -> 0..255).
    rows = [pack([(x + 2 * y) % 4 for x in range(19)], 2) for y in range(16)]
    files["grey2-trns.png"] = png(19, 16, 2, 0, rows, [(b"tRNS", struct.pack(">H", 1))])
    # RGB, 16 bits, transparent colour (1000, 2000, 3000), which appears on every fifth pixel.
    def rgb16(x, y):
        if (x + y) % 5 == 0:
            return [1000, 2000, 3000]
        return [(x * 4099 + y * 77) % 65536, (x * 131 + y * 9001) % 65536, (x * y * 257 + 32767) % 65536]
    rows = [pack(sum((rgb16(x, y) for x in range(16)), []), 16) for y in range(16)]
    files["rgb16-trns.png"] = png(16, 16, 16, 2, rows, [(b"tRNS", struct.pack(">HHH", 1000, 2000, 3000))])
    # RGBA, 16 bits (the 16 -> 8 rounding of colour and alpha), and grey + alpha, 16 bits.
    rows = [pack(sum(([(x * 4111 + y) % 65536, (y * 2053 + 128) % 65536, (x * 97 + y * 255) % 65536, (x * 3001 + y * 1501) % 65536] for x in range(16)), []), 16) for y in range(17)]
    files["rgba16.png"] = png(16, 17, 16, 6, rows)
    rows = [pack(sum(([(x * 1291 + y * 31) % 65536, 65535 - (x * 2001) % 65536] for x in range(18)), []), 16) for y in range(16)]
    files["greyalpha16.png"] = png(18, 16, 16, 4, rows)
    # Grey, 1 bit.
    rows = [pack([(x ^ y) & 1 for x in range(21)], 1) for y in range(16)]
    files["grey1.png"] = png(21, 16, 1, 0, rows)
    for name, data in files.items():
        with open(os.path.join(OUT, name), "wb") as f:
            f.write(data)
    print("\n".join(sorted(files)))


main()
