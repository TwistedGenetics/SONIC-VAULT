#!/usr/bin/env python3
"""Random valid PNGs for the decoder's differential check (Stream B; evidence, not a ctest test).

Writes N PNGs to OUTDIR with every legal colour type and bit depth, random sizes (16-160 px), random
per-row filters, random zlib levels and strategies, split IDATs and ancillary chunks, and a
manifest.json with the SHA-256 of each file's unfiltered scanlines (the oracle: the generator knows
the pixels). Where Pillow's decoded output maps byte-for-byte onto PNG scanlines (8-bit grey, RGB,
grey+alpha, RGBA; 8-bit palette indices) it is checked against the oracle too, so the oracle is
independent of the decoder under test and confirmed by a third decoder.

  python3 -I make_png_corpus.py OUTDIR [N] [SEED]
"""
import hashlib, io, json, os, random, struct, sys, zlib

def chunk(t, d):
    return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)

def paeth(a, b, c):
    p = a + b - c; pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
    return a if pa <= pb and pa <= pc else (b if pb <= pc else c)

def filtered(rows, bpp, rng):
    out = bytearray(); prev = bytes(len(rows[0]))
    for row in rows:
        f = rng.randrange(5); out.append(f)
        for x in range(len(row)):
            a = row[x - bpp] if x >= bpp else 0; b = prev[x]; c = prev[x - bpp] if x >= bpp else 0
            out.append((row[x] - [0, a, b, (a + b) // 2, paeth(a, b, c)][f]) & 0xFF)
        prev = row
    return bytes(out)

COMBOS = [(0, d) for d in (1, 2, 4, 8, 16)] + [(2, 8), (2, 16), (3, 1), (3, 2), (3, 4), (3, 8), (4, 8), (4, 16), (6, 8), (6, 16)]
CHANNELS = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}

def make(rng):
    ct, depth = rng.choice(COMBOS)
    w, h = rng.randint(16, 160), rng.randint(16, 160)
    ch = CHANNELS[ct]; row_bytes = (w * ch * depth + 7) // 8; bpp = max(1, ch * depth // 8)
    palette = None
    if ct == 3:
        entries = rng.randint(1, 1 << depth)
        palette = bytes(rng.randrange(256) for _ in range(3 * entries))
        rows = []
        for _ in range(h):
            idx = [rng.randrange(entries) for _ in range(w)]
            bits = 0; nbits = 0; row = bytearray()
            for i in idx:
                bits = (bits << depth) | i; nbits += depth
                if nbits == 8: row.append(bits); bits = 0; nbits = 0
            if nbits: row.append(bits << (8 - nbits))
            rows.append(bytes(row))
    else:
        style = rng.randrange(3)
        rows = []
        for y in range(h):
            if style == 0: rows.append(bytes(rng.randrange(256) for _ in range(row_bytes)))
            elif style == 1: rows.append(bytes(((x * 3 + y * 5) // (1 + rng.randrange(4))) & 0xFF for x in range(row_bytes)))
            else: rows.append(bytes((x // 7 + y // 5) & 0xFF for x in range(row_bytes)))
        if depth < 8 and (w * depth) % 8:      # unused low bits of the last byte are zero, as encoders write them
            keep = 8 - (8 - (w * depth) % 8)
            mask = (0xFF << (8 - keep)) & 0xFF
            rows = [r[:-1] + bytes([r[-1] & mask]) for r in rows]
    level = rng.randrange(10); strategy = rng.choice([zlib.Z_DEFAULT_STRATEGY, zlib.Z_FILTERED, zlib.Z_HUFFMAN_ONLY, zlib.Z_RLE, zlib.Z_FIXED])
    o = zlib.compressobj(level, zlib.DEFLATED, rng.choice([9, 12, 15]), rng.randint(1, 9), strategy)
    z = o.compress(filtered(rows, bpp, rng)) + o.flush()
    out = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, depth, ct, 0, 0, 0))
    if rng.random() < 0.3: out += chunk(b"tEXt", b"Comment\x00synthetic")
    if rng.random() < 0.2: out += chunk(b"gAMA", struct.pack(">I", 45455))
    if palette is not None:
        out += chunk(b"PLTE", palette)
        if rng.random() < 0.3: out += chunk(b"tRNS", bytes(rng.randrange(256) for _ in range(len(palette) // 3)))
    parts = rng.randint(1, 6); step = max(1, (len(z) + parts - 1) // parts)
    for i in range(0, len(z), step): out += chunk(b"IDAT", z[i:i + step])
    out += chunk(b"IEND", b"")
    raw = b"".join(rows)
    return out, raw, dict(width=w, height=h, bitDepth=depth, colourType=ct)

def pillow_check(data, raw, meta):
    """True/False when Pillow's output maps onto scanlines; None when it does not (16-bit, sub-byte grey)."""
    try:
        from PIL import Image
    except ImportError:
        return None
    ct, d = meta["colourType"], meta["bitDepth"]
    im = Image.open(io.BytesIO(data)); im.load()
    if d == 8 and ct in (0, 2, 4, 6):
        return im.tobytes() == raw
    if ct == 3:
        idx = im.tobytes()                       # one index per byte; pack to the file's bit depth
        w = meta["width"]; out = bytearray()
        for y in range(meta["height"]):
            bits = 0; nbits = 0
            for x in range(w):
                bits = (bits << d) | idx[y * w + x]; nbits += d
                if nbits == 8: out.append(bits); bits = 0; nbits = 0
            if nbits: out.append(bits << (8 - nbits))
        return bytes(out) == raw
    return None

def main():
    outdir = sys.argv[1]; n = int(sys.argv[2]) if len(sys.argv) > 2 else 1500; seed = int(sys.argv[3]) if len(sys.argv) > 3 else 2026
    os.makedirs(outdir, exist_ok=True)
    rng = random.Random(seed); manifest = {}; agree = disagree = unchecked = 0
    for i in range(n):
        data, raw, meta = make(rng)
        name = "c%05d.png" % i
        with open(os.path.join(outdir, name), "wb") as f: f.write(data)
        p = pillow_check(data, raw, meta)
        if p is None: unchecked += 1
        elif p: agree += 1
        else: disagree += 1
        manifest[name] = dict(meta, pixelsSha256=hashlib.sha256(raw).hexdigest(), pillow=p)
    with open(os.path.join(outdir, "manifest.json"), "w") as f: json.dump(manifest, f, sort_keys=True)
    print(f"{n} files; Pillow agrees with the oracle on {agree}, disagrees on {disagree}, not comparable on {unchecked}")
    return 1 if disagree else 0

if __name__ == "__main__":
    sys.exit(main())
