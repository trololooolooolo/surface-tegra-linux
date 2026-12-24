#!/bin/sh
# usage: sample.sh url ; samples thread stacks of the web process while wkbench scrolls
. /opt/grate/env
cd /tmp
Malloc=1 WEBKIT_DISABLE_COMPOSITING_MODE=${MODE:-0} timeout 130 python3 wkbench.py "$1" > /tmp/gr.log 2>&1 &
B=$!
sleep ${WAIT:-22}
pid=$(pgrep -n -x ${PROC:-WebKitWebProces})
top -H -b -n 1 -d 1 -p $pid | sed -n 8,16p
: > /tmp/samples.log
for i in $(seq ${N:-16}); do
  sudo gdb -q -batch -p $pid -ex "thread apply all bt 22" >> /tmp/samples.log 2>&1
  sleep 0.05
done
wait $B
grep -a "fps\|terminated" /tmp/gr.log
