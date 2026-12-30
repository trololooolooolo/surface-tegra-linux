#!/bin/sh
# ytm-60.sh BROWSER [ENV=VALUE ...]: does a YouTube Music song play past its first minute?
# Starts a separate test instance (private profile), starts the song with a real click and watches
# the player until it passes 80 s or stays at one position for 45 s.  Run on the tablet.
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
	r=$(ev 'if (location.host.indexOf("consent") === 0) { var b = Array.from(document.querySelectorAll("button")).find(function (b) { return /Odrzu|Reject/i.test(b.textContent); }); if (b) b.click(); "consent"; } else document.querySelector("#play-pause-button") && document.querySelector("video") ? "ready" : "loading"')
	[ "$r" = ready ] && break; sleep 5
done
[ "$r" = ready ] || { echo "page not ready: $r"; kill $P; exit 1; }
sleep 15
st() { ev 'var v = document.querySelector("video"); var b = v.buffered.length ? v.buffered.end(v.buffered.length - 1) : 0; v.currentTime.toFixed(0) + " " + Math.round(v.duration) + " " + Math.round(b) + " " + (v.paused ? "paused" : "playing") + " " + v.readyState + " " + (document.querySelector(".ad-showing") ? "ad" : "song")'; }
BXY=$(ev 'var r = document.querySelector("#play-pause-button").getBoundingClientRect(), z = outerWidth / innerWidth; Math.round((r.left + r.width / 2) * z) + " " + Math.round(1060 - (innerHeight - (r.top + r.height / 2)) * z)')
xdotool mousemove $BXY click 1; sleep 2; xdotool mousemove 1659 1079
last=""; same=0; n=0; res="gave up after 300 s"
while [ $n -lt 100 ]; do
	sleep 3; n=$((n + 1)); s=$(st); set -- $s
	[ "$6" = song ] && [ "$1" -ge 80 ] 2>/dev/null && { res="PLAYS PAST THE FIRST MINUTE (at $1 s of $2, buffered to $3)"; break; }
	if [ "$4" = paused ] && [ ${clicks:-0} -lt 4 ]; then      # an advertisement may start paused
		clicks=$((${clicks:-0} + 1)); xdotool mousemove $BXY click 1; sleep 2; xdotool mousemove 1659 1079; continue
	fi
	[ "$6" = ad ] && { ads=$((${ads:-0} + 1)); [ $ads -lt 70 ] && [ "$1" != "$last" ] && { last=$1; same=0; continue; }; }
	if [ "$1" = "$last" ]; then same=$((same + 1)); else same=0; fi; last=$1
	[ $same -ge 15 ] && { res="STUCK at $1 s of $2 ($6, $4, readyState $5, buffered to $3)"; break; }
done
echo "$res (ad seen for ${ads:-0} polls, extra clicks ${clicks:-0}) | UA: $(ev 'navigator.userAgent.replace(/.*\((\w+).*/, "$1")')"
echo $P > /tmp/tb.pid
[ "$KEEP" = 1 ] || { kill $P; sleep 3; rm -rf /tmp/tb; }
