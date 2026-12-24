#!/usr/bin/python3
# uifps.py LOG: frames the window process showed per second in the busiest 8 s (from GRATE_READ_MAP_LOG=1 output)
import sys
t = []
for l in open(sys.argv[1], errors='replace'):
    if 'read map' in l:
        try: t.append(int(l.split()[-2]))
        except ValueError: pass
best = 0; j = 0
for i in range(len(t)):
    while t[i] - t[j] > 8000: j += 1
    best = max(best, i - j + 1)
print('%.1f frames shown per second' % (best / 8.0))
