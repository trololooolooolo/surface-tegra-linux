#!/usr/bin/python3
# debug-flip.py SRC: diagnostic only - print the boxes of every transformed 3D composite
import sys
p = sys.argv[1] + '/src/exa/composite_3d.c'; s = open(p).read()
a = '''    dst_left   = (float) (dst.x0 * 2) / pdst->drawable.width  - 1.0f;
'''
assert s.count(a) == 1
if 'T3D:' not in s:
    s = s.replace(a, '''    if (src_t)
        FALLBACK_MSG("T3D: args src %d:%d dst %d:%d wh %d:%d | src box %d:%d %d:%d transformed %d:%d %d:%d untransformed %d:%d %d:%d dst box %d:%d %d:%d | clip_src %d discards %d wrap %d tex_sel %d pix %dx%d\\n",
                     src_x, src_y, dst_x, dst_y, width, height,
                     src.x0, src.y0, src.x1, src.y1,
                     src_transformed.x0, src_transformed.y0, src_transformed.x1, src_transformed.y1,
                     src_untransformed.x0, src_untransformed.y0, src_untransformed.x1, src_untransformed.y1,
                     dst.x0, dst.y0, dst.x1, dst.y1,
                     clip_src, draw_state->discards_clip, draw_state->src.coords_wrap, draw_state->src.tex_sel, swidth, sheight);
''' + a)
    a2 = '''degenerate:
'''
    assert s.count(a2) == 1
    s = s.replace(a2, a2 + '''    if (draw_state->src.transform_coords)
        FALLBACK_MSG("T3D: DEGENERATE src %d:%d dst %d:%d wh %d:%d optimized_out %d\\n", src_x, src_y, dst_x, dst_y, width, height, draw_state->optimized_out);
''')
    open(p, 'w').write(s)
