#!/bin/bash
# Dry run of the initramfs Android path on the LIVE Ubuntu tablet, without rebooting:
# the cpio is unpacked into /tmp/s2dry and its /init runs with S2_DRYRUN=1 in a chroot inside a
# private mount namespace (unshare -m), so every mount it makes (second mount of the root fs,
# loop-mounted images, tmpfs /dev, devpts, proc hidepid, binds into the Ubuntu root) exists only
# in that namespace and disappears with it. Dry-run mode skips: module loading, power/control
# and firmware_class writes, /android/next, switch_root; the sidecar runs in TEST MODE (log jobs
# and helper checks for 20 s, no watchdog reboot, no Wi-Fi, no sshd).
# Needs deploy.sh to have run (images, sidecar). Run from the VM: boot/test/dryrun-on-tablet.sh
set -euo pipefail
HERE=$(cd "$(dirname "$0")/.." && pwd)
T=${TABLET:-surface@surface2.lan}; KEY=${KEY:-$HOME/.ssh/id_surface}
SSHO=(-i "$KEY" -o ConnectTimeout=15 -o BatchMode=yes)
CPIO=$HERE/out/initramfs.cpio
[ -f "$CPIO" ] || "$HERE/mk-initramfs.sh"
scp -q "${SSHO[@]}" "$CPIO" "$T:/tmp/s2dry.cpio"
ssh "${SSHO[@]}" "$T" 'sudo bash -s' <<'EOF'
set -u
S=/tmp/s2dry; L=/android/logs/dryrun; BB=/android/sidecar/bin/busybox
[ ! -e /proc/1/root/system/bin/init ] || { echo "not on Ubuntu"; exit 1; }
before=$(losetup -a | grep -c /android/ || true)
rm -rf $S; mkdir -p $S; cd $S && $BB cpio -idm < /tmp/s2dry.cpio 2>/dev/null
echo "=== init (dry run) exit status:"
unshare -m --propagation private chroot $S /bin/busybox env -i S2_DRYRUN=1 /init; echo "rc=$?"
echo "=== waiting for sidecar test mode"
for i in $(seq 60); do [ -e $L/sidecar.test-done ] && break; sleep 1; done
sleep 2
echo "=== initramfs.log (without mountinfo dump)"; grep -v '^[0-9]* [0-9]* [0-9]*:[0-9]* ' $L/initramfs.log
echo "=== mountinfo inside the namespace just before the would-be switch_root:"
awk '/mountinfo before switch_root/{f=1;next} f' $L/initramfs.log | awk '{print $5, $9, $10}' | sed 's/^/   /'
echo "=== sidecar.out"; cat $L/sidecar.out 2>/dev/null
echo "=== sidecar.log"; cat $L/sidecar.log 2>/dev/null
echo "=== status.log (first block)"; awk 'NR==1 || !/^===/' $L/status.log 2>/dev/null | head -n 25
echo "=== cleanup / leak check (host namespace)"
grep -c s2dry /proc/self/mountinfo | sed 's/^/mounts under s2dry visible on host: /'
grep -E ' /(dev|run|tmp|proc|sys) ' /proc/self/mountinfo | awk '{print "   host mount", $5, $9}'
sleep 1; after=$(losetup -a | grep -c /android/ || true)
echo "loop devices on /android images: before=$before after=$after"; losetup -a | grep /android/ || true
for d in $(losetup -a | grep /android/ | cut -d: -f1); do losetup -d $d && echo "detached leaked $d"; done
ls -la /run/sidecar /run/sshd 2>&1 | head -n 3
rm -rf $S /tmp/s2dry.cpio
EOF
