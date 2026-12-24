#!/usr/bin/python3
# shot.py OUT.png [x,y ...]: screenshot of the X root window (xwd, any depth), optional pixel probes.
# Mind the xwd header: this server returns 24 bits per pixel, not 32.
import struct, subprocess, sys
from PIL import Image
d = subprocess.run(['xwd', '-root', '-silent'], capture_output=True, check=True).stdout
h = struct.unpack('>25I', d[:100]); hs, w, ht, bpp, bpl, nc = h[0], h[4], h[5], h[11], h[12], h[19]
im = Image.frombuffer('RGB', (w, ht), d[hs + nc * 12:hs + nc * 12 + bpl * ht], 'raw', 'BGRX' if bpp == 32 else 'BGR', bpl, 1)
im.save(sys.argv[1])
px = im.load()
for a in sys.argv[2:]:
    x, y = map(int, a.split(',')); print(a, px[x, y])
