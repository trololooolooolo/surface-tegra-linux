#!/bin/sh
# ytembed-bench.sh BROWSER VIDEO_ID: open a YouTube video in surface2-browser (embedded mpv) and
# report when the film starts and how many frames are dropped: the first 30 s of film in the
# page, the next 30 s in the page, then 30 s full screen.  Run on the tablet; needs mpvq.py.
export DISPLAY=:0 XAUTHORITY=$HOME/.Xauthority
D=$(dirname "$0"); B=${1:-surface2-browser}; V=${2:-dQw4w9WgXcQ}
q() { python3 "$D/mpvq.py" "$@" 2>/dev/null; }
n() { q frame-drop-count | cut -d= -f2 | grep -x '[0-9]*' || echo 0; }
(setsid $B "https://www.youtube.com/watch?v=$V" > /tmp/ytembed-bench.log 2>&1 &)
t0=$(date +%s)
for i in $(seq 180); do
	sleep 0.5; p=$(q time-pos | cut -d= -f2)
	case "$p" in None|''|0.0*) ;; *) break;; esac
done
echo "film started $(( $(date +%s) - t0 )) s after opening"
sleep 30; a=$(n)
echo "first 30 s of film, in the page: dropped=$a ($(q container-fps width height avsync))"
sleep 30; b=$(n)
echo "next 30 s in the page: dropped=$((b - a)) avsync $(q avsync | cut -d= -f2)"
q --cmd set_property fullscreen true > /dev/null; sleep 5; b=$(n)
top -b -n 2 -d 10 | awk '/^top/{n++} n==2 && /mpv|WebKitWeb|python3|Xorg/{printf "%s %s%% ", $NF, $9}' > /tmp/ytembed-bench.cpu
sleep 20; c=$(n)
echo "30 s full screen: dropped=$((c - b)) $(q fullscreen avsync estimated-vf-fps) browser $(xdotool search --name Przeglądarka getwindowgeometry | grep Geometry | tr -s " ") | $(cat /tmp/ytembed-bench.cpu)"
q --cmd set_property fullscreen false > /dev/null; sleep 3
for p in $(pgrep -x python3); do grep -qa surface2-browser /proc/$p/cmdline && kill $p; done
sleep 4; echo "players left: $(pgrep -x mpv | wc -l)"
