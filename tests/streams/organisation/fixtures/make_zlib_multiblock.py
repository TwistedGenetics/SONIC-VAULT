#!/usr/bin/env python3
"""Independent encoder (Python's zlib) for the multi-block inflate test in test_png.cpp.

One zlib stream of several deflate blocks; the parts are byte-aligned by Z_SYNC_FLUSH, which ends each
part with an empty stored block (BFINAL 0), so they can follow each other in one stream:
  part A, default strategy -> a dynamic Huffman block, BFINAL 0, then an empty stored block
  part B, Z_FIXED          -> a fixed Huffman block, BFINAL 0, then an empty stored block
  part C, level 0          -> a stored block, BFINAL 1
Block headers in order (BFINAL, BTYPE): (0,2) (0,0) (0,1) (0,0) (1,0).
Prints the stream as C++ hex text, its length, and the length and SHA-256 of the data it holds.
Usage: python3 -I make_zlib_multiblock.py
"""
import hashlib
import zlib


def part(data, level, strategy, finish):
    c = zlib.compressobj(level, zlib.DEFLATED, -15, 9, strategy)
    return c.compress(data) + c.flush(zlib.Z_FINISH if finish else zlib.Z_SYNC_FLUSH)


words = b"amen break reese hoover rollers jungle dub siren vinyl crackle sub "
A = bytes(words[(i * 7 + i // 13) % len(words)] for i in range(1200))
B = bytes((i * 31 + (i >> 3)) & 0x7F for i in range(400))
C = b"stored tail " * 8
raw = part(A, 6, zlib.Z_DEFAULT_STRATEGY, False) + part(B, 6, zlib.Z_FIXED, False) + part(C, 0, zlib.Z_DEFAULT_STRATEGY, True)
out = A + B + C
stream = b"\x78\x9c" + raw + zlib.adler32(out).to_bytes(4, "big")
assert zlib.decompress(stream) == out
hexed = stream.hex()
for i in range(0, len(hexed), 96):
    print('        "' + hexed[i:i + 96] + '"')
print("stream bytes", len(stream), "data bytes", len(out), "data sha256", hashlib.sha256(out).hexdigest(), "zlib", zlib.ZLIB_VERSION)
