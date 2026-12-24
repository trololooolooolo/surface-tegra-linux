#!/usr/bin/env bash
# Stage 7: monolithic installer built from the WORKING tablet ("golden capture").
# The tested system (Ubuntu 26.04 + XFCE, kernel 7.4 accel with tegra-drm/opentegra, VLC fix,
# Bluetooth firmware + service, long-press right click) is pulled over SSH and packed the same
# way as 05b. Per-device state is left out; the installer /init recreates it.
# Browsers: WebKitGTK 4.1 (the only engine the Tegra 4 GPU can accelerate: GLES 2.0) is shipped with
# /opt/grate and /usr/local/bin/surface2-browser. Chromium (465 MB, software rendering only), Epiphany
# with WebKitGTK 6.0 and valgrind do not fit the 420 MiB initrd and are left out file by file; dpkg still
# lists them, `sudo apt-get install --reinstall chromium chromium-common` brings one back.
# The tools that built Mesa on the tablet (gcc, headers, sanitizers, meson, git), gdb, apitrace, glmark2 data,
# scanner drivers, the flite speech voices and the unused Phosh greeter stay out the same way.
# Needs: work/initrd-tree from 05-build-initrd.sh (run with sudo), the tablet reachable over SSH.
#   STAGE=pull|pack|cpio|all (default all; cpio = re-pack the initrd around the existing .tar.xz)
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
T="$HERE/work/initrd-tree"; O="$HERE/out/golden"; W="$HERE/work"
SSH="ssh -i ${SSH_KEY:-$HOME/.ssh/id_surface} -o BatchMode=yes -o ConnectTimeout=15 -o ServerAliveInterval=15 ${TABLET:-surface@surface2.lan}"
A=usr/lib/arm-linux-gnueabihf
STAGE=${STAGE:-all}
mkdir -p "$O"
if [ "$STAGE" != pack ] && [ "$STAGE" != cpio ]; then
    EXL=$($SSH 'ls /usr/share/locale' | grep -vE '^(pl|en|en_GB|en_US|locale.alias)$' | sed 's|^|--exclude=./usr/share/locale/|' | tr '\n' ' ')
    # exotic Noto script fonts stay out (Sans/Serif/Mono/Display/Symbols/Math/Emoji are kept)
    $SSH "find /usr/share/fonts/truetype/noto -type f | grep -vE '/Noto(Sans|Serif|SansMono|SansDisplay|SerifDisplay|SansSymbols|SansSymbols2|SansMath|ColorEmoji|Music)-[A-Za-z]+\.ttf\$' | sed 's|^|.|' > /tmp/golden-exclude.txt; wc -l < /tmp/golden-exclude.txt"
    $SSH "sudo tar --numeric-owner --xattrs --xattrs-include='*' --one-file-system -C / \
      --exclude='./proc/*' --exclude='./sys/*' --exclude='./dev/*' --exclude='./run/*' --exclude='./tmp/*' --exclude='./boot/efi/*' \
      --exclude='./var/cache/*' --exclude='./var/lib/apt/lists/*' --exclude='./var/log/*' --exclude='./var/tmp/*' \
      --exclude='./var/lib/systemd/random-seed' --exclude='./var/lib/systemd/coredump/*' --exclude='./var/lib/systemd/pstore/*' \
      --exclude='./var/lib/NetworkManager/*' --exclude='./etc/NetworkManager/system-connections/*' \
      --exclude='./var/lib/bluetooth/*' --exclude='./etc/ssh/ssh_host_*' --exclude='./var/lib/surface2-*' \
      --exclude='./home/surface/Videos/*.mp4' --exclude='./mnt/video/*' --exclude='./home/surface/src' --exclude='./home/surface/kernel-kit' --exclude='./home/surface/accel-mods' \
      --exclude='./home/surface/.cache/*' --exclude='./home/surface/.bash_history' --exclude='./home/surface/.Xauthority' --exclude='./home/surface/.xsession-errors*' \
      --exclude='./home/surface/.ssh/known_hosts*' --exclude='./home/surface/.local/share/recently-used.xbel' --exclude='./home/surface/.local/share/vlc' \
      --exclude='./root/.bash_history' --exclude='./root/.cache' \
      --exclude='./usr/lib/linux-hwe-*-tools-*' --exclude='./usr/lib/linux-tools' --exclude='./home/surface/opentegra-builds' --exclude='./usr/lib/xorg/modules/drivers/opentegra_drv.so.good' --exclude='./usr/local/bin/surface2-browser.prev' --exclude='./usr/local/bin/surface2-youtube.prev' --exclude='./usr/local/sbin/surface2-charge-keeper.prev' --exclude='./usr/lib/arm-linux-gnueabihf/*.a' \
      --exclude='./usr/share/ibus/dicts/*' --exclude='./usr/share/backgrounds/*' --exclude='./usr/share/doc/*' --exclude='./usr/share/help/*' --exclude='./usr/share/man/*' \
      --exclude='./usr/share/presage/*' --exclude='./usr/share/gnome-shell' --exclude='./var/lib/swcatalog/*' --exclude='./usr/share/poppler/*' --exclude-from=/tmp/golden-exclude.txt \
      --exclude='./usr/lib/chromium' --exclude='./usr/bin/chromium' --exclude='./usr/share/applications/chromium.desktop' --exclude='./etc/chromium.d' \
      --exclude='./$A/libwebkitgtk-6.0.so*' --exclude='./$A/libjavascriptcoregtk-6.0.so*' --exclude='./$A/webkitgtk-6.0' \
      --exclude='./usr/bin/epiphany*' --exclude='./$A/epiphany-browser' --exclude='./usr/share/epiphany-browser' --exclude='./usr/share/applications/org.gnome.Epiphany.desktop' \
      --exclude='./usr/libexec/valgrind' --exclude='./$A/valgrind' --exclude='./usr/lib/valgrind' \
      --exclude='./home/surface/boot-accel-*.efi' --exclude='./home/surface/.local/share/surface2-browser' \
      --exclude='./usr/libexec/gcc' --exclude='./usr/lib/gcc' --exclude='./usr/include' --exclude='./usr/bin/*-lto-dump-*' --exclude='./usr/lib/debug' \
      --exclude='./$A/libasan.so*' --exclude='./$A/libtsan.so*' --exclude='./$A/libubsan.so*' --exclude='./$A/liblsan.so*' --exclude='./$A/libhwasan.so*' \
      --exclude='./usr/bin/gdb' --exclude='./$A/apitrace' --exclude='./home/surface/.config/chromium' \
      --exclude='./usr/lib/python3/dist-packages/mesonbuild' --exclude='./usr/lib/python3/dist-packages/setuptools' --exclude='./usr/lib/python3/dist-packages/pygments' \
      --exclude='./usr/lib/git-core' --exclude='./usr/bin/git' --exclude='./usr/bin/gtk4-encode-symbolic-svg' --exclude='./usr/share/glmark2' \
      --exclude='./$A/sane' --exclude='./usr/share/varnam' --exclude='./$A/libgovarnam*' --exclude='./$A/libflite*' \
      --exclude='./usr/bin/phrog' --exclude='./usr/libexec/xdg-desktop-portal-phrosh' \
      --exclude='./$A/libgs.so*' --exclude='./$A/libonnxruntime*' --exclude='./$A/libMagick*' --exclude='./$A/ImageMagick-*' \
      $EXL -cf - ." > "$W/rootfs-golden.tar"
    rm -rf "$O/esp"; mkdir -p "$O/esp"
    # boot partition: default kernel (accel) + fallbacks; duplicates and unused variants are left out to save initrd space
    $SSH "sudo tar -C /boot/efi --exclude='./btry.efi' --exclude='./boot-accel.efi' --exclude='./boot-accel-cma64.efi' --exclude='./boot-safe.efi' --exclude='./boot-drm.efi' \
      --exclude='./s2-mainline-drm.dtb' --exclude='./*.prev' --exclude='./alt' --exclude='./cmdline.txt.bak' --exclude='./efi/microsoft/boot/bcd.menu-failed' -cf - ." | tar -C "$O/esp" --no-same-owner -xf -
    cp "$O/esp/cmdline.txt" "$O/cmdline-emmc.txt"
    printf '# Golden-capture installer: the boot files come as they are on the reference tablet.\nKERNEL=rc4\nDTB=golden\nCOUNTDOWN=20\n' > "$O/install.conf"
    ls -l "$W/rootfs-golden.tar"; du -sh "$O/esp"
