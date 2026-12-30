#!/usr/bin/env python3
"""kstack.py <psample output with PSAMPLE_KSTACK=1> <kallsyms> [tid] [depth]: kernel samples grouped by
call chain (leaf first), and the kernel time attributed to each syscall/entry-level caller."""
import sys, bisect, collections
k = sorted((int(l.split()[0], 16), l.split()[2]) for l in open(sys.argv[2]) if l.split()[1] in 'tTwW')
ka = [x[0] for x in k]; kn = [x[1] for x in k]
tid = sys.argv[3] if len(sys.argv) > 3 and sys.argv[3] != '-' else None
depth = int(sys.argv[4]) if len(sys.argv) > 4 else 6
def sym(a):
    j = bisect.bisect_right(ka, a) - 1
    return kn[j] if j >= 0 else '?'
n = 0; nk = 0; chains = collections.Counter(); incl = collections.Counter()
for l in open(sys.argv[1]):
    if l.startswith('MAPS'): break
    f = l.split()
    if tid and f[0] != tid: continue
    n += 1
    ip = int(f[1], 16)
    if ip < 0xc0000000: continue
    nk += 1
    cc = [int(x, 16) for x in f[2].split(',') if x] if len(f) > 2 else [ip]
    names = [sym(a) for a in cc if a >= 0xc0000000]
    chains[' < '.join(names[:depth])] += 1
    for s in set(names): incl[s] += 1
print('%d samples, %d in the kernel (%.1f%%)' % (n, nk, 100 * nk / max(n, 1)))
print('-- inclusive (share of all samples)')
for s, c in incl.most_common(40): print('%6.1f%%  %s' % (100 * c / n, s))
print('-- chains')
for s, c in chains.most_common(30): print('%6.1f%%  %s' % (100 * c / n, s))
