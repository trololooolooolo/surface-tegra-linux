#!/bin/bash
# prof-settings.sh <out>: sample Settings' RenderThread and main thread (psample, 2 kHz task-clock) while
# a-bench scrolls it. Run in the sidecar as root; needs /tmp/psample.
A=/android/sidecar/bin/a
$A "am start -W -a android.settings.SETTINGS >/dev/null 2>&1" </dev/null; sleep 3
P=$($A "pidof com.android.settings" </dev/null | tr -d '\r')
RT=$(for t in /proc/$P/task/*; do [ "$(cat $t/comm)" = RenderThread ] && basename $t; done | head -1)
( sleep 2; /tmp/psample 8 2000 $P $RT $P > $1 ) &
/android/sidecar/bin/a-bench </dev/null 2>&1 | grep fps
wait
echo "pid $P rt $RT"
# RenderThread CPU (ticks) over the whole a-bench run
