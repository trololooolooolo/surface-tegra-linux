#!/bin/sh
# Exit 0 while the Xv video overlay (the second display plane) is showing something: VLC, mpv and the
# browser's embedded YouTube player all use it. s2blank then leaves the backlight on.
awk '/^plane\[/{p++} p==2 && /fb=/{sub(/.*fb=/,""); exit !($0+0)}' /sys/kernel/debug/dri/1/state 2>/dev/null
