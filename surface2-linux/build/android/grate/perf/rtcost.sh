#!/bin/bash
# rtcost.sh [rounds]: CPU time per drawn frame of Settings' RenderThread and main thread during a-bench
# (fresh Settings process each round; schedstat run time). Run in the sidecar as root.
A=/android/sidecar/bin/a; export LC_ALL=C
# schedstat: run time in ns (exact, unlike the 10 ms stat ticks)
ticks(){ read -r a b < /proc/$1/task/$2/schedstat; echo $a; }
for r in $(seq 1 ${1:-2}); do
  $A "am force-stop com.android.settings; am start -W -a android.settings.SETTINGS >/dev/null 2>&1" </dev/null; sleep 3
  P=$($A "pidof com.android.settings" </dev/null | tr -d '\r')
  RT=$(for t in /proc/$P/task/*; do [ "$(cat $t/comm)" = RenderThread ] && basename $t; done | head -1)
  r0=$(ticks $P $RT); m0=$(ticks $P $P)
  out=$(/android/sidecar/bin/a-bench </dev/null 2>&1 | head -1)
  r1=$(ticks $P $RT); m1=$(ticks $P $P); f=${out%% frames*}
  # a-bench's own `am start` + 4 s sleep are inside the window; settled Settings draws nothing then
  awk -v f=$f -v rt=$((r1-r0)) -v m=$((m1-m0)) -v o="$out" 'BEGIN{printf "%s | RT %.2f ms/frame, main %.2f ms/frame\n", o, rt/1e6/f, m/1e6/f}'
done
$A "input keyevent HOME" </dev/null
