#!/usr/bin/python3
# gsample-wk.py LOG MAPS [SYMS.gz] [depth]: summarise a gsample.sh log whose frames are inside
# libwebkit2gtk (the tablet has no symbols for it).  SYMS.gz is "nm -C -n" of the matching debug
# file (downloads/webkit-dbgsym/, made from the -dbgsym package of the installed version).
# Prints: share of samples per category, the hottest leaf functions, the hottest "inclusive"
# functions (anywhere in the stack), the commonest stacks and a top-down call tree.
import bisect, collections, glob, gzip, os, re, sys
log, maps = sys.argv[1], sys.argv[2]
here = os.path.dirname(os.path.abspath(__file__))
syms = sys.argv[3] if len(sys.argv) > 3 else sorted(glob.glob(here + '/../../downloads/webkit-dbgsym/*.syms.gz'))[-1]
depth = int(sys.argv[4]) if len(sys.argv) > 4 else 7
base = None
for l in open(maps):
    f = l.split()
    if len(f) > 5 and 'libwebkit2gtk-4.1.so' in f[5] and f[2] == '00000000':
        base = int(f[0].split('-')[0], 16); break
if base is None:
    for l in open(maps):
        f = l.split()
        if len(f) > 5 and 'libwebkit2gtk-4.1.so' in f[5]:
            base = int(f[0].split('-')[0], 16) - int(f[2], 16); break
addrs, names = [], []
for l in gzip.open(syms, 'rt', errors='replace'):
    a, _, n = l.rstrip('\n').split(' ', 2)
    addrs.append(int(a, 16) & ~1); names.append(n)
def short(n):
    n = re.sub(r'\(.*', '', n)
    n = re.sub(r'<[^<>]*>', '', n); n = re.sub(r'<[^<>]*>', '', n)
    return n.replace('WebCore::', '').replace('WebKit::', 'WK::')[:70]
def sym(pc):
    i = bisect.bisect_right(addrs, pc - base) - 1
    return short(names[i]) if i >= 0 else '?'
leaf, incl, stacks, n = collections.Counter(), collections.Counter(), collections.Counter(), 0
tree = {}
idle = 0
for s in open(log, errors='replace').read().split('==SAMPLE')[1:]:
    fr = []
    for l in s.splitlines():
        m = re.match(r'#\d+\s+(?:0x([0-9a-f]+) in )?(\S+) \(', l)
        if not m: continue
        pc, name = m.group(1), m.group(2)
        if name.strip('?') == '':                     # gdb prints ?? or ??? for a frame without a symbol
            lib = re.search(r'\) (?:from|at) \S*/([^/ ]+)', l)
            if pc and lib and 'libwebkit2gtk' in lib.group(1): name = sym(int(pc, 16))
            else: name = '?' + (lib.group(1).split('.so')[0][:24] if lib else '')
        fr.append(short(name))
    if not fr: continue
    if any('poll' in f for f in fr[:5]): idle += 1; continue
    n += 1; leaf[fr[0]] += 1
    for f in set(fr): incl[f] += 1
    stacks[' < '.join(fr[:depth])] += 1
    node = tree                                   # top-down tree, recursion collapsed
    prev = None
    for f in reversed(fr):
        if f == prev or f.startswith(('?', '__libc_start', 'WK::WebProcessMain', 'WTF::RunLoop')): continue
        prev = f
        node = node.setdefault(f, [0, {}]); node[0] += 1; node = node[1]
print('%d busy samples, %d idle' % (n, idle))
print('\n-- leaf functions'); [print('%4d %s' % (v, k)) for k, v in leaf.most_common(18)]
print('\n-- anywhere in the stack'); [print('%4d %s' % (v, k)) for k, v in incl.most_common(40)]
print('\n-- stacks'); [print('%4d %s' % (v, k)) for k, v in stacks.most_common(10)]
def show(t, ind, minimum):
    for k, (c, sub) in sorted(t.items(), key=lambda kv: -kv[1][0]):
        if c < minimum: continue
        print('%s%3d %s' % ('  ' * ind, c, k)); show(sub, ind + 1, minimum)
print('\n-- call tree (samples; recursion and unresolved frames collapsed)'); show(tree, 0, max(2, n // 40))
