#!/usr/bin/env python3
"""Send a raw HCI Reset on the BT UART at several settings and print what comes back."""
import os, sys, termios, time, select, fcntl, struct
DEV = "/dev/ttyTHS1"
BAUD = {115200: termios.B115200, 921600: termios.B921600, 3000000: termios.B3000000, 1500000: termios.B1500000, 4000000: termios.B4000000}
def probe(baud, flow):
    fd = os.open(DEV, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    a = termios.tcgetattr(fd)
    a[0] = 0; a[1] = 0; a[3] = 0
    a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL | (termios.CRTSCTS if flow else 0)
    a[4] = a[5] = BAUD[baud]
    a[6][termios.VMIN] = 0; a[6][termios.VTIME] = 0
    termios.tcsetattr(fd, termios.TCSANOW, a)
    termios.tcflush(fd, termios.TCIOFLUSH)
    st = struct.unpack("I", fcntl.ioctl(fd, termios.TIOCMGET, b"\0\0\0\0"))[0]
    os.write(fd, bytes([0x01, 0x03, 0x0c, 0x00]))
    buf = b""; t = time.time()
    while time.time() - t < 1.2:
        if select.select([fd], [], [], 0.2)[0]:
            try: buf += os.read(fd, 256)
            except BlockingIOError: pass
    os.close(fd)
    print("baud %7d flow=%d CTS=%d -> %s" % (baud, flow, bool(st & termios.TIOCM_CTS), buf.hex() or "nothing"), flush=True)
for b in (3000000, 115200, 921600, 1500000, 4000000):
    for f in (1, 0):
        probe(b, f)
