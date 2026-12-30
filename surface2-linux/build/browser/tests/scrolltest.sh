#!/bin/sh
# scrolltest.sh BROWSER_PID wheel|touch X Y: scroll the element under screen point X,Y down and back
# and report the CPU time the page's main and compositor threads used, and how far the media played.
# Needs a browser started with SURFACE2_BROWSER_DEBUG=1 (s2eval.sh), run on the tablet.
export DISPLAY=:0 XAUTHORITY=$HOME/.Xauthority
D=$(dirname "$0"); P=$1; MODE=$2; X=$3; Y=$4
W=$(pgrep -x WebKitWebProces | head -1)
ticks() { awk '{print $14+$15}' /proc/$W/task/$1/stat; }
C=$(for t in /proc/$W/task/*; do grep -qs "ThreadedCompos" $t/comm && basename $t; done | head -1)
pos() { sh "$D/s2eval.sh" $P 'var v=document.querySelector("video"); v ? v.currentTime.toFixed(2) : "0"'; }
m0=$(ticks $W); c0=$(ticks ${C:-$W}); p0=$(pos); t0=$(date +%s%N)
if [ "$MODE" = touch ]; then
	sudo python3 "$D/touchswipe.py" $X $Y -350 6 250 > /dev/null; sudo python3 "$D/touchswipe.py" $X $((Y - 350)) 350 6 250 > /dev/null
else
	xdotool mousemove $X $Y; for i in $(seq 30); do xdotool click 5; sleep 0.1; done; for i in $(seq 30); do xdotool click 4; sleep 0.1; done
fi
sleep 4
p1=$(pos); t1=$(date +%s%N); m1=$(ticks $W); c1=$(ticks ${C:-$W})
python3 -c "
import sys
wall=($t1-$t0)/1e9; print('%s: wall %.1f s, main thread %.1f s CPU, compositor %.1f s CPU, media advanced %.1f s (lost %.1f s)' % ('$MODE', wall, ($m1-$m0)/100, ($c1-$c0)/100, $p1-$p0, max(0, wall-($p1-$p0))))"
