#!/bin/sh
# ytm-matrix.sh: on a test instance left open by "KEEP=1 ytm-touch.sh", run the 12-swipe test for
# combinations of touch pacing and page-side changes.  Prints one line per combination.
export DISPLAY=:0 XAUTHORITY=$HOME/.Xauthority
D=$(dirname "$0"); P=$(cat /tmp/tb.pid)
ev() { sh "$D/s2eval.sh" $P "$1"; }
W=""; for w in $(pgrep -x WebKitWebProces); do [ "$(awk '{print $4}' /proc/$w/stat)" = "$P" ] && W=$w; done
tk() { awk '{print $14+$15}' /proc/$W/task/$W/stat; }
ev 'if (!window.__sup) { window.__sup = {}; ["touchstart","touchmove","touchend","wheel","mousewheel","pointermove","pointerdown","pointerup","pointerover","pointerout","pointerenter","pointerleave","mousemove","mouseover","mouseout","mouseenter","mouseleave"].forEach(function (n) { window.addEventListener(n, function (e) { if (window.__sup[n]) e.stopImmediatePropagation(); }, true); }); } 1' > /dev/null
XY=$(ev 'var r = document.querySelector("ytmusic-tab-renderer#tab-renderer").getBoundingClientRect(), z = outerWidth / innerWidth; Math.round((r.left + r.width / 2) * z) + " " + Math.round(1060 - (innerHeight - (r.top + r.height * 0.85)) * z) + " " + Math.round(r.height * 0.6 * z)')
set -- $XY; X=$1; Y=$2; DY=$3
run() {   # label gap css suppressed-events
	echo "$2" > /tmp/s2-pacer.in; kill -USR2 $P; sleep 0.3
	ev "var st = document.getElementById('s2t') || document.head.appendChild(Object.assign(document.createElement('style'), { id: 's2t' })); st.textContent = '$3'; window.__sup = $4; document.querySelector('ytmusic-tab-renderer#tab-renderer').scrollTop = 0; 1" > /dev/null
	sleep 2; kill -USR2 $P; sleep 0.2
	(sh "$D/framecount.sh" $((X - 150)) $((Y - DY - 60)) 300 300 7 > /tmp/tb.frames) & sleep 0.6
	m0=$(tk); t0=$(date +%s%N)
	sudo python3 "$D/touchswipe.py" $X $Y -$DY 6 300 > /dev/null; sudo python3 "$D/touchswipe.py" $X $((Y - DY)) $DY 6 300 > /dev/null
	t1=$(date +%s%N); m1=$(tk)
	d=0; p=$m1; while [ $d -lt 80 ]; do sleep 0.25; q=$(tk); [ $((q - p)) -lt 8 ] && break; p=$q; d=$((d + 1)); done
	wait; kill -USR2 $P; sleep 0.3
	v=$(ev 'var v = document.querySelector("video"); v && !v.paused ? " t=" + v.currentTime.toFixed(1) : ""')
	echo "$1: main thread $(( (m1 - m0) * 10 )) of $(( (t1 - t0) / 1000000 )) ms, behind by $((d * 250)) ms after; $(cat /tmp/tb.frames | cut -d= -f2 | cut -d" " -f2) pictures/s; $(cat /tmp/s2-pacer.out)$v"
}
SC='ytmusic-tab-renderer#tab-renderer{will-change:scroll-position,transform !important}'
OV='ytmusic-player-queue-item:not([selected]):not(:hover) ytmusic-item-thumbnail-overlay-renderer{display:none !important}'
PM='pointermove:1,pointerover:1,pointerout:1,pointerenter:1,pointerleave:1,mouseover:1,mouseout:1,mouseenter:1,mouseleave:1,mousemove:1'
for gap in 0 auto 40; do
	run "gap=$gap, page untouched" $gap "" "{}"
	run "gap=$gap, pointer moves hidden" $gap "" "{$PM}"
	run "gap=$gap, pointer moves hidden + scroller composited + overlays off" $gap "$SC $OV" "{$PM}"
	run "gap=$gap, + touchmove/wheel hidden" $gap "$SC $OV" "{$PM,touchmove:1,wheel:1,mousewheel:1}"
done
echo auto > /tmp/s2-pacer.in; kill -USR2 $P
ev "document.getElementById('s2t').textContent = ''; window.__sup = {}; 1" > /dev/null
