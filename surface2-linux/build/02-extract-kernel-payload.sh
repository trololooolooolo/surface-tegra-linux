#!/usr/bin/env bash
# Stage 2: pull the modules matching boot.efi (5.17.0-rc4-next-20220217) and the Marvell
# firmware out of the Open-RT WinPE/RPi installer image, without mounting anything.
# Method follows resources/surface-2-arch-linux/build.sh.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
XZ="$HERE/../downloads/rpi-winpe-surface2.img.xz"
KVER="5.17.0-rc4-next-20220217-g21d89a4d51a7"
W="$HERE/work"; P="$HERE/kernel-payload"; mkdir -p "$W"
gptpart() { python3 - "$1" "$2" <<'PY'
import struct, sys
b = open(sys.argv[1], 'rb').read(1048576); n = int(sys.argv[2])
h = b[512:1024]; assert h[:8] == b'EFI PART', 'not a GPT disk'
lba, cnt, sz = struct.unpack('<Q', h[72:80])[0], struct.unpack('<I', h[80:84])[0], struct.unpack('<I', h[84:88])[0]
e = b[lba*512 + (n-1)*sz : lba*512 + n*sz]
first, last = struct.unpack('<QQ', e[32:48])
print(first, last - first + 1)
PY
}
if [ ! -s "$W/rpi_root.img" ]; then
  ( xz -dc "$XZ" || true ) | head -c 1048576 > "$W/head.bin"
  read -r S Z < <(gptpart "$W/head.bin" 2)
  ( xz -dc -T0 "$XZ" || true ) | dd of="$W/ntfs_p2.img" bs=1M skip=$((S*512)) count=$((Z*512)) iflag=fullblock,skip_bytes,count_bytes conv=sparse status=none
  ( ntfscat "$W/ntfs_p2.img" bookworm.img || true ) | head -c 1048576 > "$W/head.bin"
  read -r S Z < <(gptpart "$W/head.bin" 2)
  ( ntfscat "$W/ntfs_p2.img" bookworm.img || true ) | dd of="$W/rpi_root.img" bs=1M skip=$((S*512)) count=$((Z*512)) iflag=fullblock,skip_bytes,count_bytes conv=sparse status=none
  rm -f "$W/ntfs_p2.img" "$W/head.bin"
fi
rm -rf "$P"; mkdir -p "$P/lib/modules" "$P/lib/firmware/mrvl"
dbg() { debugfs -R "$1" "$W/rpi_root.img" 2>/dev/null; }
dbg "rdump /usr/lib/modules/$KVER $P/lib/modules"
for f in $(dbg "ls -p /usr/lib/firmware/mrvl" | awk -F/ '$6 ~ /^sd8[78]97|^usb8[78]97|^sd8797|^pcie8897/ {print $6}'); do
  dbg "dump /usr/lib/firmware/mrvl/$f $P/lib/firmware/mrvl/$f"
done
dbg "ls -p /usr/lib/firmware/mrvl" | awk -F/ '{print $6}' | tr '\n' ' '; echo
dbg "cat /etc/os-release" | head -2
dbg "ls -p /etc/modules-load.d" | awk -F/ '{print $6}' | tr '\n' ' '; dbg "cat /etc/modules"
find "$P" -name '*.ko*' | sed "s|$P||"
ls -la "$P/lib/firmware/mrvl"
[ -s "$P/lib/modules/$KVER/kernel/drivers/net/wireless/marvell/mwifiex/mwifiex_sdio.ko" ] || { echo "FATAL: mwifiex_sdio.ko missing"; exit 1; }
echo "stage 2 done"
