#!/bin/sh
# usage: gdbscroll.sh url ; browser + debugger on the page process + wheel scrolling
export DISPLAY=:0
(setsid surface2-browser "$1" > /tmp/s2b.log 2>&1 &)
sleep 25
pid=$(pgrep -n -x WebKitWebProces)
(sudo timeout 100 gdb -q -batch -p $pid -ex "handle SIGPIPE SIGUSR1 SIGUSR2 nostop noprint pass" -ex continue -ex "bt 24" > /tmp/gdbs.log 2>&1 &)
sleep 6
for i in $(seq 1 60); do xdotool mousemove 900 600 click 5 click 5 click 5; sleep 0.3; done
for i in $(seq 1 30); do xdotool mousemove 900 600 click 4 click 4 click 4; sleep 0.3; done
sleep 3
grep -a "received signal\|^#" /tmp/gdbs.log | cut -c1-180
echo "webprocs=$(pgrep -x WebKitWebProces | wc -l)"
kill $(pgrep -n -x python3)
sudo kill $(pgrep -x gdb) 2>/dev/null
