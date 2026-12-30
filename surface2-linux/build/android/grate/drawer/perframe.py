#!/usr/bin/env python3
"""perframe.py <trace> <framestats> <renderthread-name>: within each frame's
IssueDrawCommandsStart..SwapBuffers window: jobs by kind, time in SYNCPT_WAIT / SUBMIT ioctls, CPU running."""
import re, sys, collections, statistics as st
rx = re.compile(r'^\s*(.+?-\d+)\s+\[\d+\]\s+\S+\s+([\d.]+):\s+(\w+):\s+(.*)$')
thr = sys.argv[3]; tid = thr.rsplit('-', 1)[1]
rows = []; hdr = None
for l in open(sys.argv[2]):
    l = l.strip().rstrip(',')
    if l.startswith('Flags,'): hdr = l.split(','); continue
    if hdr and l[:2] == '0,':
        v = l.split(',')
        if len(v) >= len(hdr): rows.append(dict(zip(hdr, map(int, v))))
win = [(r['IssueDrawCommandsStart'] / 1e9, r['SwapBuffers'] / 1e9, r['FrameCompleted'] / 1e9) for r in rows]
ev = []
for l in open(sys.argv[1]):
    m = rx.match(l)
    if not m: continue
    ev.append((float(m.group(2)), m.group(1), m.group(3), m.group(4)))
res = []
for (a, b, c) in win:
    s = collections.Counter(); pend = None; running = 0.0; run_since = None; cur = None
    for t, who, e, r in ev:
        if t < a or t > b: continue
        if who == thr and e == 'sys_enter': pend = (t, int(r.split(', ')[1], 16) & 0xff)
        elif who == thr and e == 'sys_exit' and pend:
            t0, nr = pend; pend = None; dd = (t - t0) * 1000
            if nr == 0x48: s['submit_ms'] += dd
            elif nr == 0x44:
                s['wait_ms'] += dd
                if cur: s['wait_' + cur] += dd
            else: s['other_ioctl_ms'] += dd
        elif who == thr and e == 'host1x_channel_submit':
            unit = re.search(r'name=\S+?\.(\w+)', r).group(1); rel = int(re.search(r'relocs=(\d+)', r).group(1))
            inc = int(re.search(r'incrs=(\d+)', r).group(1))
            cur = 'fill' if unit == 'gr2d' and rel == 1 else 'copy' if unit == 'gr2d' else ('3d_1' if inc == 1 else '3d_n')
            s['n_' + cur] += 1
            if unit == 'gr3d': s['draws'] += inc
        elif e == 'sched_switch':
            pp = re.search(r'prev_pid=(\d+)', r).group(1); np_ = re.search(r'next_pid=(\d+)', r).group(1)
            if np_ == tid: run_since = t
            if pp == tid:
                if run_since is None: run_since = a
                running += t - run_since; run_since = None
    if run_since is not None: running += b - run_since
    s['running_ms'] = running * 1000; s['window_ms'] = (b - a) * 1000
    res.append(s)
keys = ['window_ms', 'running_ms', 'wait_ms', 'submit_ms', 'other_ioctl_ms', 'n_copy', 'n_fill', 'n_3d_1', 'n_3d_n', 'draws',
        'wait_copy', 'wait_fill', 'wait_3d_1', 'wait_3d_n']
print('%d frames, median per frame:' % len(res))
for k in keys:
    x = [r[k] for r in res]
    print('  %-16s p50 %7.2f  mean %7.2f' % (k, st.median(x), st.mean(x)))
