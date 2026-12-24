#!/usr/bin/env bash
# Stage 4: kernel modules/firmware, hardware fixes, user and services (run as root).
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="${ROOT:-$HERE/rootfs}"
KVER="5.17.0-rc4-next-20220217-g21d89a4d51a7"
SSH_PUBKEY="${SSH_PUBKEY:-/home/user/.ssh/id_surface.pub}"
USERNAME=surface; PIN="${PIN:-1234}"

# kernel modules + Marvell firmware (must match the rc4 boot.efi installed on the ESP)
rm -rf "$ROOT/usr/lib/modules/$KVER"
mkdir -p "$ROOT/usr/lib/modules" "$ROOT/usr/lib/firmware/mrvl"
cp -a "$HERE/kernel-payload/lib/modules/$KVER" "$ROOT/usr/lib/modules/"
cp -a "$HERE/kernel-payload/lib/firmware/mrvl/." "$ROOT/usr/lib/firmware/mrvl/"
chown -R root:root "$ROOT/usr/lib/modules/$KVER" "$ROOT/usr/lib/firmware/mrvl"
rm -f "$ROOT/usr/lib/modules/$KVER/build" "$ROOT/usr/lib/modules/$KVER/source"
depmod -b "$ROOT/usr" "$KVER" 2>/dev/null || depmod -b "$ROOT" "$KVER"

cp -a --no-preserve=ownership "$HERE/overlay/." "$ROOT/"
install -d -m 700 "$ROOT/root/.ssh"
install -m 600 "$SSH_PUBKEY" "$ROOT/root/.ssh/authorized_keys"

cat > "$ROOT/etc/fstab" <<'F'
/dev/mmcblk0p2  /           ext4    defaults,noatime    0   1
/dev/mmcblk0p1  /boot/efi   vfat    defaults,noatime,nofail    0   2
tmpfs           /tmp        tmpfs   defaults,nosuid,nodev 0 0
F
mkdir -p "$ROOT/boot/efi"
echo surface2 > "$ROOT/etc/hostname"
printf '127.0.0.1 localhost\n127.0.1.1 surface2\n::1 localhost ip6-localhost ip6-loopback\n' > "$ROOT/etc/hosts"
: > "$ROOT/etc/systemd/zram-generator.conf"   # kernel 5.17 here has no CONFIG_ZRAM: an empty file disables the generator (a zram0 job would hang forever)
printf 'Surface 2 - Ubuntu \\r (\\l)   WiFi: \\4{mlan0}\n\n' > "$ROOT/etc/issue"

systemd-nspawn -q --timezone=off --resolv-conf=off --bind-ro=/etc/resolv.conf:/run/systemd/resolve/stub-resolv.conf -D "$ROOT" --pipe /bin/bash -euxo pipefail -c "
export LC_ALL=C
sed -i 's/^# *\(en_US.UTF-8\|pl_PL.UTF-8\)/\1/' /etc/locale.gen; locale-gen
update-locale LANG=pl_PL.UTF-8
ln -sf /usr/share/zoneinfo/Europe/Warsaw /etc/localtime; echo Europe/Warsaw > /etc/timezone
id $USERNAME >/dev/null 2>&1 || useradd -m -u 1000 -s /bin/bash -G sudo,video,audio,input,render,netdev,plugdev,dialout $USERNAME
echo '$USERNAME:$PIN' | chpasswd
install -d -m 700 -o $USERNAME -g $USERNAME /home/$USERNAME/.ssh
install -m 600 -o $USERNAME -g $USERNAME /root/.ssh/authorized_keys /home/$USERNAME/.ssh/authorized_keys
rm -f /etc/ssh/ssh_host_*
systemctl enable ssh NetworkManager systemd-timesyncd surface-firstboot surface-touch-init surface-wifi-powersave
systemctl disable greetd 2>/dev/null || true
systemctl enable phosh
systemctl set-default graphical.target
systemctl disable systemd-networkd-wait-online NetworkManager-wait-online systemd-oomd ModemManager whoopsie.path 2>/dev/null || true
systemctl mask systemd-binfmt.service proc-sys-fs-binfmt_misc.automount sys-fs-fuse-connections.mount 2>/dev/null || true
: > /etc/machine-id
"
echo "$USERNAME ALL=(ALL) NOPASSWD:ALL" > "$ROOT/etc/sudoers.d/surface2"; chmod 440 "$ROOT/etc/sudoers.d/surface2"
rm -f "$ROOT/etc/dpkg/dpkg.cfg.d/zz-build-unsafe-io"
echo "stage 4 done"
