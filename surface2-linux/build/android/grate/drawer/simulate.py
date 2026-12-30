#!/usr/bin/env python3
"""simulate.py <trace> <framestats> <thread>: per frame, the measured RenderThread time and an
estimate with one job in flight (CPU builds job i+1 while the GPU runs job i; sum of max(cpu, gpu))."""
import re, sys, statistics as st
rx = re.compile(r'^\s*(.+?-\d+)\s+\[\d+\]\s+\S+\s+([\d.]+):\s+(\w+):\s+(.*)$')
thr = sys.argv[3]
rows = []; hdr = None
for l in open(sys.argv[2]):
    l = l.strip().rstrip(',')
    if l.startswith('Flags,'): hdr = l.split(','); continue
    if hdr and l[:2] == '0,':
        v = l.split(',')
        if len(v) >= len(hdr): rows.append(dict(zip(hdr, map(int, v))))
calls = []; pend = None
for l in open(sys.argv[1]):
    m = rx.match(l)
    if not m or m.group(1) != thr: continue
    t = float(m.group(2)); ev = m.group(3); r = m.group(4)
    if ev == 'sys_enter': pend = (t, int(r.split(', ')[1], 16) & 0xff)
    elif ev == 'sys_exit' and pend: calls.append((pend[0], t, pend[1])); pend = None
meas = []; est = []; est_nowait = []
for r in rows:
    a = r['IssueDrawCommandsStart'] / 1e9; b = r['SwapBuffers'] / 1e9
    w = [c for c in calls if a <= c[0] <= b and c[2] == 0x44]   # SYNCPT_WAIT = end of a job
    if not w: continue
    t = a; seq = []
    for c in w:
        seq.append(((c[0] - t) * 1000, (c[1] - c[0]) * 1000)); t = c[1]
    tail = (b - t) * 1000
    m_ = (b - a) * 1000
    # cpu_i = time before wait i (build + submit), gpu_i = wait i (lower bound of GPU time)
    e = seq[0][0]
    for i in range(len(seq)):
        nxt_cpu = seq[i + 1][0] if i + 1 < len(seq) else tail
        e += max(seq[i][1], nxt_cpu)
    meas.append(m_); est.append(e)
print('frames %d: measured RenderThread draw p50 %.1f ms, one-job-in-flight estimate p50 %.1f ms' % (len(meas), st.median(meas), st.median(est)))
