#!/usr/bin/env python3
"""analyze.py <trace> [thread-substring]: per-thread DRM ioctl time by command, host1x jobs,
and a per-frame breakdown for the given thread (frames split at gaps > 8 ms without ioctls)."""
import re, sys, collections
tr = sys.argv[1]; want = sys.argv[2] if len(sys.argv) > 2 else 'RenderThread'
line_re = re.compile(r'^\s*(.+?)-(\d+)\s+\[(\d+)\]\s+\S+\s+([\d.]+):\s+(\w+):\s+(.*)$')
NAMES = {0x00:'GEM_CREATE',0x01:'GEM_MMAP',0x02:'SYNCPT_READ',0x03:'SYNCPT_INCR',0x04:'SYNCPT_WAIT',
         0x05:'OPEN_CHANNEL',0x06:'CLOSE_CHANNEL',0x07:'GET_SYNCPT',0x08:'SUBMIT',0x09:'GET_SYNCPT_BASE',
         0x0a:'GEM_SET_TILING',0x0b:'GEM_GET_TILING',0x0c:'GEM_SET_FLAGS',0x0d:'GEM_GET_FLAGS'}
def cmdname(c):
    c = int(c, 16)
    typ = (c >> 8) & 0xff; nr = c & 0xff
    if typ == 0x64:
        if nr >= 0x40: return 'TEGRA_' + NAMES.get(nr - 0x40, hex(nr))
        return 'DRM_%02x' % nr
    if typ == 0x62: return 'DMABUF_%02x' % nr
    return hex(c)
pending = {}; stats = collections.defaultdict(lambda: [0, 0.0, 0.0])
events = []  # (t, tid, kind, info)
for l in open(tr):
    m = line_re.match(l)
    if not m: continue
    comm, tid, cpu, t, ev, rest = m.groups(); t = float(t); key = comm + '-' + tid
    if ev == 'sys_enter':
        a = re.search(r'\(([0-9a-f]+), ([0-9a-f]+)', rest)
        pending[tid] = (t, cmdname(a.group(2)))
    elif ev == 'sys_exit' and tid in pending:
        t0, c = pending.pop(tid); d = (t - t0) * 1000
        s = stats[(key, c)]; s[0] += 1; s[1] += d; s[2] = max(s[2], d)
        events.append((t0, key, c, d))
    elif ev.startswith('host1x_channel_submit') and ev == 'host1x_channel_submit':
        nm = re.search(r'name=([^,]+)', rest).group(1).split('.')[-1]
        inc = int(re.search(r'syncpt_incrs=(\d+)', rest).group(1))
        rel = int(re.search(r'relocs=(\d+)', rest).group(1))
        events.append((t, key, 'JOB_' + nm, (inc, rel)))
print('%-34s %-24s %6s %9s %8s %7s' % ('thread', 'ioctl', 'n', 'total ms', 'avg ms', 'max'))
for (k, c), (n, tot, mx) in sorted(stats.items(), key=lambda x: -x[1][1]):
    if tot < 1: continue
    print('%-34s %-24s %6d %9.1f %8.3f %7.2f' % (k, c, n, tot, tot / n, mx))
# frames of the wanted thread
ev = sorted([e for e in events if want in e[1]])
frames = []; cur = []
for e in ev:
    if cur and e[0] - (cur[-1][0] + (cur[-1][3] if isinstance(cur[-1][3], float) else 0) / 1000) > 0.008:
        frames.append(cur); cur = []
    cur.append(e)
if cur: frames.append(cur)
print('\n%s: %d bursts (frames)' % (want, len(frames)))
print('%8s %7s %5s %5s %5s %8s %8s %8s %8s' % ('start', 'len ms', 'j3d', 'j2d', 'drw', 'wait ms', 'subm ms', 'other', 'gaps ms'))
agg = collections.Counter()
for f in frames:
    t0 = f[0][0]; last = f[-1]; t1 = last[0] + (last[3] / 1000 if isinstance(last[3], float) else 0)
    j3 = [e for e in f if e[2] == 'JOB_gr3d']; j2 = [e for e in f if e[2] == 'JOB_gr2d']
    draws = sum(e[3][0] for e in j3)
    w = sum(e[3] for e in f if e[2] == 'TEGRA_SYNCPT_WAIT'); s = sum(e[3] for e in f if e[2] == 'TEGRA_SUBMIT')
    o = sum(e[3] for e in f if isinstance(e[3], float) and e[2] not in ('TEGRA_SYNCPT_WAIT', 'TEGRA_SUBMIT'))
    L = (t1 - t0) * 1000
    print('%8.3f %7.2f %5d %5d %5d %8.2f %8.2f %8.2f %8.2f' % (t0, L, len(j3), len(j2), draws, w, s, o, L - w - s - o))
    if L > 20: agg.update({'n': 1, 'len': L, 'j3': len(j3), 'j2': len(j2), 'drw': draws, 'w': w, 's': s, 'o': o})
if agg['n']:
    n = agg['n']; print('\nframes > 20 ms: %d, average: len %.1f ms, %.1f 3D jobs, %.1f 2D jobs, %.1f draws, wait %.1f, submit %.1f, other ioctl %.1f, CPU outside ioctls %.1f ms' % (
        n, agg['len'] / n, agg['j3'] / n, agg['j2'] / n, agg['drw'] / n, agg['w'] / n, agg['s'] / n, agg['o'] / n, (agg['len'] - agg['w'] - agg['s'] - agg['o']) / n))
