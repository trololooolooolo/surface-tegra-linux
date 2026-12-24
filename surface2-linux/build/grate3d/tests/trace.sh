#!/bin/sh
# trace.sh <out> <command...> : record the host1x command streams a program submits (run as root)
T=/sys/kernel/tracing; out=$1; shift
echo 1 > /sys/kernel/debug/tegra-host1x/trace_cmdbuf
echo 0 > $T/tracing_on; echo > $T/trace; echo 20000 > $T/buffer_size_kb 2>/dev/null
echo 1 > $T/events/host1x/host1x_cdma_push_gather/enable
echo 1 > $T/events/host1x/host1x_channel_submit/enable
echo 1 > $T/tracing_on
"$@"; rc=$?
echo 0 > $T/tracing_on
grep -E "host1x_cdma_push_gather|host1x_channel_submit:" $T/trace > "$out"
echo 0 > $T/events/host1x/enable; echo 0 > /sys/kernel/debug/tegra-host1x/trace_cmdbuf
exit $rc
