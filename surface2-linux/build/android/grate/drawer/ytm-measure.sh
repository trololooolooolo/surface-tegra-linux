#!/bin/bash
# on the sidecar: $1 = tag; measures queue scroll on the player screen (must be open)
T=$1
bash /tmp/trace-app.sh /tmp/$T-queue.trace com.google.android.apps.youtube.music "input swipe 1400 850 1400 300 600; sleep 0.8; input swipe 1400 850 1400 300 600; sleep 0.8; input swipe 1400 300 1400 850 600; sleep 0.8; input swipe 1400 300 1400 850 600; sleep 1" 2>&1 | head -1
