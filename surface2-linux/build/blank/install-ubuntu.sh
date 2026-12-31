#!/bin/bash
# Install s2blank on the tablet's Ubuntu (run there as root, from a copy of this directory).
# Idle time: IDLE=<seconds> in /etc/default/surface2-blank (default 300). Off: systemctl disable --now surface2-blank
set -e
d=$(dirname "$0")
install -m 755 "$d/s2blank" /usr/local/sbin/s2blank
install -m 755 "$d/ubuntu-busy.sh" /usr/local/sbin/s2blank-busy
install -m 644 "$d/surface2-blank.service" /etc/systemd/system/surface2-blank.service
systemctl daemon-reload
systemctl enable --now surface2-blank.service
systemctl restart surface2-blank.service
