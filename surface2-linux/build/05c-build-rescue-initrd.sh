#!/usr/bin/env bash
# Stage 5c: small rescue initrd that patches the system installed on eMMC (rescue/init).
# Run with sudo after 05-build-initrd.sh (reuses work/initrd-tree). Optional build/wifi.txt (SSID=/PSK=).
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; T="$HERE/work/initrd-tree"; O="$HERE/out/rescue"
mkdir -p "$O"; rm -rf "$T/rescue" "$T/payload"; mkdir -p "$T/rescue"
cp "$HERE"/rescue/surface2-bootdiag "$HERE"/rescue/surface2-bootdiag.service "$T/rescue/"
cp "$HERE"/rescue/patch-*.sh "$T/rescue/" 2>/dev/null || true
[ -f "$HERE/wifi.txt" ] && install -m600 "$HERE/wifi.txt" "$T/rescue/wifi.txt" || true
cp "$T/init" "$T/init.install"
sed -e "s/@BUILD_DATE@/$(date -u '+%Y-%m-%d %H:%M:%S')/" "$HERE/rescue/init" > "$T/init"; chmod 755 "$T/init"
( cd "$T" && find . -path ./init.install -prune -o -print | cpio -o -H newc -R 0:0 --quiet | gzip -9 > "$O/initrd" )
mv "$T/init.install" "$T/init"; rm -rf "$T/rescue"
echo "rescue initrd: $(( $(stat -c %s "$O/initrd") / 1024 )) KiB"
