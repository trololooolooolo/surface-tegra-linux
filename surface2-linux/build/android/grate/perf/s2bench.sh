#!/bin/bash
# s2bench.sh <tag> [rounds]: the fixed on-screen procedure for scrolling cost. Per round: a-bench (Settings,
# after force-stop), a-bench-drawer, Jelly (en.wikipedia.org/wiki/Poland) scroll. (Netflix stops at its profile chooser, VLC at its first-run screens: not used.)
# gfxinfo framestats of Jelly/Netflix are kept in /tmp/<tag>-*.fs. Run in the sidecar as root.
A=/android/sidecar/bin/a; T=$1; N=${2:-2}
swipes(){ $A "for i in 1 2 3; do input swipe 960 850 960 300 500; sleep 0.7; done; for i in 1 2 3; do input swipe 960 300 960 850 500; sleep 0.7; done" </dev/null; }
app(){ # pkg tag
  $A "dumpsys gfxinfo $1 reset >/dev/null" </dev/null; swipes
  $A "dumpsys gfxinfo $1 framestats" </dev/null > /tmp/$T-$2-$r.fs
  echo "$2: $($A "dumpsys gfxinfo $1" </dev/null | grep -E "Total frames|Janky|50th perc|90th perc" | sed 's/.*: //' | tr '\n' ' ')"
}
for r in $(seq 1 $N); do
  echo "== $T round $r"
  $A "am force-stop com.android.settings; input keyevent HOME" </dev/null; sleep 4
  echo "settings: $(/android/sidecar/bin/a-bench </dev/null 2>&1 | grep fps)"
  echo "drawer: $(/android/sidecar/bin/a-bench-drawer </dev/null 2>&1 | grep launcher)"
  $A "am force-stop org.lineageos.jelly; am start -a android.intent.action.VIEW -d https://en.wikipedia.org/wiki/Poland -p org.lineageos.jelly >/dev/null" </dev/null; sleep 20
  app org.lineageos.jelly jelly


  $A "input keyevent HOME" </dev/null; sleep 2
done
