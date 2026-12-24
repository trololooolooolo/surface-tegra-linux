#!/bin/sh
# ytv.sh label [VAR=val ...] : play the test video in GPU mode with extra environment, report frames and screenshot
export DISPLAY=:0; . /opt/grate/env; cd /tmp
L=$1; shift
(sleep 52; scrot -o /tmp/ytv-$L.png) &
env "$@" Malloc=1 WEBKIT_DISABLE_COMPOSITING_MODE=${MODE:-0} GST_DEBUG=2 timeout 100 python3 ytplay.py "${URL:-https://www.youtube.com/watch?v=aqz-KE-bpKQ}" tablet 60 > /tmp/ytv-$L.log 2>&1
wait
echo "$L: $(grep -a '^ *60s' /tmp/ytv-$L.log | cut -c1-110)"
sed "s/\x1b\[[0-9;]*m//g" /tmp/ytv-$L.log | grep -a "WARN\|ERROR" | grep -av "QoS\|too_late\|being dropped\|udmabuf\|underflow\|discont\|TrackVideo" | sed "s/^[0-9:.]* *[0-9]* *[0-9a-fx]* *//" | cut -c1-200 | sort | uniq -c | sort -rn | head -4
