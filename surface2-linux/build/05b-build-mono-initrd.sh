#!/usr/bin/env bash
# Stage 5b: monolithic installer initrd (tools + /init + whole payload in /payload).
# Used because Linux 5.17 cannot see the external USB port on Surface 2 (see STATUS.md);
# UEFI loads everything into RAM instead. The ARM EFI stub must place the initrd below
# kernel+512 MB, so the image has to stay well under ~450 MB -> slimmed rootfs, xz.
# Run after 05-build-initrd.sh (reuses work/initrd-tree) and 06-assemble-media.sh (reuses out/media).
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="${ROOT:-$HERE/rootfs}"; T="$HERE/work/initrd-tree"; M="$HERE/out/media"; O="$HERE/out/mono"
A=usr/lib/arm-linux-gnueabihf
mkdir -p "$O"
if [ ! -f "$O/surface2-rootfs.tar.xz" ] || [ "${REPACK:-0}" = 1 ]; then
    EXL=$(cd "$ROOT/usr/share/locale" && ls | grep -vE '^(pl|en|en_GB|en_US|locale.alias)$' | sed 's|^|--exclude=./usr/share/locale/|' | tr '\n' ' ')
    VK=$(for v in broadcom freedreno nouveau panfrost powervr_mesa radeon virtio; do echo -n "--exclude=./$A/libvulkan_$v.so --exclude=./usr/share/vulkan/icd.d/${v}_icd.json "; done)
    # Files left out to fit the size limit (packages stay registered in dpkg; `apt install --reinstall` restores them):
    #   ibus emoji/unicode dicts, wallpapers, docs/help/man, non-pl/en locales, Vulkan drivers for other GPUs,
    #   WebKitGTK 4.1 (only evolution-alarm-notify uses it), Ghostscript lib, ONNX runtime, ImageMagick libs.
    sudo tar --numeric-owner --xattrs --xattrs-include='*' --one-file-system -C "$ROOT" \
     --exclude='./proc/*' --exclude='./sys/*' --exclude='./dev/*' --exclude='./run/*' --exclude='./tmp/*' \
     --exclude='./var/cache/*' --exclude='./var/lib/apt/lists/*' --exclude='./var/log/*.log' \
     --exclude='./usr/share/ibus/dicts/*' --exclude='./usr/share/backgrounds/*' --exclude='./usr/share/doc/*' --exclude='./usr/share/help/*' --exclude='./usr/share/man/*' \
     --exclude="./$A/libwebkit2gtk-4.1.so*" --exclude="./$A/libjavascriptcoregtk-4.1.so*" --exclude="./$A/webkit2gtk-4.1" --exclude="./$A/libgs.so*" --exclude="./$A/libonnxruntime*" --exclude="./$A/libMagick*" --exclude="./$A/ImageMagick-*" \
     $VK $EXL -cf "$HERE/work/rootfs-mono.tar" .
    xz -c --check=crc32 -T4 --arm --lzma2=preset=9,dict=192MiB "$HERE/work/rootfs-mono.tar" > "$O/surface2-rootfs.tar.xz"
fi
( cd "$O" && sha256sum surface2-rootfs.tar.xz > surface2-rootfs.tar.xz.sha256 )
rm -rf "$T/payload"; mkdir -p "$T/payload"
cp "$O/surface2-rootfs.tar.xz" "$O/surface2-rootfs.tar.xz.sha256" "$T/payload/"
cp -r "$M/esp" "$M/alt" "$M/install.conf" "$M/cmdline-emmc.txt" "$T/payload/"
[ -f "$HERE/wifi.txt" ] && cp "$HERE/wifi.txt" "$T/payload/" || true
# Uncompressed cpio: the payload is already xz, and the kernel then needs no second copy for inflating.
( cd "$T" && find . | cpio -o -H newc -R 0:0 --quiet > "$O/initrd" )
rm -rf "$T/payload"
SZ=$(stat -c %s "$O/initrd"); echo "mono initrd: $((SZ/1024/1024)) MiB"
[ "$SZ" -lt $((420*1024*1024)) ] || { echo "FATAL: mono initrd over 420 MiB (EFI stub initrd limit)"; exit 1; }
