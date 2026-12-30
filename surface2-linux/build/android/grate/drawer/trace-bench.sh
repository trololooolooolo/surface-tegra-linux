#!/bin/bash
# trace-bench.sh <dir>: host1x jobs + ioctls + scheduling of eglt -B with the libraries in /data/local/tmp/grate/<dir>; writes /tmp/bench-<dir>.trace. Run in the sidecar as root.
T=/sys/kernel/debug/tracing
echo 0 > $T/tracing_on; echo > $T/trace; echo 8192 > $T/buffer_size_kb; echo mono > $T/trace_clock; echo > $T/set_event
for e in host1x_channel_submit; do echo 1 > $T/events/host1x/$e/enable; done
echo 'id == 54' > $T/events/raw_syscalls/sys_enter/filter; echo 'id == 54' > $T/events/raw_syscalls/sys_exit/filter
echo 1 > $T/events/raw_syscalls/sys_enter/enable; echo 1 > $T/events/raw_syscalls/sys_exit/enable
echo 'prev_comm == "eglt" || next_comm == "eglt"' > $T/events/sched/sched_switch/filter; echo 1 > $T/events/sched/sched_switch/enable
echo 1 > $T/tracing_on
sudo /android/sidecar/bin/a "cd /data/local/tmp/grate/$1 && LD_LIBRARY_PATH=\$PWD LIBGL_DRIVERS_PATH=\$PWD ./eglt -q -B -n 30 -e \$PWD/libEGL_grate.so -g \$PWD/libGLESv2_grate.so 2>&1 | grep -E 'drawer'" </dev/null
echo 0 > $T/tracing_on; echo > $T/set_event
echo 0 > $T/events/raw_syscalls/sys_enter/filter; echo 0 > $T/events/raw_syscalls/sys_exit/filter; echo 0 > $T/events/sched/sched_switch/filter
grep -E "eglt-" $T/trace > /tmp/bench-$1.trace; echo > $T/trace; echo 1408 > $T/buffer_size_kb
wc -l /tmp/bench-$1.trace
