#!/usr/bin/env python3
"""Compares two screenshots: shots.py A.png B.png [OUT.png]

Tells how many pixels differ by more than a little, how much at most, and where the difference is larger than the
edges of letters and icons can explain: a block of 8 by 8 whose mean color differs. OUT.png gets the two and their
difference, one below the other, for the eye.
"""
import subprocess
import sys

import numpy as np


def pixels(path):
    raw = subprocess.run(["magick", path, "-depth", "8", "rgb:-"], capture_output=True, check=True).stdout
    size = subprocess.run(["magick", "identify", "-format", "%w %h", path], capture_output=True, check=True, text=True).stdout
    w, h = map(int, size.split())
    return np.frombuffer(raw, np.uint8).reshape(h, w, 3).astype(int)


a, b = pixels(sys.argv[1]), pixels(sys.argv[2])
if a.shape != b.shape:
    sys.exit(f"other sizes: {a.shape[1]}x{a.shape[0]} and {b.shape[1]}x{b.shape[0]}")
apart = np.abs(a - b).max(axis=2)
h, w = apart.shape
mean = np.abs((a - b)[: h // 8 * 8, : w // 8 * 8].reshape(h // 8, 8, w // 8, 8, 3).mean(axis=(1, 3))).max(axis=2)
print(f"{(apart > 0).sum()} of {w * h} pixels differ, {(apart > 16).sum()} by more than 16, at most {apart.max()}; "
      f"blocks: at most {mean.max():.1f}, {(mean > 6).sum()} over 6")
for y, x in list(zip(*np.where(mean > 6)))[:12]:
    print(f"  block at {x * 8}, {y * 8}: {mean[y, x]:.1f}")
if len(sys.argv) > 3:
    gap = np.full((4, w, 3), 128)
    out = np.vstack([a, gap, b, gap, np.minimum(np.repeat(apart[:, :, None], 3, 2) * 4, 255)]).astype(np.uint8)
    subprocess.run(["magick", "-size", f"{w}x{out.shape[0]}", "-depth", "8", "rgb:-", sys.argv[3]], input=out.tobytes(), check=True)
