#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0
# Edits a Linux source tree; the inserted code is GPL-2.0.
"""Alarm clocks (CLOCK_{REALTIME,BOOTTIME}_ALARM): also accept CAP_BLOCK_SUSPEND (Android kernel only).

Android's Bluetooth stack (GD, libbluetooth_jni.so) creates every timer with
timerfd_create(CLOCK_BOOTTIME_ALARM) and aborts if that fails ("assertion 'fd_ != -1' failed" in
bluetooth::os::RepeatingAlarm / Alarm). AOSP's zygote grants CAP_WAKE_ALARM to the bluetooth uid;
Waydroid's zygote does not (an LXC container has no alarm clocks): com.android.bluetooth runs with
CapEff 0x1000803400 = NET_BIND_SERVICE NET_ADMIN NET_RAW SYS_NICE BLOCK_SUSPEND, so it dies on every
enable. The system image is not overlaid, so instead the kernel lets CAP_BLOCK_SUSPEND (the wakelock
group's capability, which every app that may keep the device awake already gets) stand in for
CAP_WAKE_ALARM. Same intent (keep/bring the system out of suspend); this tablet never suspends anyway.
Only compiled with an Android binder (CONFIG_ANDROID_BINDER_IPC or _RUST; 7.4 has only the Rust one), so the
Ubuntu accel kernel is unchanged.
Idempotent. Usage: <script> <kernel tree>"""
import sys
K = sys.argv[1]
H = K + "/include/linux/alarmtimer.h"
h = open(H).read()
helper = """
/* s2: wake-alarm-or-block-suspend (build/android/kernel/patches/alarm_cap_block_suspend.py) */
#include <linux/capability.h>
static inline bool s2_wake_alarm_capable(void)
{
#if defined(CONFIG_ANDROID_BINDER_IPC) || defined(CONFIG_ANDROID_BINDER_IPC_RUST)
	return capable(CAP_WAKE_ALARM) || capable(CAP_BLOCK_SUSPEND);
#else
	return capable(CAP_WAKE_ALARM);
#endif
}
"""
OLD = "#ifdef CONFIG_ANDROID_BINDER_IPC\n\treturn capable(CAP_WAKE_ALARM) || capable(CAP_BLOCK_SUSPEND);"
NEW = "#if defined(CONFIG_ANDROID_BINDER_IPC) || defined(CONFIG_ANDROID_BINDER_IPC_RUST)\n\treturn capable(CAP_WAKE_ALARM) || capable(CAP_BLOCK_SUSPEND);"
if "wake-alarm-or-block-suspend" in h:
    if OLD in h:   # first version only checked the C binder, which 7.4 no longer has
        open(H, "w").write(h.replace(OLD, NEW)); print("alarm cap: guard updated (Rust binder)")
    else:
        print("alarm cap: already applied")
    sys.exit(0)
tail = "\n#endif\n"
assert h.endswith(tail), "alarmtimer.h tail"
h = h[: -len(tail)] + "\n" + helper + tail
for p, n in ((K + "/fs/timerfd.c", 2), (K + "/kernel/time/alarmtimer.c", 2)):
    s = open(p).read()
    assert s.count("!capable(CAP_WAKE_ALARM)") == n, p
    open(p, "w").write(s.replace("!capable(CAP_WAKE_ALARM)", "!s2_wake_alarm_capable()"))
open(H, "w").write(h)
print("alarm cap: CAP_BLOCK_SUSPEND accepted for alarm clocks (Android kernel)")
