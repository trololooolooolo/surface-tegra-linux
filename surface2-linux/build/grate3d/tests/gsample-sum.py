#!/usr/bin/python3
# gsample-sum.py LOG: where the sampled thread was (innermost frame, and the call path)
import re, sys, collections
ss = open(sys.argv[1], errors='replace').read().split('==SAMPLE')[1:]
top = collections.Counter(); path = collections.Counter(); lib = collections.Counter()
for s in ss:
    fr = []
    for l in s.splitlines():
        m = re.match(r'#\d+ +(?:0x[0-9a-f]+ in )?(\S+) \(.*?\)(?: from (\S+)| at (\S+))?', l)
        if m: fr.append((m.group(1), (m.group(2) or m.group(3) or '').split('/')[-1]))
    if not fr: continue
    top[fr[0][0] + ' @' + fr[0][1]] += 1; lib[fr[0][1]] += 1
    path[' < '.join(f for f, l in fr if f != '??')[:260]] += 1
n = sum(top.values()); print('samples', n)
print('by library:', ', '.join('%s %d%%' % (k, 100 * c / n) for k, c in lib.most_common(6)))
for k, c in top.most_common(10): print('  %3d%% %s' % (100 * c / n, k))
print('paths:')
for k, c in path.most_common(8): print('  %3d%% %s' % (100 * c / n, k))
