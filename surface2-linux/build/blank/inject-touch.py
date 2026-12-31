#!/usr/bin/python3
# inject-touch.py [DEVICE-NAME-PART]: write one short touch into the touchscreen's own event device (as
# root), i.e. an event that looks like a real finger to everything reading the device. Test helper.
import glob, os, struct, sys, time
want = sys.argv[1] if len(sys.argv) > 1 else '03EB:843C'
for p in sorted(glob.glob('/dev/input/event*')):
    if want in open('/sys/class/input/%s/device/name' % os.path.basename(p)).read(): break
else: sys.exit('no such device')
E = struct.Struct('IIHHi'); fd = os.open(p, os.O_WRONLY)
def ev(t, c, v): os.write(fd, E.pack(0, 0, t, c, v))
ev(3, 0x2f, 0); ev(3, 0x39, 4242); ev(3, 0x35, 2000); ev(3, 0x36, 2000); ev(1, 0x14a, 1); ev(0, 0, 0)
time.sleep(0.08)
ev(3, 0x39, -1); ev(1, 0x14a, 0); ev(0, 0, 0)
print('touch sent to', p)
