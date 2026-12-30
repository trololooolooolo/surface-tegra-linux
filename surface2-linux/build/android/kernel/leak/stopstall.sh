#!/bin/bash
# stopstall.sh NODE W H FOURCC: raw VI capture on NODE (while another sensor streams), stopped after 5 s;
# prints how long the stop took, the VI kthread CPU time and the kmalloc-128 / SUnreclaim change (sidecar, root)
d=$1; w=$2; h=$3; f=$4
rd() { echo "$(sed -n 's/^SUnreclaim: *\([0-9]*\).*/\1/p' /proc/meminfo) $(awk '$1=="kmalloc-128"{print $2; exit}' /proc/slabinfo)"; }
set -- $(rd); s0=$1 k0=$2
v4l2-ctl -d $d --set-fmt-video=width=$w,height=$h,pixelformat=$f >/dev/null 2>&1
v4l2-ctl -d $d --stream-mmap=3 --stream-count=100000 --stream-to=/dev/null > /tmp/stopstall.out 2>&1 & p=$!
sleep 5
t0=$(date +%s%N); kill -INT $p; i=0
while kill -0 $p 2>/dev/null && [ $i -lt 100 ]; do sleep 0.1; i=$((i + 1)); done
t1=$(date +%s%N)
kill -0 $p 2>/dev/null && echo "capture process still alive after 10 s (stuck in STREAMOFF?)"
echo "stop took $(( (t1 - t0) / 1000000 )) ms; output: $(tr '\r\n' '  ' < /tmp/stopstall.out | tail -c 200)"
sleep 3
for t in $(pgrep -f vi-out); do echo "kthread $t $(cat /proc/$t/comm) state $(awk '{print $3, "utime+stime", $14+$15}' /proc/$t/stat)"; done
set -- $(rd); echo "SUnreclaim $s0 -> $1 kB, kmalloc-128 $k0 -> $2"
