#!/usr/bin/env bash
# Stage 3b: finish configuration and drop the desktop GNOME session that Recommends pulled in.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; ROOT="${ROOT:-$HERE/rootfs}"
printf '#!/bin/sh\nexit 101\n' > "$ROOT/usr/sbin/policy-rc.d"; chmod +x "$ROOT/usr/sbin/policy-rc.d"
systemd-nspawn -q --timezone=off --resolv-conf=off --bind-ro=/etc/resolv.conf:/run/systemd/resolve/stub-resolv.conf -D "$ROOT" --pipe /bin/bash -euxo pipefail -c '
export DEBIAN_FRONTEND=noninteractive LC_ALL=C
dpkg --configure -a
apt-get update -q
apt-get -y -q install fdisk
apt-get -y -q purge gdm3 gnome-shell ubuntu-session gnome-shell-ubuntu-extensions || true
apt-get -y -q autoremove --purge
apt-get clean; rm -rf /var/lib/apt/lists/*
dpkg -l | grep -cE "^ii"; dpkg -l | grep -vE "^(ii|\+|\||Desired)" | head
dpkg -l | grep -E "^ii +(phosh|phoc|phosh-osk|squeekboard|stevia|gnome-shell|gdm3|greetd|phrog|mesa-libgallium|systemd |network-manager |openssh-server)" | cut -c1-90
'
rm -f "$ROOT/usr/sbin/policy-rc.d"
echo "stage 3b done"
