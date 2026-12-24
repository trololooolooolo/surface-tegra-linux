#!/bin/bash
# Run as root on the tablet from the directory holding kit/ bootmenu/ tablet/.
set -euo pipefail
cd "$(dirname "$0")/.."
mountpoint -q /boot/efi || mount /dev/mmcblk0p1 /boot/efi
install -m755 kit/kswitch /usr/local/sbin/kswitch
mkdir -p /usr/local/share/kswitch /etc/X11/surface2
install -m644 bootmenu/test-try.efi bootmenu/bcd.menu bootmenu/bcd.try /usr/local/share/kswitch/
cp /etc/X11/xorg.conf.d/20-surface2.conf /etc/X11/surface2/opentegra.conf
install -m644 tablet/modesetting.conf /etc/X11/surface2/modesetting.conf
install -m755 tablet/surface2-xorg-select tablet/surface2-kernel-guard /usr/local/sbin/
install -m644 tablet/surface2-xorg-select.service tablet/surface2-kernel-guard.service /etc/systemd/system/
# the /dev/mem GPIO poke + i2c_hid rebind is a 5.17 workaround; mainline powers the touchscreen from its DT
mkdir -p /etc/systemd/system/surface-touch-init.service.d
printf '[Unit]\nConditionKernelVersion=<6\n' > /etc/systemd/system/surface-touch-init.service.d/kernel.conf
systemctl daemon-reload
systemctl enable -q surface2-xorg-select.service surface2-kernel-guard.service
( cd kit && sha256sum -c SHA256SUMS )
kswitch setup
kswitch install kit
install -m644 kit/boot-drm.efi kit/s2-mainline-drm.dtb /boot/efi/
sync
ls -l /boot/efi /boot/efi/efi/microsoft/boot | head -40
df -h /boot/efi | tail -1
kswitch status
