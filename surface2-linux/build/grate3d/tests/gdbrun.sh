#!/bin/sh
# usage: gdbrun.sh N url ; attaches gdb to the web process of each run until one crashes
. /opt/grate/env
cd /tmp
i=0
while [ $i -lt $1 ]; do
  i=$((i+1))
  WEBKIT_DISABLE_COMPOSITING_MODE=0 timeout 130 python3 wkbench.py "$2" > /tmp/gr.log 2>&1 &
  B=$!
  pid=""
  for t in 1 2 3 4 5 6 7 8 9 10; do sleep 1; pid=$(pgrep -n -x WebKitWebProces); [ -n "$pid" ] && break; done
  [ -z "$pid" ] && { echo "no web process"; wait $B; continue; }
  sudo timeout 140 gdb -q -batch -p $pid -ex "handle SIGPIPE SIGUSR1 SIGUSR2 nostop noprint pass" -ex continue -ex "bt 22" -ex "info registers pc" > /tmp/gdb$i.log 2>&1
  wait $B
  grep -a "fps\|terminated" /tmp/gr.log
  if grep -a -q "^#0" /tmp/gdb$i.log; then grep -a "received signal\|^#" /tmp/gdb$i.log | cut -c1-190; break; fi
done
