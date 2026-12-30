#!/bin/sh
# touchbench.sh BROWSER URL [ENV=VALUE ...]: start a separate test instance (private profile) on URL,
# swipe the middle of the page 12 times with injected touches and report visible picture updates,
# the page's main-thread CPU, how long it stays busy after the last finger lifts, and what the
# touch pacer did.  WAIT=seconds to let the page load (default 40).  Run on the tablet.
export DISPLAY=:0 XAUTHORITY=$HOME/.Xauthority
D=$(dirname "$0"); B=$1; URL=$2; shift 2
rm -rf /tmp/tb; mkdir -p /tmp/tb/data /tmp/tb/cache
(env XDG_DATA_HOME=/tmp/tb/data XDG_CACHE_HOME=/tmp/tb/cache SURFACE2_BROWSER_APPID=pl.surface2.BrowserTest SURFACE2_BROWSER_DEBUG=1 "$@" \
	setsid python3 "$B" "$URL" > /tmp/tb.log 2>&1 &)
sleep ${WAIT:-40}
P=""; for p in $(pgrep -x python3); do grep -qa "$B" /proc/$p/cmdline && grep -qa BrowserTest /proc/$p/environ 2>/dev/null && P=$p; done
[ -n "$P" ] || { echo "test browser did not start"; exit 1; }
W=""; for w in $(pgrep -x WebKitWebProces); do [ "$(awk '{print $4}' /proc/$w/stat)" = "$P" ] && W=$w; done
tk() { awk '{print $14+$15}' /proc/$W/task/$W/stat; }
kill -USR2 $P; sleep 0.3
(sh "$D/framecount.sh" 810 400 300 300 7 > /tmp/tb.frames) & sleep 0.6
m0=$(tk); t0=$(date +%s%N)
sudo python3 "$D/touchswipe.py" 960 800 -400 6 300 > /dev/null; sudo python3 "$D/touchswipe.py" 960 400 400 6 300 > /dev/null
t1=$(date +%s%N); m1=$(tk)
d=0; p=$m1; while [ $d -lt 80 ]; do sleep 0.25; q=$(tk); [ $((q - p)) -lt 8 ] && break; p=$q; d=$((d + 1)); done
wait; kill -USR2 $P; sleep 0.3
echo "$(cat /tmp/tb.frames); main thread $(( (m1 - m0) * 10 )) of $(( (t1 - t0) / 1000000 )) ms, busy for $((d * 250)) ms after; pacer: $(cat /tmp/s2-pacer.out)"
kill $P; sleep 2; rm -rf /tmp/tb
