#!/usr/bin/python3
# vlcstats.py [port]: live figures from a running VLC (started with --extraintf rc --rc-host 127.0.0.1:PORT):
# stream resolution / frame rate / codec, and frames displayed / lost per second measured from VLC's counters.
import re, socket, sys, time
s = socket.create_connection(('127.0.0.1', int(sys.argv[1]) if len(sys.argv) > 1 else 4212)); s.settimeout(0.6)
def ask(cmd):
    s.sendall(cmd.encode() + b'\n'); out = b''
    try:
        while True: out += s.recv(65536)
    except socket.timeout: pass
    return out.decode(errors='replace')
def num(text, key):
    m = re.search(key + r'\s*:\s*(\d+)', text); return int(m.group(1)) if m else 0
ask('')
info = ask('info')
want = ('Codec', 'Video resolution', 'Frame rate', 'Decoded format')
head = [l.strip('| ').strip() for l in info.splitlines() if any(w in l for w in want)]
t0 = time.time(); d0 = l0 = None
while True:
    st = ask('stats'); now = time.time()
    dec, disp, lost = num(st, 'video decoded'), num(st, 'frames displayed'), num(st, 'frames lost')
    print('\033[2J\033[H' + 'VLC statistics (rc interface)\n')
    for l in head[:5]: print(' ', l)
    print('\n  video decoded   : %d\n  frames displayed: %d\n  frames lost     : %d' % (dec, disp, lost))
    if d0 is not None and now > t0:
        print('\n  last %.1f s: %.1f fps shown, %d lost' % (now - t0, (disp - d0) / (now - t0), lost - l0))
    t0, d0, l0 = now, disp, lost
    sys.stdout.flush(); time.sleep(3)
