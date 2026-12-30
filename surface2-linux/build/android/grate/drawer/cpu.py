#!/usr/bin/env python3
"""cpu.py <trace-prefix> <seconds>: per-thread CPU % between .cpu0 and .cpu1 (utime+stime, 100 Hz)."""
import sys
def rd(p):
    d = {}
    for l in open(p):
        f = l.split()
        if len(f) >= 3: d[f[0]] = (int(f[1]) + int(f[2]), ' '.join(f[3:]))
    return d
a = rd(sys.argv[1] + '.cpu0'); b = rd(sys.argv[1] + '.cpu1'); s = float(sys.argv[2])
r = sorted(((b[t][0] - a[t][0]) / s, t, b[t][1]) for t in b if t in a)
for p, t, n in r[::-1][:12]: print('%6.1f%%  %s %s' % (p, t, n))
