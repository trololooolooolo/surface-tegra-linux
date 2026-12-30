#!/bin/sh
# ytm-touch.sh BROWSER [ENV=VALUE ...]: start a separate test instance of the browser (private
# profile) on a YouTube Music song, swipe the queue list 12 times with injected touches and report
# main-thread / scrolling-thread / compositor CPU and how many scroll updates the page showed.
# Run on the tablet from a directory holding s2eval.sh and touchswipe.py.  KEEP=1 leaves it open.
export DISPLAY=:0 XAUTHORITY=$HOME/.Xauthority
D=$(dirname "$0"); B=$1; shift
rm -rf /tmp/tb; mkdir -p /tmp/tb/data /tmp/tb/cache
(env XDG_DATA_HOME=/tmp/tb/data XDG_CACHE_HOME=/tmp/tb/cache SURFACE2_BROWSER_APPID=pl.surface2.BrowserTest SURFACE2_BROWSER_DEBUG=1 "$@" \
	setsid python3 "$B" "${URL:-https://music.youtube.com/watch?v=fRyhqobl0sk}" > /tmp/tb.log 2>&1 &)
sleep 25
P=""; for p in $(pgrep -x python3); do grep -qa "$B" /proc/$p/cmdline && grep -qa BrowserTest /proc/$p/environ 2>/dev/null && P=$p; done
[ -n "$P" ] || { echo "test browser did not start"; exit 1; }
ev() { sh "$D/s2eval.sh" $P "$1"; }
for i in $(seq 40); do
	r=$(ev 'if (location.host.indexOf("consent") === 0) { var b = Array.from(document.querySelectorAll("button")).find(function (b) { return /Odrzu|Reject/i.test(b.textContent); }); if (b) b.click(); "consent"; } else document.querySelectorAll("ytmusic-player-queue-item").length > 5 ? "ready" : "loading"')
	[ "$r" = ready ] && break; sleep 5
done
[ "$r" = ready ] || { echo "page not ready: $r"; kill $P; exit 1; }
sleep 20
W=""; for w in $(pgrep -x WebKitWebProces); do [ "$(awk '{print $4}' /proc/$w/stat)" = "$P" ] && W=$w; done
[ -n "$W" ] || W=$(pgrep -n -x WebKitWebProces)
tid() { for t in /proc/$W/task/*; do grep -qs "$1" $t/comm && basename $t; done | head -1; }
SCR=$(tid "Core: Scrolling"); CMP=$(tid eadedCompositor)
tk() { [ -n "$1" ] && awk '{print $14+$15}' /proc/$W/task/$1/stat || echo 0; }
ev 'window.__n = { scroll: 0 }; window.addEventListener("scroll", function () { window.__n.scroll++; }, true); 1' > /dev/null
# page (CSS) coordinates -> screen: the window is maximized, the page is zoomed (outer/inner width)
# and ends 20 px above the bottom of the 1080 px screen (status line).
XY=$(ev 'var r = document.querySelector("ytmusic-tab-renderer#tab-renderer").getBoundingClientRect(), z = outerWidth / innerWidth; Math.round((r.left + r.width / 2) * z) + " " + Math.round(1060 - (innerHeight - (r.top + r.height * 0.85)) * z) + " " + Math.round(r.height * 0.6 * z) + " " + outerWidth')
set -- $XY; X=$1; Y=$2; DY=$3
[ "$4" = 1920 ] || echo "warning: window is $4 px wide, not maximized - touch coordinates may miss"
sleep 3; ev 'window.__n.scroll = 0; 1' > /dev/null
(sh "$D/framecount.sh" $((X - 150)) $((Y - DY - 60)) 300 300 7 > /tmp/tb.frames) &
sleep 0.6
m0=$(tk $W); s0=$(tk $SCR); c0=$(tk $CMP); t0=$(date +%s%N)
sudo python3 "$D/touchswipe.py" $X $Y -$DY 6 300 > /dev/null; sudo python3 "$D/touchswipe.py" $X $((Y - DY)) $DY 6 300 > /dev/null
t1=$(date +%s%N); m1=$(tk $W); s1=$(tk $SCR); c1=$(tk $CMP)
# how long the page's main thread stays busy after the last finger lifted = how far behind it was
d=0; p=$m1; while [ $d -lt 80 ]; do sleep 0.25; q=$(tk $W); [ $((q - p)) -lt 8 ] && break; p=$q; d=$((d + 1)); done
m2=$(tk $W); behind=$((d * 250))
wait
kill -USR2 $P; sleep 0.3
echo "list picture: $(cat /tmp/tb.frames); touch pacing: $(cat /tmp/s2-pacer.out 2>/dev/null)"
echo "swipes at $X,$Y (dy $DY) for $(( (t1 - t0) / 1000000 )) ms: main thread $(( (m1 - m0) * 10 )) ms then busy for another $behind ms, scrolling thread $(( (s1 - s0) * 10 )) ms, compositor $(( (c1 - c0) * 10 )) ms; $(ev 'JSON.stringify(window.__n) + " scrollTop=" + Math.round(document.querySelector("ytmusic-tab-renderer#tab-renderer").scrollTop)')"
echo $P > /tmp/tb.pid
[ "$KEEP" = 1 ] || { kill $P; sleep 2; rm -rf /tmp/tb; }
