#!/usr/bin/env python3
"""jobs.py <trace> <thread>: each host1x job of the thread with the SUBMIT and SYNCPT_WAIT ioctls
that follow it (the driver submits and waits synchronously); totals by job kind."""
import re, sys, collections
rx = re.compile(r'^\s*(.+?-\d+)\s+\[\d+\]\s+\S+\s+([\d.]+):\s+(\w+):\s+(.*)$')
thr = sys.argv[2]
jobs = []; pend = None; cur = None; first = last = None
for l in open(sys.argv[1]):
    m = rx.match(l)
    if not m or m.group(1) != thr: continue
    t = float(m.group(2)); ev = m.group(3); r = m.group(4)
    first = first or t; last = t
    if ev == 'sys_enter':
        pend = (t, int(r.split(', ')[1], 16) & 0xff)
    elif ev == 'sys_exit' and pend:
        t0, nr = pend; pend = None; d = (t - t0) * 1000
        if cur is not None:
            if nr == 0x48: cur['submit'] += d
            elif nr == 0x44: cur['wait'] += d; cur['end'] = t; jobs.append(cur); cur = None
    elif ev == 'host1x_channel_submit':
        unit = re.search(r'name=\S+?\.(\w+)', r).group(1)
        cur = dict(unit=unit, incr=int(re.search(r'incrs=(\d+)', r).group(1)),
                   relocs=int(re.search(r'relocs=(\d+)', r).group(1)), t=t, submit=0.0, wait=0.0)
def kind(j):
    if j['unit'] == 'gr2d': return 'gr2d ' + ('fill (clear)' if j['relocs'] == 1 else 'copy (shadow)')
    return 'gr3d %d draw%s' % (j['incr'] - 0, '' if j['incr'] == 1 else 's')
agg = collections.defaultdict(lambda: [0, 0.0, 0.0, []])
for j in jobs:
    a = agg[kind(j)]; a[0] += 1; a[1] += j['wait']; a[2] += j['submit']; a[3].append(j['wait'])
span = (last - first) * 1000
print('thread %s, span %.0f ms, %d jobs' % (thr, span, len(jobs)))
print('%-22s %6s %10s %9s %9s %9s' % ('job', 'n', 'wait ms', 'avg wait', 'max wait', 'submit ms'))
tw = ts = 0
for k in sorted(agg, key=lambda k: -agg[k][1]):
    n, w, s, ws = agg[k]; tw += w; ts += s
    print('%-22s %6d %10.1f %9.3f %9.2f %9.1f' % (k, n, w, w / n, max(ws), s))
print('total wait %.1f ms, submit %.1f ms' % (tw, ts))
# waits by size bucket
b = collections.Counter(); bw = collections.Counter()
for j in jobs:
    w = j['wait']; k = '<0.1' if w < .1 else '<0.5' if w < .5 else '<2' if w < 2 else '<5' if w < 5 else '>=5'
    b[k] += 1; bw[k] += w
print('wait buckets:', ', '.join('%s ms: %d jobs %.0f ms' % (k, b[k], bw[k]) for k in ['<0.1', '<0.5', '<2', '<5', '>=5']))
