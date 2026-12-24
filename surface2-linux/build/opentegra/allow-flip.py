#!/usr/bin/python3
# allow-flip.py SRC: let the 3D composite path of xf86-video-opentegra take sources that are mirrored
# in one axis (x' = x, y' = -y + h and the like).  WebKitGTK (GTK 3, X11) paints every frame of an
# accelerated page that way: PictOpOver, x8r8g8b8 source, matrix (1 0 0 / 0 -1 h / 0 0 1).  Without
# this each frame goes through pixman on the CPU, reading the source out of write-combined GPU memory.
import sys
p = sys.argv[1] + '/src/exa/helpers.c'; s = open(p).read()
a = '''        (e[0] == 0   && e[1] > 0.0f && e[2] < 0.0f && e[3] == 0))
        return true;
'''
if 'mirrored in one axis' not in s:
    assert s.count(a) == 1
    s = s.replace(a, '''        (e[0] == 0   && e[1] > 0.0f && e[2] < 0.0f && e[3] == 0) ||
        /* mirrored in one axis */
        (e[0] > 0.0f && e[1] == 0   && e[2] == 0   && e[3] < 0.0f) ||
        (e[0] < 0.0f && e[1] == 0   && e[2] == 0   && e[3] > 0.0f))
        return true;
''')
    open(p, 'w').write(s)

# The clip of a transformed source goes source box -> transformed -> clipped to the pixmap -> back
# through the inverse.  With a mirrored (or 180 degree) transform the box that comes back has its
# corners swapped, tegra_exa_apply_clip() then makes an empty rectangle of it and nothing is drawn.
s = open(p).read()
a = '''        ACCEL_MSG("untransformed: %d:%d  %d:%d\\n",
                  out_untransformed->x0,
                  out_untransformed->y0,
                  out_untransformed->x1,
                  out_untransformed->y1);
    } else {
        out_untransformed->x0 = in->x0;
        out_untransformed->y0 = in->y0;
        out_untransformed->x1 = in->x1;
        out_untransformed->y1 = in->y1;
    }
'''
if 'corners swapped' not in s:
    assert s.count(a) == 1
    s = s.replace(a, a + '''
    /* corners swapped by a mirroring transform: put them back in order */
    if (out_untransformed->x0 > out_untransformed->x1) {
        int tmp = out_untransformed->x0;
        out_untransformed->x0 = out_untransformed->x1;
        out_untransformed->x1 = tmp;
    }
    if (out_untransformed->y0 > out_untransformed->y1) {
        int tmp = out_untransformed->y0;
        out_untransformed->y0 = out_untransformed->y1;
        out_untransformed->y1 = tmp;
    }
''')
    open(p, 'w').write(s)

# tegra_exa_clip_to_pixmap_area() is called with the same box as input and output.  For a box whose
# corners are swapped it writes x0/y0 first and then reads it back as the other corner, so the result
# is always empty.  Read the input before writing.
s = open(p).read()
a = '''    ACCEL_MSG("pix: %d:%d\\n", pix->drawable.width, pix->drawable.height);

    if (in->x0 < in->x1) {
'''
if 'read the input before writing' not in s:
    assert s.count(a) == 1
    s = s.replace(a, '''    ACCEL_MSG("pix: %d:%d\\n", pix->drawable.width, pix->drawable.height);

    /* in and out_clipped are the same box at every call: read the input before writing */
    struct tegra_box in_copy = *in;
    in = &in_copy;

    if (in->x0 < in->x1) {
''')
    open(p, 'w').write(s)
