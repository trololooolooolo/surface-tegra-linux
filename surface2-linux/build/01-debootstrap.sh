#!/usr/bin/env bash
# Stage 1: bare Ubuntu armhf rootfs (run as root). SUITE=noble is the fallback.
set -euo pipefail
SUITE="${SUITE:-resolute}"
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="${ROOT:-$HERE/rootfs}"
[ -e "$ROOT/etc/os-release" ] && { echo "rootfs already exists: $ROOT"; exit 0; }
debootstrap --arch=armhf --variant=minbase --components=main,universe \
  --include=systemd-sysv,udev,dbus,ca-certificates,locales,apt-utils \
  "$SUITE" "$ROOT" http://ports.ubuntu.com/ubuntu-ports /usr/share/debootstrap/scripts/gutsy
cat > "$ROOT/etc/apt/sources.list" <<S
deb http://ports.ubuntu.com/ubuntu-ports $SUITE main universe restricted multiverse
deb http://ports.ubuntu.com/ubuntu-ports $SUITE-updates main universe restricted multiverse
deb http://ports.ubuntu.com/ubuntu-ports $SUITE-security main universe restricted multiverse
S
rm -f "$ROOT/etc/apt/sources.list.d/"*.sources
echo "stage 1 done: $(. "$ROOT/etc/os-release"; echo "$PRETTY_NAME")"
