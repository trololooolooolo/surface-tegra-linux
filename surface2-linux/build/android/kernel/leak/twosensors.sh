#!/bin/bash
# twosensors.sh LOOPNODE SECONDS: read the other sensor's loopback node while the camera app streams the
# first one, i.e. both CSI channels at once (the second gets no frames / DQBUF errors), then stop reading
# so s2cam stops that stream: STREAMOFF -> kthread_stop while the VI kthread waits for a frame (sidecar, root)
n=${1:-/dev/video11}; T=${2:-8}
rd() { echo "$(sed -n 's/^SUnreclaim: *\([0-9]*\).*/\1/p' /proc/meminfo) $(awk '$1=="kmalloc-128"{print $2; exit}' /proc/slabinfo)"; }
set -- $(rd); s0=$1 k0=$2
timeout $T v4l2-ctl -d $n --stream-mmap=3 --stream-count=1000 --stream-to=/dev/null > /tmp/twosensors.out 2>&1
echo "reader rc=$? $(tr '\r\n' '  ' < /tmp/twosensors.out | tail -c 150)"
for i in 1 2 3 4 5 6; do
	sleep 5; set -- $(rd)
	echo "+$((i * 5)) s: SUnreclaim $s0 -> $1 kB, kmalloc-128 $k0 -> $2; vi kthreads: $(for t in $(pgrep vi-out); do awk '{printf "%s:%s:%d ", $1, $3, $14+$15}' /proc/$t/stat; done)"
done
ps -eo pid,stat,wchan:30,comm | awk '$2 ~ /D/'
