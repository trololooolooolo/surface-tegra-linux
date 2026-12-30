#!/usr/bin/env python3
"""raw2png.py IN.raw W H OUT.png [ORDER] [LAYOUT]
Last full frame of a tegra-video RAW10 capture -> half-resolution RGB PNG (2x2 binning debayer, black level = 0.5th percentile,
grey-world white balance, gamma 2.2, 99th-percentile exposure stretch).
ORDER: Bayer order of the first 2x2 cell: BGGR (OV5693, 'BG10') or GRBG (AR0330, 'BA10').
LAYOUT: t114 = the VI stores each pixel as a 16-bit word holding a 14-bit value split 7+7 bits
        (UniSphere's finding, resources/surface-2-arch-linux/tools/raw2png.py); v4l2 = plain 10-in-16.
Prints min/max/mean of the raw values so a black or saturated frame is obvious."""
import sys
import numpy as np
from PIL import Image

src, W, H, out = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
order = (sys.argv[5] if len(sys.argv) > 5 else "BGGR").upper()
layout = sys.argv[6] if len(sys.argv) > 6 else "t114"
d = np.fromfile(src, dtype="<u2")
n = W * H
if d.size < n:
    sys.exit("file has %d pixels, a frame needs %d" % (d.size, n))
w = d[(d.size // n - 1) * n:][:n].reshape(H, W)
if layout == "t114":
    v = ((((w >> 8) & 0x7F) << 7) | (w & 0x7F)).astype(np.float32) / 16.0
else:
    v = (w & 0x3FF).astype(np.float32)
print("raw: min %.0f max %.0f mean %.1f" % (v.min(), v.max(), v.mean()))
cells = [v[0::2, 0::2], v[0::2, 1::2], v[1::2, 0::2], v[1::2, 1::2]]
r = cells[order.index("R")]; b = cells[order.index("B")]
g = sum(cells[i] for i, ch in enumerate(order) if ch == "G") / 2
rgb = np.stack([r, g, b], axis=-1)
rgb -= np.percentile(rgb, 0.5)                    # black level
rgb = np.maximum(rgb, 0)
m = rgb.reshape(-1, 3).mean(axis=0)
rgb *= m.mean() / np.maximum(m, 1e-3)          # grey world
rgb /= max(np.percentile(rgb, 99), 1e-3)
rgb = np.clip(rgb, 0, 1) ** (1 / 2.2)
Image.fromarray((rgb * 255).astype(np.uint8)).save(out)
print("wrote", out, rgb.shape[1], "x", rgb.shape[0])
