#!/bin/sh
# framecount.sh X Y W H SECONDS: grab a screen region 30 times a second and print how many
# grabs differ from the one before = picture updates actually visible there (never more than the
# grab rate, which is printed too: the tablet manages about 19 grabs a second while a page is busy).
export DISPLAY=${DISPLAY:-:0} XAUTHORITY=${XAUTHORITY:-$HOME/.Xauthority}
ffmpeg -loglevel error -f x11grab -framerate 30 -video_size ${3}x${4} -i "$DISPLAY+$1,$2" -t $5 -f framemd5 - 2>/dev/null |
	awk -F, -v secs=$5 '!/^#/ { n++; if (last != "" && $NF != last) c++; last = $NF } END { printf "%d picture updates in %d s = %.1f/s (grab rate %.0f/s)\n", c, secs, c / secs, n / secs }'
