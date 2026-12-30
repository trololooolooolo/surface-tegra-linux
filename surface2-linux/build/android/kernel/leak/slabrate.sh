#!/bin/bash
# slabrate.sh SECONDS [LABEL]: SUnreclaim and kmalloc-128 objects at start/end -> growth per minute (sidecar, root)
T=${1:-60}; L=${2:-run}
rd() { echo "$(sed -n 's/^SUnreclaim: *\([0-9]*\).*/\1/p' /proc/meminfo) $(awk '$1=="kmalloc-128"{print $2; exit}' /proc/slabinfo)"; }
set -- $(rd); s0=$1 k0=$2; t0=$(date +%s)
sleep $T
set -- $(rd); s1=$1 k1=$2; t1=$(date +%s); dt=$((t1 - t0))
awk -v l="$L" -v s0=$s0 -v s1=$s1 -v k0=$k0 -v k1=$k1 -v dt=$dt 'BEGIN { printf "%s: %d s, SUnreclaim %d -> %d kB (%+.0f kB/min), kmalloc-128 %d -> %d (%+.0f obj/min)\n", l, dt, s0, s1, (s1-s0)*60/dt, k0, k1, (k1-k0)*60/dt }'
