#!/usr/bin/python3
# touchswipe.py X Y DY [count] [ms]: inject one-finger swipes into the touchscreen as seen by X
# (the "longpress touchscreen" device), from screen pixel X,Y moving DY pixels, `count` times,
# each taking `ms` milliseconds.  Run as root on the tablet.  For scroll tests with a real gesture.
import fcntl, glob, os, struct, sys, time, array
x, y, dy = int(sys.argv[1]), int(sys.argv[2]), int(sys.argv[3])
count = int(sys.argv[4]) if len(sys.argv) > 4 else 1
ms = int(sys.argv[5]) if len(sys.argv) > 5 else 300
dev = None
for p in sorted(glob.glob('/sys/class/input/event*')):
    if open(p + '/device/name').read().strip() == 'longpress touchscreen':
        dev = '/dev/input/' + os.path.basename(p)
if not dev:
    sys.exit('no "longpress touchscreen" device')
fd = os.open(dev, os.O_RDWR)
def absinfo(code):
    a = array.array('i', [0] * 6)
    fcntl.ioctl(fd, 0x80184540 + code, a)      # EVIOCGABS
    return a[1], a[2]
(x0, x1), (y0, y1) = absinfo(0x35), absinfo(0x36)
W, H = 1920, 1080
def ev(t, c, v):
    os.write(fd, struct.pack('llHHi', 0, 0, t, c, v))
def pos(px, py):
    ev(3, 0x35, x0 + (x1 - x0) * px // W); ev(3, 0x36, y0 + (y1 - y0) * py // H)
tid = int(time.time()) & 0x7fff
for n in range(count):
    ev(3, 0x2f, 0); ev(3, 0x39, tid + n); pos(x, y); ev(1, 0x14a, 1); ev(0, 0, 0)
    steps = max(4, ms // 12)
    for i in range(1, steps + 1):
        time.sleep(ms / 1000 / steps)
        pos(x, y + dy * i // steps); ev(0, 0, 0)
    ev(3, 0x39, -1); ev(1, 0x14a, 0); ev(0, 0, 0)
    time.sleep(0.25)
print('device %s x %d..%d y %d..%d, %d swipes' % (dev, x0, x1, y0, y1, count))
