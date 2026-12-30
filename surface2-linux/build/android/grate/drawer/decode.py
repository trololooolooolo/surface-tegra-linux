#!/usr/bin/env python3
"""decode.py <cmdbuf trace> [thread]: decode the host1x command streams of gr3d/gr2d jobs
(debugfs trace_cmdbuf) into one line per draw / 2D op: target, scissor, indices, textures, FP size."""
import re, sys, collections
rx = re.compile(r'^\s*(.+?-\d+)\s+\[\d+\]\s+\S+\s+([\d.]+):\s+(\w+):\s+(.*)$')
thr = sys.argv[2] if len(sys.argv) > 2 else None
jobs = []; cur = None
for l in open(sys.argv[1]):
    m = rx.match(l)
    if not m: continue
    who, t, ev, r = m.group(1), float(m.group(2)), m.group(3), m.group(4)
    if thr and who != thr: continue
    if ev == 'host1x_channel_submit':
        cur = dict(t=t, who=who, unit=re.search(r'name=\S+?\.(\w+)', r).group(1),
                   incrs=int(re.search(r'incrs=(\d+)', r).group(1)), words=[])
        jobs.append(cur)
    elif ev == 'host1x_cdma_push_gather' and cur is not None:
        hx = re.search(r'contents=\[(.*)\]', r).group(1).split()
        b = bytes(int(x, 16) for x in hx)
        cur['words'] += [int.from_bytes(b[i:i + 4], 'little') for i in range(0, len(b), 4)]
def writes(words):
    """yield (class, reg, value) for every register write"""
    i = 0; cls = 0
    words = words + [0] * 70000
    end = len(words) - 70000
    while i < end:
        w = words[i]; op = w >> 28; i += 1
        if op == 0:
            cls = (w >> 6) & 0x3ff; off = (w >> 16) & 0xfff; mask = w & 0x3f
            for b in range(6):
                if mask >> b & 1: yield cls, off + b, words[i]; i += 1
        elif op == 1:
            off = (w >> 16) & 0xfff; n = w & 0xffff
            for k in range(n): yield cls, off + k, words[i + k]
            i += n
        elif op == 2:
            off = (w >> 16) & 0xfff; n = w & 0xffff
            for k in range(n): yield cls, off, words[i + k]
            i += n
        elif op == 3:
            off = (w >> 16) & 0xfff; mask = w & 0xffff
            for b in range(16):
                if mask >> b & 1: yield cls, off + b, words[i]; i += 1
        elif op == 4:
            yield cls, (w >> 16) & 0xfff, w & 0xffff
        elif op == 5:  # restart
            pass
        elif op == 6:  # gather
            i += 1
        else:
            pass
out = []
for j in jobs:
    st = {}; draws = []; tex_written = set(); n_execs = 0; n_alu = 0; tex_inst = 0
    for cls, reg, v in writes(j['words']):
        st[(cls, reg)] = v
        if j['unit'] == 'gr3d' and cls == 0x60:
            if 0x710 <= reg < 0x720: tex_written.add(reg - 0x710)
            if reg == 0x701: tex_inst += 1
            if reg == 0x804: n_alu += 1
            if reg == 0x123:
                rtp = st.get((0x60, 0xe11), 0); pitch = (rtp >> 8) & 0x1ffff
                sh = st.get((0x60, 0x350), 0); sv = st.get((0x60, 0x351), 0)
                ptr = st.get((0x60, 0xe01), 0)
                vx = 0
                draws.append(dict(rt=ptr, pitch=pitch, fmt=(rtp >> 2) & 0x1f,
                                  sc=(sh >> 16, sh & 0xffff, sv >> 16, sv & 0xffff),
                                  idx=(v >> 20) + 1, tex=len(tex_written), execs=tex_inst, alu=n_alu // 8,
                                  rtmask=st.get((0x60, 0x903), 0), stencil=st.get((0x60, 0x402), 0) & 0x20,
                                  zs_ptr=st.get((0x60, 0xe00), 0)))
                tex_written = set(); tex_inst = 0; n_alu = 0
        if j['unit'] == 'gr2d' and reg == 0x038:
            draws.append(dict(op='2d', mode=st.get((cls, 0x01f), 0), dst=st.get((cls, 0x02b), 0),
                              dpitch=st.get((cls, 0x02e), 0), size=v))
    j['draws'] = draws
prev = None
for k, j in enumerate(jobs):
    nxt = jobs[k + 1]['t'] if k + 1 < len(jobs) else j['t']
    print('%.4f +%6.2f ms %s %s incrs=%d words=%d' % (j['t'], (nxt - j['t']) * 1000, j['who'], j['unit'], j['incrs'], len(j['words'])))
    for d in j['draws']:
        if d.get('op') == '2d':
            w = d['size'] & 0xffff; h = d['size'] >> 16
            print('     2D %s %dx%d dst %08x pitch %d' % ('fill' if d['mode'] & 0x40 else 'copy', w, h, d['dst'], d['dpitch']))
        else:
            x0, x1, y0, y1 = d['sc']
            print('     draw rt %08x pitch %5d (w~%4d) scissor %4d..%4d x %4d..%4d (%4dx%4d) idx %4d tex %d execs %d alu %d%s' % (
                d['rt'], d['pitch'], d['pitch'] // 4, x0, x1, y0, y1, x1 - x0, y1 - y0, d['idx'], d['tex'], d['execs'], d['alu'],
                ' STENCIL' if d['stencil'] else ''))
