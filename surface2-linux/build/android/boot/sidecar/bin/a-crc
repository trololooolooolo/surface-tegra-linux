#!/bin/bash
# crcwatch.sh [samples]: read the display controller's frame CRC repeatedly. On a screen that does not
# change, more than one value means the picture flickers. Needs debugfs. Run as root in the sidecar.
N=${1:-120}; F=/sys/kernel/debug/dri/drm/crtc-0/crc
for i in $(seq $N); do cat $F; done | sort | uniq -c | sort -rn | head -6
