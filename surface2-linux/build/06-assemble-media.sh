#!/usr/bin/env bash
# Stage 6: pack the rootfs and stage the installer medium as a plain directory (out/media).
# Copy the CONTENTS of out/media onto a FAT32 (MBR) USB stick. Nothing here touches a device.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="${ROOT:-$HERE/rootfs}"; OUT="$HERE/out"; M="$OUT/media"
RC4="$HERE/bootchain/surface-2-rpi-bookworm-bootfiles"; RC3="$HERE/debian-usb"
GOLDEN="$HERE/../resources/surface2-revival/boot/tegra114-microsoft-surface-2.dtb"
[ "$(stat -c %s "$GOLDEN")" = 22487 ] || { echo "golden DTB has unexpected size"; exit 1; }
rm -rf "$M"; mkdir -p "$M/esp" "$M/alt"

# --- what the firmware boots from the stick: bootmgr -> bcd -> test.efi -> boot.efi (rc3, can load an initrd)
cp -r "$RC3/efi" "$M/"; cp "$RC3/test.efi" "$M/"; cp "$RC3/boot.efi" "$M/boot.efi"
rm -f "$M"/efi/microsoft/boot/bcd.LOG* "$M"/efi/microsoft/boot/*.blf "$M"/efi/microsoft/boot/*.regtrans-ms
cp "$GOLDEN" "$M/tegra114-microsoft-surface-2.dtb"
cp "$OUT/initrd" "$M/initrd"
printf 'dtb=tegra114-microsoft-surface-2.dtb initrd=/initrd console=tty1 consoleblank=0 loglevel=4 cpuidle.off=1\n' > "$M/cmdline.txt"

# --- what gets installed on the eMMC ESP: rc4 kernel (matches the modules in the rootfs) + golden DTB
cp -r "$RC4/efi" "$M/esp/"; cp "$RC4/test.efi" "$RC4/boot.efi" "$M/esp/"
rm -f "$M"/esp/efi/microsoft/boot/bcd.LOG* "$M"/esp/efi/microsoft/boot/*.blf "$M"/esp/efi/microsoft/boot/*.regtrans-ms
cp "$M/esp/efi/boot/bootarm.efi" "$M/esp/efi/microsoft/boot/bootmgfw.efi"
cp "$GOLDEN" "$M/esp/tegra114-microsoft-surface-2.dtb"
printf 'dtb=tegra114-microsoft-surface-2.dtb root=/dev/mmcblk0p2 console=tty1 consoleblank=0 loglevel=7 systemd.show_status=true cpuidle.off=1 rootwait rw tegra_wdt.heartbeat=10\n' > "$M/cmdline-emmc.txt"

# --- alternates selectable in install.conf (bring-up fallbacks)
cp "$RC3/boot.efi" "$M/alt/boot-rc3.efi"
cp "$RC4/tegra114-microsoft-surface-2.dtb" "$M/alt/dtb-openrt2022.dtb"
cp "$RC3/tegra114-microsoft-surface-2.dtb" "$M/alt/dtb-openrt2024.dtb"
cat > "$M/install.conf" <<'C'
# Surface 2 installer settings (edit on any PC, plain text)
# KERNEL: rc4 = 5.17.0-rc4 (default, has WiFi modules) | rc3 = 5.17.0-rc3 (no WiFi module, bring-up fallback)
KERNEL=rc4
# DTB: golden (default, surface2-revival) | openrt2022 | openrt2024
DTB=golden
# seconds to abort (hold Power) before the eMMC is wiped
COUNTDOWN=20
C
cat > "$M/wifi.txt.example" <<'C'
SSID=NazwaSieci
PSK=haslo
C
[ -n "${SSH_PUBKEY:-}" ] && cp "$SSH_PUBKEY" "$M/authorized_keys"

# --- rootfs payload
tar --numeric-owner --xattrs --xattrs-include='*' --one-file-system -C "$ROOT" \
    --exclude=./proc/* --exclude=./sys/* --exclude=./dev/* --exclude=./run/* --exclude=./tmp/* \
    --exclude=./var/cache/apt/archives/*.deb --exclude=./var/lib/apt/lists/* --exclude=./var/log/*.log \
    -cf - . | gzip -6 > "$M/surface2-rootfs.tar.gz"
( cd "$M" && sha256sum surface2-rootfs.tar.gz > surface2-rootfs.tar.gz.sha256 )
SZ=$(stat -c %s "$M/surface2-rootfs.tar.gz")
[ "$SZ" -lt 4294967295 ] || { echo "FATAL: rootfs archive >= 4 GiB, does not fit FAT32"; exit 1; }
chown -R "${SUDO_UID:-0}:${SUDO_GID:-0}" "$OUT"
du -sh "$M"; ls -la "$M"
