#!/usr/bin/python3
# compose.py SHOT.png PLANEDIR OUT.png: put the overlay planes dumped by planedump (PLANEDIR/geom.txt +
# planeN.pK) on top of an X screenshot, the way the display controller shows them. YU12 planes only.
import re, sys
import numpy as np
from PIL import Image
shot = Image.open(sys.argv[1]).convert('RGB'); d = sys.argv[2]
for line in open(d + '/geom.txt'):
    m = re.match(r'plane (\d+) fb \d+ fmt (\S+) (\d+)x(\d+) crtc (-?\d+),(-?\d+) (\d+)x(\d+) src (\d+),(\d+) (\d+)x(\d+)', line)
    if not m or m.group(2) != 'YU12': continue
    pid = m.group(1); w, h, cx, cy, cw, ch, sx, sy, sw, sh = map(int, m.groups()[2:])
    def rd(k, ww, hh):
        a = np.fromfile('%s/plane%s.p%d' % (d, pid, k), dtype=np.uint8)
        return a[:(a.size // hh) * hh].reshape(hh, -1)[:, :ww].astype(np.float32)
    y = rd(0, w, h); u = rd(1, (w + 1) // 2, (h + 1) // 2); v = rd(2, (w + 1) // 2, (h + 1) // 2)
    u = u.repeat(2, 0).repeat(2, 1)[:h, :w] - 128; v = v.repeat(2, 0).repeat(2, 1)[:h, :w] - 128
    y = (y - 16) * 1.164                                   # BT.709 limited range
    rgb = np.stack([y + 1.793 * v, y - 0.213 * u - 0.533 * v, y + 2.112 * u], -1).clip(0, 255).astype(np.uint8)
    im = Image.fromarray(rgb).crop((sx, sy, sx + sw, sy + sh)).resize((cw, ch), Image.LANCZOS)
    shot.paste(im, (cx, cy))
shot.save(sys.argv[3])
