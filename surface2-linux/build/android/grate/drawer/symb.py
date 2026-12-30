#!/usr/bin/env python3
"""symb.py <psample output> [lib=unstripped.so ...]: samples per library, and per function for the
libraries given with an unstripped copy (file offset -> vaddr through the ELF program headers, nm -n)."""
import sys, bisect, subprocess, collections, struct, os
samples, maps = [], []
mode = 0
for l in open(sys.argv[1]):
    if l.startswith('MAPS'): mode = 1; continue
    if mode == 0:
        t, ip = l.split(); samples.append((int(t), int(ip, 16)))
    else:
        f = l.split()
        a, b = (int(x, 16) for x in f[0].split('-'))
        maps.append((a, b, int(f[2], 16), f[5] if len(f) > 5 else '[anon]'))
maps.sort(); starts = [m[0] for m in maps]
unstr = dict(a.split('=', 1) for a in sys.argv[2:])
kall = None
if 'kallsyms' in unstr:
    k = sorted((int(l.split()[0], 16), l.split()[2]) for l in open(unstr.pop('kallsyms')) if l.split()[1] in 'tTwW')
    kall = ([x[0] for x in k], [x[1] for x in k])
def loads(path):
    d = open(path, 'rb').read()
    phoff, = struct.unpack_from('<I', d, 28); phentsize, phnum = struct.unpack_from('<HH', d, 42)
    r = []
    for i in range(phnum):
        p = struct.unpack_from('<8I', d, phoff + i * phentsize)
        if p[0] == 1: r.append((p[1], p[2], p[4]))   # offset, vaddr, filesz
    return r
syms = {}
def symtab(spec):
    # spec: "file" or "symfile:elffile" (e.g. extracted .gnu_debugdata + the library itself)
    path, elf = (spec.split(':', 1) + [None])[:2]; elf = elf or path
    if spec not in syms:
        out = subprocess.run(['nm', '-n', '-C', '--defined-only', path], capture_output=True, text=True).stdout
        out += subprocess.run(['nm', '-n', '-C', '-D', '--defined-only', elf], capture_output=True, text=True).stdout
        s = []
        for l in out.splitlines():
            f = l.split(None, 2)
            if len(f) == 3 and f[1] in 'tTwW': s.append((int(f[0], 16) & ~1, f[2]))
        s.sort(); syms[spec] = ([x[0] for x in s], [x[1] for x in s], loads(elf))
    return syms[spec]
bylib = collections.Counter(); byfn = collections.Counter()
for t, ip in samples:
    if ip >= 0xc0000000:
        bylib['[kernel]'] += 1
        if kall:
            j = bisect.bisect_right(kall[0], ip) - 1; byfn['[k]:' + kall[1][j]] += 1
        continue
    i = bisect.bisect_right(starts, ip) - 1
    if i < 0 or ip >= maps[i][1]: bylib['?'] += 1; continue
    a, b, off, name = maps[i]; base = os.path.basename(name); bylib[base] += 1
    if base in unstr:
        fo = ip - a + off
        addrs, names, ld = symtab(unstr[base])
        va = next((fo - o + v for o, v, sz in ld if o <= fo < o + sz), fo)
        j = bisect.bisect_right(addrs, va) - 1
        byfn[base + ':' + (names[j] if j >= 0 else '?')] += 1
n = len(samples)
print('%d samples' % n)
for k, v in bylib.most_common(15): print('%6.1f%%  %s' % (100 * v / n, k))
print()
for k, v in byfn.most_common(40): print('%6.1f%%  %s' % (100 * v / n, k[:150]))
