#!/bin/bash
# Builds the out-of-tree v4l2loopback module against the Android kernel tree (must be the configured,
# built tree of the CURRENT kernel/out build: run right after build-android-kernel.sh, which restores
# the tree's .config afterwards - so this script re-applies kernel/out/config temporarily).
# Source: https://github.com/umlaeute/v4l2loopback (cloned to downloads/v4l2loopback/src, commit in camera.md).
# Output: ../boot/sidecar/modules/v4l2loopback.ko (deployed with the sidecar, insmod'ed by run.sh android_camera).
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
K=$(cd "$HERE/../../../downloads/linux/linux-7.4-rc5" && pwd)
SRC=$(cd "$HERE/../../../downloads/v4l2loopback/src" && pwd)
OUT=$HERE/../boot/sidecar/modules
export ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf-
SAVED=$(mktemp); cp "$K/.config" "$SAVED"
trap 'cp "$SAVED" "$K/.config"; rm -f "$SAVED"' EXIT
cp "$HERE/../kernel/out/config" "$K/.config"
make -C "$K" -s olddefconfig modules_prepare >/dev/null
B=$(mktemp -d); cp -a "$SRC/." "$B/"
# MJPEG/JPEG: v4l2loopback sizes compressed frames as w*h*depth/8 with depth 32 and ignores the producer's
# sizeimage; Android's external camera HAL rejects any sizeimage > w*h*2 -> depth 16 (frames are far smaller)
python3 - "$B/v4l2loopback_formats.h" <<'PY'
import re, sys
p = sys.argv[1]; s = open(p).read()
n = 0
for name in ('"Motion-JPEG"', '"JFIF JPEG"'):
    i = s.index(name); j = s.index('.depth = 32', i); assert j - i < 120
    s = s[:j] + '.depth = 16' + s[j + len('.depth = 32'):]; n += 1
open(p, 'w').write(s); print("v4l2loopback: MJPEG/JPEG depth 16 (%d)" % n)
PY
make -C "$K" M="$B" modules
mkdir -p "$OUT"
cp "$B/v4l2loopback.ko" "$OUT/"; arm-linux-gnueabihf-strip --strip-debug "$OUT/v4l2loopback.ko"
modinfo "$OUT/v4l2loopback.ko" | grep -E '^(version|vermagic|srcversion)'
rm -rf "$B"
