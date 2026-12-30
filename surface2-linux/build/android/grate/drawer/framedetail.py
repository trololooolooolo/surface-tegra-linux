#!/usr/bin/env python3
"""framedetail.py <trace> <framestats> <renderthread-name>: for each frame inside the trace, the
IssueDrawCommandsStart..SwapBuffers window split into: running, runnable (preempted), sleeping in
SYNCPT_WAIT, in SUBMIT, sleeping elsewhere (futex etc.), plus jobs/draws."""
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
ev = []
for l in open(sys.argv[1]):
    m = rx.match(l)
    if m: ev.append((float(m.group(2)), m.group(1), m.group(3), m.group(4)))
t0, t1 = ev[0][0], ev[-1][0]
# thread state timeline: list of (t, state) with state in run / R / S / D, and ioctl intervals
tl = []; io = []; pend = None; jobs = []
for t, who, e, r in ev:
    if e == 'sched_switch':
        pp = re.search(r'prev_pid=(\d+)', r).group(1); np_ = re.search(r'next_pid=(\d+)', r).group(1)
        if pp == tid: tl.append((t, re.search(r'prev_state=(\S+)', r).group(1)[0]))
        if np_ == tid: tl.append((t, 'run'))
    elif who == thr and e == 'sys_enter': pend = (t, int(r.split(', ')[1], 16) & 0xff)
    elif who == thr and e == 'sys_exit' and pend: io.append((pend[0], t, pend[1])); pend = None
    elif who == thr and e == 'host1x_channel_submit':
        jobs.append((t, int(re.search(r'incrs=(\d+)', r).group(1)), re.search(r'name=\S+?\.(\w+)', r).group(1)))
def overlap(a, b, c, d): return max(0.0, min(b, d) - max(a, c))
print('frame  window  run  preempt  wait  submit  sleep-other  D   jobs draws  (ms)')
res = []
for r in rows:
    a, b = r['IssueDrawCommandsStart'] / 1e9, r['SwapBuffers'] / 1e9
    if a < t0 or b > t1: continue
    s = collections.Counter()
    st_prev, tp = None, a
    for t, stt in tl:
        if t <= a: st_prev = stt; continue
        if t >= b: break
        if st_prev: s[st_prev] += t - tp
        st_prev, tp = stt, t
    if st_prev: s[st_prev] += b - tp
    w = sum(overlap(x, y, a, b) for x, y, n in io if n == 0x44); su = sum(overlap(x, y, a, b) for x, y, n in io if n == 0x48)
    j = [x for x in jobs if a <= x[0] <= b]
    sl = s['S'] - w - max(0, su - 0)  # sleep not inside an ioctl (submit is mostly running)
    row = ((b - a) * 1e3, s['run'] * 1e3, s['R'] * 1e3, w * 1e3, su * 1e3, max(0, s['S'] * 1e3 - w * 1e3), s['D'] * 1e3, len(j), sum(x[1] for x in j if x[2] == 'gr3d'))
    res.append(row)
    print('%5d %7.1f %5.1f %7.1f %5.1f %6.1f %10.1f %5.1f %4d %5d' % ((len(res),) + row))
if res:
    print('median', ' '.join('%.1f' % st.median(x) for x in zip(*res)))
