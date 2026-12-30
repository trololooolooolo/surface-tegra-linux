#!/bin/bash
# trace-drawer.sh: host1x job submissions/completions + GPU ioctls of all processes during
# one open/close of the launcher's app drawer. Run in the sidecar as root. Output: $1 (raw trace)
T=/sys/kernel/debug/tracing
A=/android/sidecar/bin/a
OUT=${1:-/tmp/drawer.trace}
set -- $($A "wm size" </dev/null | tail -1 | sed 's/.*: //; s/x/ /'); W=$1; H=$2; X=$((W/2)); Y1=$((H*900/1080)); Y2=$((H*250/1080))
$A "input keyevent HOME" </dev/null; sleep 2
echo 0 > $T/tracing_on
echo > $T/trace
echo 8192 > $T/buffer_size_kb
echo mono > $T/trace_clock
echo > $T/set_event
for e in host1x_channel_submit host1x_channel_submitted host1x_channel_submit_complete; do echo 1 > $T/events/host1x/$e/enable; done
# ioctl = 54 on ARM EABI
echo 'id == 54' > $T/events/raw_syscalls/sys_enter/filter
echo 'id == 54' > $T/events/raw_syscalls/sys_exit/filter
echo 1 > $T/events/raw_syscalls/sys_enter/enable
echo 1 > $T/events/raw_syscalls/sys_exit/enable
$A "dumpsys gfxinfo com.android.launcher3 reset >/dev/null" </dev/null
LP=$($A "pidof com.android.launcher3" </dev/null | tr -d "\r")
echo "common_pid == $LP || prev_pid == $LP || next_pid == $LP || prev_comm == \"RenderThread\" || next_comm == \"RenderThread\"" > $T/events/sched/sched_switch/filter
echo 1 > $T/events/sched/sched_switch/enable
echo 1 > $T/tracing_on
$A "input swipe $X $Y1 $X $Y2 500; sleep 1; input swipe $X $Y2 $X $Y1 500; sleep 1" </dev/null
echo 0 > $T/tracing_on
echo > $T/set_event
echo 0 > $T/events/sched/sched_switch/filter
$A "dumpsys gfxinfo com.android.launcher3 framestats" </dev/null > $OUT.framestats
echo 0 > $T/events/raw_syscalls/sys_enter/filter
echo 0 > $T/events/raw_syscalls/sys_exit/filter
cat $T/trace > $OUT
echo > $T/trace
echo 1408 > $T/buffer_size_kb
$A "input keyevent HOME" </dev/null
wc -l $OUT
