#!/bin/bash
A=/android/sidecar/bin/a
for c in "off on" "on off" "off on" "on off"; do
  set -- $c
  $A "setprop mesa.grate.buffer.age $1; setprop mesa.grate.reloc.cache $2; am force-stop com.android.settings; input keyevent HOME" </dev/null
  sleep 5
  echo "age=$1 reloc=$2: $(/android/sidecar/bin/a-bench </dev/null 2>&1 | grep fps)"
done
