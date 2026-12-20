#!/usr/bin/env bash
# Stage 3: install the touch-first userspace into the rootfs (run as root on the build host).
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="${ROOT:-$HERE/rootfs}"
cat > "$ROOT/usr/sbin/policy-rc.d" <<'P'
#!/bin/sh
exit 101
P
chmod +x "$ROOT/usr/sbin/policy-rc.d"
systemd-nspawn -q --timezone=off --resolv-conf=off --bind-ro=/etc/resolv.conf:/run/systemd/resolve/stub-resolv.conf -D "$ROOT" --pipe /bin/bash -euxo pipefail -c '
export DEBIAN_FRONTEND=noninteractive LC_ALL=C
apt-get update -q
apt-get -y -q dist-upgrade
apt-get -y -q install \
  phosh-core phosh-plugins \
  openssh-server sudo network-manager wpasupplicant iw wireless-regdb rfkill \
  i2c-tools python3 kmod usbutils evtest kbd nano less htop curl wget iputils-ping iproute2 \
  alsa-utils libgl1-mesa-dri libgles2 libegl1 mesa-utils \
  nautilus gnome-text-editor fonts-dejavu-core \
  systemd-zram-generator systemd-timesyncd systemd-resolved dosfstools e2fsprogs fdisk parted \
  tzdata locales console-setup-linux
apt-get clean
rm -rf /var/lib/apt/lists/*
'
rm -f "$ROOT/usr/sbin/policy-rc.d"
echo "stage 3 done"
