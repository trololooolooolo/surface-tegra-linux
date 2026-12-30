#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0
# Edits a Linux source tree; the inserted code is GPL-2.0.
"""tegra-video (Tegra20/114 VI) + host1x: no endless -ERESTARTSYS loop and no leaked fences when capture stops.

Seen on Android boot 49: the kernel OOM-killed Android minutes after a camera preview, with
kmalloc-128 at 618 MB; every OOM report came from the capture kthread (54080000.vi-out) in
host1x_fence_create <- host1x_syncpt_wait <- tegra20_chan_capture_kthread_start.

1. kthread_stop() sets TIF_NOTIFY_SIGNAL on the thread it stops, so every interruptible wait of that
   thread fails with -ERESTARTSYS from then on.  tegra20_channel_capture_frame() retries
   host1x_syncpt_wait() while it returns -ERESTARTSYS ("ERESTARTSYS workaround").  If stop_streaming
   (kthread_stop) comes while the kthread waits for a frame and that frame never arrives (sensor
   stalled or stopped), the loop never ends: it spins on a CPU and the process doing STREAMOFF hangs in
   kthread_stop.  Fix: leave the retry loop when kthread_should_stop().
2. host1x_syncpt_wait() cancels its fence only on timeout.  An interrupted wait (-ERESTARTSYS) leaves the
   fence in the syncpoint's interrupt list with the reference taken by enable_signaling until the
   threshold is reached - never, in case 1, so the spin leaked one 128-byte host1x_syncpt_fence per
   iteration (tens of thousands per second).  Fix: cancel the fence whenever the wait did not succeed.
   This also covers interrupted DRM_IOCTL_TEGRA_SYNCPT_WAIT / host1x uapi waits.
Idempotent. Usage: <script> <kernel tree>"""
import sys, os

K = sys.argv[1]

def patch(rel, pairs, tag):
    p = os.path.join(K, rel)
    s = open(p).read()
    done = 0
    for a, b in pairs:
        if b in s:
            done += 1
            continue
        if s.count(a) != len(pairs) and s.count(a) < 1:
            sys.exit(f"{tag}: anchor not found in {rel}")
        s = s.replace(a, b, 1)
    if done == len(pairs):
        print(f"{tag}: already applied")
        return
    open(p, 'w').write(s)
    print(f"{tag}: applied")

# 1. tegra20 VI: both retry loops (frame start, memory write ack)
p = os.path.join(K, 'drivers/staging/media/tegra-video/tegra20.c')
s = open(p).read()
old = "\t\t} while (err == -ERESTARTSYS);\n"
new = "\t\t} while (err == -ERESTARTSYS && !kthread_should_stop());\n"
old2 = "\t} while (err == -ERESTARTSYS);\n"
new2 = "\t} while (err == -ERESTARTSYS && !kthread_should_stop());\n"
if new in s and new2 in s:
    print("tegra20 vi restartsys loop: already applied")
else:
    assert s.count(old) == 1 and s.count(old2) == 2, (s.count(old), s.count(old2))
    s = s.replace(old, new)                      # frame start wait (two tabs)
    assert s.count(old2) == 1
    s = s.replace(old2, new2)                    # mw ack wait (one tab)
    open(p, 'w').write(s)
    print("tegra20 vi restartsys loop: applied")

# 2. host1x: cancel the fence of a failed or interrupted wait
patch('drivers/gpu/host1x/syncpt.c', [(
"""	wait_err = dma_fence_wait_timeout(fence, true, timeout);
	if (wait_err == 0)
		host1x_fence_cancel(fence);
""",
"""	wait_err = dma_fence_wait_timeout(fence, true, timeout);
	/* also when interrupted: else the fence stays queued until the threshold is reached */
	if (wait_err <= 0)
		host1x_fence_cancel(fence);
""")], "host1x syncpt wait cancel on interrupt")
