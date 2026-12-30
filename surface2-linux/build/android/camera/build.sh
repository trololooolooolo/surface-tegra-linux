#!/bin/bash
# Cross-builds s2cam for the sidecar (Ubuntu armhf rootfs; links libturbojpeg.so.0 from it).
# sysroot/: turbojpeg.h + libturbojpeg.so copied from the tablet's Ubuntu (libturbojpeg0-dev).
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
arm-linux-gnueabihf-gcc -O2 -march=armv7-a -mfpu=neon -mfloat-abi=hard -Wall -Wno-misleading-indentation \
	-I "$HERE/sysroot/include" -o "$HERE/../boot/sidecar/bin/s2cam" "$HERE/s2cam.c" -L "$HERE/sysroot/lib" -lturbojpeg -lm -Wl,--allow-shlib-undefined
arm-linux-gnueabihf-readelf -d "$HERE/../boot/sidecar/bin/s2cam" | grep NEEDED
