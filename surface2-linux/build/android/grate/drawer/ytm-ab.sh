#!/bin/bash
# on the sidecar: $1 = tag, $2 = mesa.grate.buffer.age, $3 = mesa.grate.reloc.cache ("off" or "on"; "on" = the default)
A=/android/sidecar/bin/a; T=$1
$A "setprop mesa.grate.buffer.age $2; setprop mesa.grate.reloc.cache $3; am force-stop com.google.android.apps.youtube.music" </dev/null
sleep 2
$A "monkey -p com.google.android.apps.youtube.music -c android.intent.category.LAUNCHER 1 >/dev/null 2>&1" </dev/null
sleep 15
bash /tmp/trace-app.sh /tmp/$T-home-scroll.trace com.google.android.apps.youtube.music "input swipe 1000 750 1000 350 600; sleep 0.8; input swipe 1000 750 1000 350 600; sleep 0.8; input swipe 1000 350 1000 750 600; sleep 0.8; input swipe 1000 350 1000 750 600; sleep 1" 2>&1 | head -1
$A "input tap 600 905" </dev/null; sleep 3; $A "input tap 479 937" </dev/null; sleep 4
/android/sidecar/bin/a-shot /android/logs/$T-player.png </dev/null >/dev/null
bash /tmp/trace-app.sh /tmp/$T-player.trace com.google.android.apps.youtube.music "sleep 5" 2>&1 | head -1
bash /tmp/ytm-measure.sh $T
