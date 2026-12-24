#!/usr/bin/env bash
# Stage 5: lean installer initrd (tools + /init only; payloads stay on the FAT medium).
# Needs root only to read the root-owned rootfs.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="${ROOT:-$HERE/rootfs}"; I="$HERE/installer"; T="$HERE/work/initrd-tree"; OUT="$HERE/out"
SUITE="$(. "$ROOT/etc/os-release"; echo "$VERSION_ID")"
rm -rf "$T"; mkdir -p "$T"/{bin,sbin,usr/bin,usr/sbin,lib,etc,proc,sys,dev,tmp,run,mnt/usb,mnt/target,root} "$OUT"
install -m755 "$I/bb/usr/bin/busybox" "$T/bin/busybox"
for a in sh mount umount sed grep awk tr seq df cat cp mv rm mkdir sleep date dmesg sync head tail tee clear setsid sha256sum kill ln chmod chown reboot poweroff uname gzip ls stat dd lsusb vi less find wc cut sort hexdump free ps; do ln -sf busybox "$T/bin/$a"; done
BINS="/usr/bin/bash /usr/bin/tar /usr/sbin/sfdisk /usr/sbin/mkfs.vfat /usr/sbin/mke2fs /usr/sbin/blockdev /usr/sbin/e2fsck"
python3 - "$ROOT" "$T" $BINS <<'PY'
import os, shutil, subprocess, sys
root, tree, bins = sys.argv[1], sys.argv[2], sys.argv[3:]
libdirs = ['/usr/lib/arm-linux-gnueabihf', '/lib/arm-linux-gnueabihf', '/usr/lib', '/lib']
def real(p):                      # resolve symlinks inside the rootfs
    for _ in range(20):
        full = root + p
        if os.path.islink(full):
            t = os.readlink(full); p = t if t.startswith('/') else os.path.normpath(os.path.join(os.path.dirname(p), t))
        else: return p
    raise SystemExit('symlink loop ' + p)
def needed(p):
    out = subprocess.run(['readelf', '-d', root + p], capture_output=True, text=True).stdout
    return [l.split('[')[1].split(']')[0] for l in out.splitlines() if '(NEEDED)' in l]
seen, todo = set(), []
for b in bins:
    rb = real(b)
    if not os.path.exists(root + rb): raise SystemExit('missing in rootfs: ' + b)
    shutil.copy2(root + rb, tree + '/usr/bin/' + os.path.basename(b)); todo.append(rb)
while todo:
    for n in needed(todo.pop()):
        if n in seen: continue
        seen.add(n)
        for d in libdirs:
            if os.path.exists(root + d + '/' + n):
                r = real(d + '/' + n); shutil.copy2(root + r, tree + '/lib/' + n); todo.append(r); break
        else: raise SystemExit('library not found: ' + n)
ld = real('/lib/ld-linux-armhf.so.3'); shutil.copy2(root + ld, tree + '/lib/ld-linux-armhf.so.3')
print('libs:', ' '.join(sorted(seen)))
PY
# real xz (busybox unxz lacks BCJ filters and >64 MiB dictionaries); liblzma comes from the rootfs
install -m755 "$I/xz/usr/bin/xz" "$T/usr/bin/xz"
cp -L "$ROOT/usr/lib/arm-linux-gnueabihf/liblzma.so.5" "$T/lib/liblzma.so.5"
ln -sf mke2fs "$T/usr/bin/mkfs.ext4"
ln -sf ../usr/bin/bash "$T/bin/bash"
install -m644 "$ROOT/etc/mke2fs.conf" "$T/etc/mke2fs.conf"
install -m755 "$HERE/../resources/surface2-revival/boot/devmem2" "$T/usr/bin/devmem2"
install -m644 "$I/usb-handoff.sh" "$T/usb-handoff.sh"
sed -e "s/@BUILD_DATE@/$(date -u '+%Y-%m-%d %H:%M:%S')/" -e "s/@SUITE@/$SUITE/" "$I/init" > "$T/init"; chmod 755 "$T/init"
printf 'root:x:0:0:root:/root:/bin/bash\n' > "$T/etc/passwd"; printf 'root:x:0:\n' > "$T/etc/group"
( cd "$T" && find . | cpio -o -H newc -R 0:0 --quiet | gzip -9 > "$OUT/initrd" )
SZ=$(stat -c %s "$OUT/initrd"); echo "initrd: $((SZ/1024)) KiB"
[ "$SZ" -lt $((50*1024*1024)) ] || { echo "FATAL: initrd over 50 MB"; exit 1; }
