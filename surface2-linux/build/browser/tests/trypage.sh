#!/bin/sh
# usage: trypage.sh label url [browser args] ; env vars pass through. Reports whether the page process survived 70 s.
export DISPLAY=:0
for p in $(pgrep -x python3); do grep -qa surface2-browser /proc/$p/cmdline && kill $p; done
sleep 3
L=$1; U=$2; shift 2
(setsid surface2-browser "$@" "$U" > /tmp/try.log 2>&1 &)
sleep ${WAIT:-70}
scrot -o /tmp/try-$L.png
echo "$L: webprocs=$(pgrep -x WebKitWebProces | wc -l) crashes=$(xdotool search --name "Przeglądarka" >/dev/null 2>&1; grep -a -c CRASH /tmp/try.log) rss=$(for p in $(pgrep -x WebKitWebProces); do grep VmRSS /proc/$p/status | awk "{print \$2}"; done | tr "\n" " ")"
