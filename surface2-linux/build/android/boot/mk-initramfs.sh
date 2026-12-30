#!/bin/bash
# Build the dual-boot initramfs (newc cpio, all files root-owned, includes /dev/console) for
# build/android/kernel/build-android-kernel.sh:
#   INITRAMFS=$PWD/build/android/boot/out/initramfs.cpio build/android/kernel/build-android-kernel.sh
# No root needed. Output: out/initramfs.cpio (+ .sha256, + the spec list used).
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
BB=${BB:-$HERE/../../installer/bb/usr/bin/busybox}   # static armhf busybox 1.37 (Ubuntu busybox-static)
OUT=$HERE/out
mkdir -p "$OUT"
[ -f "$BB" ] || { echo "no busybox at $BB"; exit 1; }
file -b "$BB" | grep -q 'ARM.*statically linked' || { echo "$BB is not a static ARM binary"; exit 1; }
sh -n "$HERE/initramfs/init"; sh -n "$HERE/initramfs/init.android"

SPEC=$OUT/initramfs.list
cat > "$SPEC" <<EOF
dir   bin      0755
dir   sbin     0755
dir   usr      0755
dir   usr/bin  0755
dir   usr/sbin 0755
dir   dev      0755
nod   dev/console 0600 c 5 1
nod   dev/null    0666 c 1 3
dir   proc     0755
dir   sys      0755
dir   host     0755
dir   a        0755
file  bin/busybox 0755 $BB
slink bin/sh   busybox
file  init     0755 $HERE/initramfs/init
file  init.android 0644 $HERE/initramfs/init.android
EOF
python3 "$HERE/tools/mkcpio.py" "$SPEC" "$OUT/initramfs.cpio"
( cd "$OUT" && sha256sum initramfs.cpio > initramfs.cpio.sha256 )
ls -l "$OUT/initramfs.cpio"; cat "$OUT/initramfs.cpio.sha256"
