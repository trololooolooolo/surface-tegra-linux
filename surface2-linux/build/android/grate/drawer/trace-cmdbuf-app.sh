#!/bin/bash
# trace-cmdbuf-app.sh <out> <action>: command buffers of all host1x jobs (debugfs trace_cmdbuf) while
# the action runs in Android (e.g. "sleep 2.5" on a screen that redraws by itself). Run in the sidecar as root.
T=/sys/kernel/debug/tracing; D=/sys/kernel/debug/tegra-host1x; A=/android/sidecar/bin/a
OUT=$1
echo 0 > $T/tracing_on; echo > $T/trace; echo 32768 > $T/buffer_size_kb; echo mono > $T/trace_clock; echo > $T/set_event
for e in host1x_channel_submit host1x_channel_submitted host1x_cdma_push_gather; do echo 1 > $T/events/host1x/$e/enable; done
echo 1 > $D/trace_cmdbuf
echo 1 > $T/tracing_on
$A "$2" </dev/null
echo 0 > $T/tracing_on
echo 0 > $D/trace_cmdbuf
echo > $T/set_event
cat $T/trace > $OUT; echo > $T/trace; echo 1408 > $T/buffer_size_kb
echo "gathers $(grep -c push_gather $OUT) lost $(grep -ci lost $OUT)"
