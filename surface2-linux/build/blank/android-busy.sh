#!/bin/bash
# Exit 0 while an Android window asks for the screen to stay on (video players do), so s2blank waits.
p=$(/android/sidecar/bin/a "dumpsys power" </dev/null 2>/dev/null)
case $p in *SCREEN_BRIGHT_WAKE_LOCK*|*FULL_WAKE_LOCK*|*SCREEN_DIM_WAKE_LOCK*) exit 0;; esac
exit 1
