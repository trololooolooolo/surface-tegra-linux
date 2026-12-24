#!/usr/bin/python3
# debug-fallback.py SRC: make xf86-video-opentegra log every EXA software fallback (stderr of Xorg,
# /var/log/lightdm/x-0.log) with the reason and the source matrix.  Diagnostic build only.
import sys
d = sys.argv[1]
p = d + '/src/exa/exa.h'; s = open(p).read()
a = '''#if 0
#define FALLBACK_MSG(fmt, args...) \\
    printf("FALLBACK: %s:%d/%s(): " fmt, __FILE__, __LINE__, __func__, ##args)'''
if a in s:
    s = s.replace(a, '''#if 1
#define FALLBACK_MSG(fmt, args...) \\
    fprintf(stderr, "FALLBACK: %s:%d/%s(): " fmt, __FILE__, __LINE__, __func__, ##args)''')
    open(p, 'w').write(s)
p = d + '/src/exa/composite.c'; s = open(p).read()
a = '''    FALLBACK_MSG("op: %s\\n", op_name(op));
'''
assert s.count(a) == 2
if 'src matrix' not in s:
    s = s.replace(a, a + '''    if (src_picture && src_picture->transform)
        FALLBACK_MSG("src matrix %x %x %x / %x %x %x / %x %x %x\\n",
                     src_picture->transform->matrix[0][0], src_picture->transform->matrix[0][1], src_picture->transform->matrix[0][2],
                     src_picture->transform->matrix[1][0], src_picture->transform->matrix[1][1], src_picture->transform->matrix[1][2],
                     src_picture->transform->matrix[2][0], src_picture->transform->matrix[2][1], src_picture->transform->matrix[2][2]);
''', 1)
    open(p, 'w').write(s)
