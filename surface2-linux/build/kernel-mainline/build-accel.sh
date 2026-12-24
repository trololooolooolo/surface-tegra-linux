#!/bin/bash
# Build boot-accel.efi + s2-mainline-accel.dtb from the already-built 7.4 tree (same modules as the kit).
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
K=${K:-$HERE/../../downloads/linux/linux-7.4-rc5}
OUT=$HERE/accel; J=${J:-$(nproc)}
export ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf-
D=arch/arm/boot/dts/nvidia
cp "$HERE/dts/tegra114-microsoft-surface-2-accel.dts" "$K/$D/"
cd "$K"
grep -q surface-2-accel.dtb $D/Makefile || sed -i 's/^\(\s*\)tegra114-microsoft-surface-2-drm.dtb \\/&\n\1tegra114-microsoft-surface-2-accel.dtb \\/' $D/Makefile
for p in "$HERE"/patches/*.py; do python3 "$p" "$K"; done
BASE=$(grep '^CONFIG_CMDLINE=' .config | sed 's/^CONFIG_CMDLINE="dtb=[^ ]* //; s/"$//')
cp .config "$OUT/config.before"
./scripts/config --enable DRM_PANEL_SAMSUNG_LTL106HL02 --set-str CMDLINE "dtb=s2-mainline-accel.dtb $BASE"
for o in "$@"; do ./scripts/config $o; done
make olddefconfig >/dev/null
make -j$J zImage nvidia/tegra114-microsoft-surface-2-accel.dtb
cp arch/arm/boot/zImage "$OUT/boot-accel.efi"
cp $D/tegra114-microsoft-surface-2-accel.dtb "$OUT/s2-mainline-accel.dtb"
cp .config "$OUT/config"
( cd "$OUT" && sha256sum boot-accel.efi s2-mainline-accel.dtb > SHA256SUMS )
ls -l "$OUT"
