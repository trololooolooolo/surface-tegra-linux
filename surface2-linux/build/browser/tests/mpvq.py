#!/usr/bin/python3
# mpvq.py [property ...]: ask the browser's embedded mpv (newest socket) for properties, or
# mpvq.py --cmd name args...: send it a command.
import glob, json, os, socket, sys
paths = sorted(glob.glob(os.path.join(os.environ.get('XDG_RUNTIME_DIR', '/run/user/%d' % os.getuid()), 'surface2-browser-mpv-*.sock')), key=os.path.getmtime)
if not paths:
    sys.exit('no player socket')
s = socket.socket(socket.AF_UNIX); s.connect(paths[-1]); f = s.makefile('rw')
def ask(cmd):
    f.write(json.dumps({'command': cmd, 'request_id': 7}) + '\n'); f.flush()
    while True:
        m = json.loads(f.readline())
        if m.get('request_id') == 7:
            return m
if sys.argv[1:2] == ['--cmd']:
    def val(a):
        try:
            return json.loads(a)        # true, false, numbers
        except ValueError:
            return a
    print(ask(sys.argv[2:3] + [val(a) for a in sys.argv[3:]]))
else:
    print(' '.join('%s=%s' % (p, ask(['get_property', p]).get('data')) for p in sys.argv[1:]))
