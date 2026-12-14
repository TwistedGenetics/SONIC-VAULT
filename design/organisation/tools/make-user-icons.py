#!/usr/bin/env python3
"""Generates the example "user-imported" PNG icons shown in the organisation mockups.

They stand in for icons a user would import: original, generated shapes (a record, a cassette and a
lightning badge), 64 x 64 RGBA, written with the standard library's zlib so no image library is needed.
Run from anywhere:  python3 design/organisation/tools/make-user-icons.py
"""
import os
import struct
import zlib

import numpy as np

S = 4          # supersampling factor
N = 64         # output size


def grid():
    y, x = np.mgrid[0:N * S, 0:N * S]
    return (x + 0.5) / S, (y + 0.5) / S


def over(img, mask, rgba):
    """Composites a solid colour through a coverage mask (0..1) onto img (float RGBA, premultiplied)."""
    a = mask * (rgba[3] / 255.0)
    for c in range(3):
        img[..., c] = img[..., c] * (1 - a) + (rgba[c] / 255.0) * a
    img[..., 3] = img[..., 3] * (1 - a) + a


def downsample(img):
    h, w, _ = img.shape
    return img.reshape(h // S, S, w // S, S, 4).mean(axis=(1, 3))


def write_png(path, img):
    a = np.clip(img[..., 3:4], 1e-6, 1)
    rgb = np.where(img[..., 3:4] > 0, img[..., :3] / a, 0)          # un-premultiply
    out = np.concatenate([rgb, img[..., 3:4]], axis=2)
    px = (np.clip(out, 0, 1) * 255 + 0.5).astype(np.uint8)
    raw = b"".join(b"\x00" + px[y].tobytes() for y in range(px.shape[0]))

    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)

    data = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", N, N, 8, 6, 0, 0, 0)) \
        + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(data)


def rounded_rect(x, y, x0, y0, x1, y1, r):
    cx = np.clip(x, x0 + r, x1 - r)
    cy = np.clip(y, y0 + r, y1 - r)
    return ((x - cx) ** 2 + (y - cy) ** 2 <= r * r).astype(float)


def vinyl():
    x, y = grid()
    img = np.zeros((N * S, N * S, 4))
    d = np.hypot(x - 32, y - 32)
    over(img, (d <= 30).astype(float), (24, 24, 28, 255))
    for r in (25, 21, 17):
        over(img, (np.abs(d - r) <= 0.6).astype(float), (70, 74, 84, 255))
    over(img, (d <= 11).astype(float), (242, 128, 111, 255))
    over(img, (d <= 2.2).astype(float), (24, 24, 28, 255))
    over(img, ((np.abs(d - 27) <= 1.2) & (x > 38) & (y < 26)).astype(float), (200, 205, 215, 160))
    return img


def cassette():
    x, y = grid()
    img = np.zeros((N * S, N * S, 4))
    over(img, rounded_rect(x, y, 4, 12, 60, 52, 5), (242, 174, 69, 255))
    over(img, rounded_rect(x, y, 12, 18, 52, 36, 3), (40, 36, 30, 255))
    for cx in (22, 42):
        d = np.hypot(x - cx, y - 27)
        over(img, (d <= 6).astype(float), (235, 228, 215, 255))
        over(img, (d <= 2.5).astype(float), (40, 36, 30, 255))
    over(img, rounded_rect(x, y, 16, 41, 48, 52, 2), (150, 100, 30, 255))
    return img


def bolt():
    x, y = grid()
    img = np.zeros((N * S, N * S, 4))
    over(img, rounded_rect(x, y, 4, 4, 60, 60, 12), (165, 150, 245, 255))
    poly = [(36, 9), (17, 36), (30, 36), (26, 55), (47, 26), (33, 26), (36, 9)]
    inside = np.zeros_like(x, dtype=bool)
    for (x0, y0), (x1, y1) in zip(poly, poly[1:]):
        cond = ((y0 <= y) & (y < y1)) | ((y1 <= y) & (y < y0))
        xi = x0 + (y - y0) * (x1 - x0) / ((y1 - y0) if y1 != y0 else 1)
        inside ^= cond & (x < xi)
    over(img, inside.astype(float), (20, 16, 40, 255))
    return img


if __name__ == "__main__":
    here = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src", "assets")
    os.makedirs(here, exist_ok=True)
    for name, fn in (("user-record.png", vinyl), ("user-cassette.png", cassette), ("user-bolt.png", bolt)):
        write_png(os.path.join(here, name), downsample(fn()))
        print("wrote", name)
