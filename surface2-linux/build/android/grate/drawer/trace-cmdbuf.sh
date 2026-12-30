#!/bin/bash
# trace-cmdbuf.sh: command buffers of all host1x jobs (debugfs trace_cmdbuf) during the opening
# swipe of the app drawer. Run in the sidecar as root. Output: $1
T=/sys/kernel/debug/tracing; D=/sys/kernel/debug/tegra-host1x
A=/android/sidecar/bin/a
OUT=${1:-/tmp/cmdbuf.trace}
set -- $($A "wm size" </dev/null | tail -1 | sed 's/.*: //; s/x/ /'); W=$1; H=$2; X=$((W/2)); Y1=$((H*900/1080)); Y2=$((H*250/1080))
$A "input keyevent HOME" </dev/null; sleep 2
echo 0 > $T/tracing_on; echo > $T/trace; echo 16384 > $T/buffer_size_kb; echo mono > $T/trace_clock; echo > $T/set_event
for e in host1x_channel_submit host1x_channel_submitted host1x_cdma_push_gather; do echo 1 > $T/events/host1x/$e/enable; done
echo 1 > $D/trace_cmdbuf
echo 1 > $T/tracing_on
$A "input swipe $X $Y1 $X $Y2 500; sleep 1" </dev/null
echo 0 > $T/tracing_on
echo 0 > $D/trace_cmdbuf
echo > $T/set_event
cat $T/trace > $OUT; echo > $T/trace; echo 1408 > $T/buffer_size_kb
$A "input keyevent HOME" </dev/null
grep -c push_gather $OUT; grep -c "LOST\|lost" $OUT