fi
[ "$STAGE" = pull ] && exit 0
# always ship the pristine two-entry boot menu, not whatever state the boot manager left behind
cp "$HERE/kernel-mainline/bootmenu/bcd.menu" "$O/esp/efi/microsoft/boot/bcd"
rm -f "$O"/esp/efi/microsoft/boot/bcd.LOG* "$O"/esp/efi/microsoft/boot/*.blf "$O"/esp/efi/microsoft/boot/*.regtrans-ms
sed -e "s/@BUILD_DATE@/$(date '+%Y-%m-%d %H:%M:%S')/" -e "s/@SUITE@/${SUITE:-26.04}/" "$HERE/installer/init" > "$T/init"; chmod 755 "$T/init"     # initrd-tree may hold an older copy
[ "$STAGE" = cpio ] || xz -c --check=crc32 -T4 --arm --lzma2=preset=9,dict=192MiB "$W/rootfs-golden.tar" > "$O/surface2-rootfs.tar.xz"
( cd "$O" && sha256sum surface2-rootfs.tar.xz > surface2-rootfs.tar.xz.sha256 )
sha256sum "$W/rootfs-golden.tar" | cut -d' ' -f1 > "$O/rootfs-golden.tar.sha256"
rm -rf "$T/payload"; mkdir -p "$T/payload/alt"
cp "$O/surface2-rootfs.tar.xz" "$O/surface2-rootfs.tar.xz.sha256" "$O/install.conf" "$O/cmdline-emmc.txt" "$T/payload/"
cp -r "$O/esp" "$T/payload/"
[ -f "$HERE/wifi.txt" ] && cp "$HERE/wifi.txt" "$T/payload/" || true
( cd "$T" && find . | cpio -o -H newc -R 0:0 --quiet > "$O/initrd" )
rm -rf "$T/payload"
SZ=$(stat -c %s "$O/initrd"); echo "golden initrd: $((SZ/1024/1024)) MiB (xz payload $(( $(stat -c %s "$O/surface2-rootfs.tar.xz")/1024/1024 )) MiB)"
[ "$SZ" -lt $((420*1024*1024)) ] || { echo "FATAL: initrd over 420 MiB (EFI stub initrd limit)"; exit 1; }
( cd "$O" && sha256sum initrd > initrd.sha256 )
