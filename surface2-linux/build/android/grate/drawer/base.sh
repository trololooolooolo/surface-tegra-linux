#!/bin/bash
A=/android/sidecar/bin/a
for i in 1 2 3; do
  $A "am force-stop com.android.settings; input keyevent HOME" </dev/null; sleep 5
  echo "settings cold: $(/android/sidecar/bin/a-bench </dev/null 2>&1 | grep fps)"
done
echo "settings warm: $(/android/sidecar/bin/a-bench </dev/null 2>&1 | grep fps)"
for i in 1 2; do echo "drawer: $(/android/sidecar/bin/a-bench-drawer </dev/null 2>&1 | grep launcher)"; done
