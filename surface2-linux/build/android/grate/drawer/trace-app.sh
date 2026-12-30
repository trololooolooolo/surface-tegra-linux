#!/bin/bash
# trace-app.sh <out> <package> <action (shell cmd run in Android, may be "sleep 3")>: host1x jobs,
export LC_ALL=C
# ioctls (all processes), scheduling of the app's threads, gfxinfo framestats and per-thread CPU of the app
# during the action. Run in the sidecar as root.
T=/sys/kernel/debug/tracing; A=/android/sidecar/bin/a
OUT=$1; PKG=$2; ACT=$3
P=$($A "pidof $PKG" </dev/null | tr -d '\r')
echo 0 > $T/tracing_on; echo > $T/trace; echo 16384 > $T/buffer_size_kb; echo mono > $T/trace_clock; echo > $T/set_event
for e in host1x_channel_submit host1x_channel_submitted; do echo 1 > $T/events/host1x/$e/enable; done
echo 'id == 54' > $T/events/raw_syscalls/sys_enter/filter; echo 'id == 54' > $T/events/raw_syscalls/sys_exit/filter
echo 1 > $T/events/raw_syscalls/sys_enter/enable; echo 1 > $T/events/raw_syscalls/sys_exit/enable
echo "prev_pid >= $P && prev_pid < $((P+2000)) || next_pid >= $P && next_pid < $((P+2000))" > $T/events/sched/sched_switch/filter
echo 1 > $T/events/sched/sched_switch/enable
$A "dumpsys gfxinfo $PKG reset >/dev/null" </dev/null
for t in /proc/$P/task/*; do [ -r $t/stat ] && echo "$(basename $t) $(cut -d' ' -f14,15 $t/stat) $(cat $t/comm)"; done > $OUT.cpu0
echo 1 > $T/tracing_on
S=$(date +%s.%N)
$A "$ACT" </dev/null
E=$(date +%s.%N)
echo 0 > $T/tracing_on
for t in /proc/$P/task/*; do [ -r $t/stat ] && echo "$(basename $t) $(cut -d' ' -f14,15 $t/stat) $(cat $t/comm)"; done > $OUT.cpu1
echo > $T/set_event
echo 0 > $T/events/raw_syscalls/sys_enter/filter; echo 0 > $T/events/raw_syscalls/sys_exit/filter; echo 0 > $T/events/sched/sched_switch/filter
$A "dumpsys gfxinfo $PKG framestats" </dev/null > $OUT.framestats
cat $T/trace > $OUT; echo > $T/trace; echo 1408 > $T/buffer_size_kb
echo "pid $P, $(awk "BEGIN{print $E - $S}") s, $(wc -l < $OUT) trace lines"
# per-thread CPU (jiffies 100 Hz) during the action, top 12
join <(sort $OUT.cpu0) <(sort $OUT.cpu1) | awk -v d=$(awk "BEGIN{print $E - $S}") '{u=$4+$5-$2-$3; if (u>0) printf "%5.1f%% %s\n", u/d, $6" "$7" "$8}' | sort -rn | head -12
