#!/usr/bin/env python3
"""framestats.py <framestats>: per-stage medians of launcher frames (ms)."""
import sys, statistics as st
rows = []; hdr = None
for l in open(sys.argv[1]):
    l = l.strip().rstrip(',')
    if l.startswith('Flags,'): hdr = l.split(','); continue
    if hdr and l and l[0].isdigit() and l.count(',') >= len(hdr) - 2:
        v = l.split(',')
        if len(v) >= len(hdr) and v[0] == '0': rows.append(dict(zip(hdr, map(int, v))))
    elif hdr and l.startswith('---'): hdr = None if 'PROFILEDATA' in l and rows else hdr
d = lambda r, a, b: (r[b] - r[a]) / 1e6
stages = [('input+anim+layout (UI)', 'IntendedVsync', 'DrawStart'), ('record (UI draw)', 'DrawStart', 'SyncQueued'),
          ('wait for RenderThread', 'SyncQueued', 'SyncStart'), ('sync', 'SyncStart', 'IssueDrawCommandsStart'),
          ('issue draw cmds (GPU ioctls)', 'IssueDrawCommandsStart', 'SwapBuffers'), ('swap', 'SwapBuffers', 'FrameCompleted'),
          ('TOTAL vsync->completed', 'IntendedVsync', 'FrameCompleted')]
print('%d frames' % len(rows))
for n, a, b in stages:
    x = [d(r, a, b) for r in rows]
    print('%-32s p50 %6.2f  mean %6.2f  p90 %6.2f' % (n, st.median(x), st.mean(x), sorted(x)[int(len(x) * .9)]))
for k in ('DequeueBufferDuration', 'QueueBufferDuration'):
    x = [r[k] / 1e6 for r in rows]; print('%-32s p50 %6.2f  mean %6.2f' % (k, st.median(x), st.mean(x)))
x = [d(rows[i], 'IntendedVsync', 'IntendedVsync') for i in range(1)]
iv = [ (rows[i+1]['FrameCompleted'] - rows[i]['FrameCompleted'])/1e6 for i in range(len(rows)-1)]
print('interval between FrameCompleted p50 %.2f' % st.median(iv))
