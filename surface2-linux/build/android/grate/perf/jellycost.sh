#!/bin/bash
# jellycost.sh [rounds]: Jelly on a Wikipedia article, 3+3 swipes; frames (gfxinfo), jank, and run time
# per frame of the app's RenderThread and main thread (schedstat). Run in the sidecar as root.
A=/android/sidecar/bin/a; export LC_ALL=C; PK=org.lineageos.jelly
ns(){ read -r a b < /proc/$1/task/$2/schedstat; echo $a; }
for r in $(seq 1 ${1:-1}); do
  $A "am force-stop $PK; am start -a android.intent.action.VIEW -d https://en.wikipedia.org/wiki/Poland -p $PK >/dev/null" </dev/null; sleep 20
  P=$($A "pidof $PK" </dev/null | tr -d '\r')
  RT=$(for t in /proc/$P/task/*; do [ "$(cat $t/comm)" = RenderThread ] && basename $t; done | head -1)
  $A "dumpsys gfxinfo $PK reset >/dev/null" </dev/null
  r0=$(ns $P $RT); m0=$(ns $P $P)
  $A "for i in 1 2 3; do input swipe 960 850 960 300 500; sleep 0.7; done; for i in 1 2 3; do input swipe 960 300 960 850 500; sleep 0.7; done" </dev/null
  r1=$(ns $P $RT); m1=$(ns $P $P)
  G=$($A "dumpsys gfxinfo $PK" </dev/null)
  g(){ echo "$G" | grep -m1 "$1" | sed 's/.*: *//'; }
  awk -v f="$(g 'Total frames rendered')" -v j="$(g 'Janky frames:')" -v p50="$(g '50th percentile')" -v p90="$(g '90th percentile')" -v rt=$((r1-r0)) -v m=$((m1-m0)) 'BEGIN{printf "jelly %d frames, janky %s, p50 %s p90 %s | RT %.2f ms/frame, main %.2f ms/frame\n", f, j, p50, p90, rt/1e6/f, m/1e6/f}'
done
$A "input keyevent HOME" </dev/null
