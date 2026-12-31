#!/usr/bin/python3
# SPDX-License-Identifier: MIT
# termshot.py RAW OUT.png [COLSxROWS] [TITLE]: render a recorded terminal session (the typescript of
# `script`, escape sequences included) as a picture of its final screen. Needs pyte and Pillow.
# For programs that have no window to screenshot (htop over ssh next to Android).
import sys, pyte
from PIL import Image, ImageDraw, ImageFont
cols, rows = map(int, (sys.argv[3] if len(sys.argv) > 3 else '160x45').split('x'))
title = sys.argv[4] if len(sys.argv) > 4 else ''
scr = pyte.Screen(cols, rows); st = pyte.ByteStream(scr); raw = open(sys.argv[1], 'rb').read()
end = raw.rfind(b'\x1b[?1049l')              # stop before a full-screen program restores the shell screen
raw = raw[:end] if end > 0 else raw
clr = max(raw.rfind(b'\x1b[2J'), raw.rfind(b'\x1b[H\x1b[J'))   # replay only the last full repaint (send ^L before quitting):
st.feed(raw[clr:] if clr > 0 else raw)                 # incremental updates are not all emulated faithfully
F = '/usr/share/fonts/truetype/dejavu/DejaVuSansMono%s.ttf'
size = 19; f = ImageFont.truetype(F % '', size); fb = ImageFont.truetype(F % '-Bold', size)
cw = int(round(f.getlength('M'))); chh = size + 6; pad = 10; top = 34 if title else 0
PAL = dict(black='#000000', red='#cc3333', green='#4ec24e', brown='#c8a000', blue='#4a7dd0', magenta='#b04fc0',
           cyan='#2fb7c0', white='#d0d0d0', brightblack='#666666', brightred='#ff5555', brightgreen='#66ff66',
           brightbrown='#ffee66', brightblue='#6c9cff', brightmagenta='#ff77ff', brightcyan='#66ffff', brightwhite='#ffffff')
def col(c, default):
    if c == 'default': return default
    return PAL.get(c) or ('#' + c if len(c) == 6 else default)
im = Image.new('RGB', (cols * cw + 2 * pad, rows * chh + 2 * pad + top), '#000000'); d = ImageDraw.Draw(im)
if title:
    d.rectangle([0, 0, im.width, top - 1], fill='#2b2b2b'); d.text((pad, 6), title, font=f, fill='#d0d0d0')
for y in range(rows):
    line = scr.buffer[y]
    for x in range(cols):
        ch = line[x]; fg, bg = col(ch.fg, '#d0d0d0'), col(ch.bg, '#000000')
        if ch.bold and ch.fg in PAL and not ch.fg.startswith('bright'): fg = PAL.get('bright' + ch.fg, fg)
        if ch.reverse: fg, bg = bg, fg
        px, py = pad + x * cw, pad + top + y * chh
        if bg != '#000000': d.rectangle([px, py, px + cw - 1, py + chh - 1], fill=bg)
        if ch.data.strip(): d.text((px, py + 2), ch.data, font=fb if ch.bold else f, fill=fg)
im.save(sys.argv[2])
