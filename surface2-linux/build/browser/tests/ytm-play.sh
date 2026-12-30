#!/bin/sh
# ytm-play.sh: on a test instance left open by "KEEP=1 ytm-touch.sh": start the song with a real
# click, then swipe the queue list 12 times and report how far the song got meanwhile.
export DISPLAY=:0 XAUTHORITY=$HOME/.Xauthority
D=$(dirname "$0"); P=$(cat /tmp/tb.pid)
ev() { sh "$D/s2eval.sh" $P "$1"; }
W=""; for w in $(pgrep -x WebKitWebProces); do [ "$(awk '{print $4}' /proc/$w/stat)" = "$P" ] && W=$w; done
tk() { awk '{print $14+$15}' /proc/$W/task/$W/stat; }
pos() { ev 'var v = document.querySelector("video"); v ? v.currentTime.toFixed(2) + (v.paused ? " PAUSED" : "") : "none"'; }
case "$(pos)" in *PAUSED*)
	B=$(ev 'var r = document.querySelector("#play-pause-button").getBoundingClientRect(), z = outerWidth / innerWidth; Math.round((r.left + r.width / 2) * z) + " " + Math.round(1060 - (innerHeight - (r.top + r.height / 2)) * z)')
	xdotool mousemove $B click 1; sleep 12; xdotool mousemove 1659 1079;;
esac
ev 'window.__vl = []; var v = document.querySelector("video"); if (!window.__vh) { window.__vh = 1; ["waiting", "stalled", "pause", "playing", "emptied", "ended"].forEach(function (n) { v.addEventListener(n, function () { window.__vl.push(n + "@" + v.currentTime.toFixed(1)); }, true); }); } 1' > /dev/null
XY=$(ev 'var r = document.querySelector("ytmusic-tab-renderer#tab-renderer").getBoundingClientRect(), z = outerWidth / innerWidth; Math.round((r.left + r.width / 2) * z) + " " + Math.round(1060 - (innerHeight - (r.top + r.height * 0.85)) * z) + " " + Math.round(r.height * 0.6 * z)')
set -- $XY; X=$1; Y=$2; DY=$3
p0=$(pos); t0=$(date +%s%N); m0=$(tk)
n=0; while [ $n -lt ${ROUNDS:-2} ]; do
	sudo python3 "$D/touchswipe.py" $X $Y -$DY 6 300 > /dev/null; sudo python3 "$D/touchswipe.py" $X $((Y - DY)) $DY 6 300 > /dev/null; n=$((n + 1))
done
m1=$(tk); t1=$(date +%s%N)
d=0; p=$m1; while [ $d -lt 80 ]; do sleep 0.25; q=$(tk); [ $((q - p)) -lt 12 ] && break; p=$q; d=$((d + 1)); done
p1=$(pos); t2=$(date +%s%N)
python3 -c "
p0='$p0'.split()[0]; p1='$p1'.split()[0]
wall=($t2-$t0)/1e9; adv=float(p1)-float(p0)
print('song %s -> %s: advanced %.1f s in %.1f s (lost %.1f s); main thread %d of %d ms while swiping, behind by %d ms after' % ('$p0', '$p1', adv, wall, max(0, wall-adv), ($m1-$m0)*10, ($t1-$t0)/1e6, $d*250))"
echo "player events: $(ev 'window.__vl.join(" ")')"
