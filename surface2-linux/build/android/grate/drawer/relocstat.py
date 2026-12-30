#!/usr/bin/env python3
"""relocstat.py <cmdbuf trace> [thread]: per gr3d job, the relocated pointer writes (RT, attribs,
textures, index) and how many of them repeat the value the same register already got earlier in
the same job (what a per-job "last pointer" cache would leave out)."""
import sys, collections
src = open(__file__.replace('relocstat.py', 'decode.py')).read().split('\nout = []')[0]
exec(compile(src, 'decode.py', 'exec'))
def kind(reg):
    if 0xe00 <= reg < 0xe10: return 'rt'
    if 0x100 <= reg < 0x120 and reg % 2 == 0: return 'attrib'
    if reg == 0x121: return 'index'
    if 0x710 <= reg < 0x720: return 'tex'
    return None
tot = collections.Counter(); red = collections.Counter(); draws = 0
for j in jobs:
    if j['unit'] != 'gr3d': continue
    last = {}
    for cls, reg, v in writes(j['words']):
        if cls != 0x60: continue
        if reg == 0x123: draws += 1
        k = kind(reg)
        if not k or (k == 'rt' and v == 0): continue
        tot[k] += 1
        if last.get(reg) == v: red[k] += 1
        last[reg] = v
print('%d draws' % draws)
for k in tot: print('%-7s %6d writes (%.2f/draw), %6d repeat a value already set in the job (%.0f%%)' % (k, tot[k], tot[k] / draws, red[k], 100 * red[k] / tot[k]))
print('all     %6d (%.2f/draw), repeats %d (%.0f%%)' % (sum(tot.values()), sum(tot.values()) / draws, sum(red.values()), 100 * sum(red.values()) / sum(tot.values())))
