#!/bin/bash
# Deploy the native-Android files to the Surface 2 (Ubuntu running). Re-runnable.
# Copies: Waydroid system.img/vendor.img (sha256-verified, transferred only when different),
# vendor overlay -> /android/overlay/vendor/upper, sidecar -> /android/sidecar, android-boot ->
# /usr/local/sbin, default /android/config (only if missing), and - if built - the Android
# kernel (.efi only when it has a built-in initramfs) + its modules -> /android/kernel, /android/modules.
# Never: touches the ESP, reboots, loads/unloads kernel modules, restarts services.
# Uses rsync when the tablet has it, otherwise tar over ssh (the tablet has no rsync by default).
# Env: TABLET (surface@surface2.lan), KEY (~/.ssh/id_surface), SKIP_IMAGES=1
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
T=${TABLET:-surface@surface2.lan}; KEY=${KEY:-$HOME/.ssh/id_surface}
SSHO=(-i "$KEY" -o ConnectTimeout=15 -o BatchMode=yes -o ServerAliveInterval=15)
IMG=$HERE/images/waydroid
BB=$HERE/../installer/bb/usr/bin/busybox
KOUT=$HERE/kernel/out
r() { ssh "${SSHO[@]}" "$T" "$@"; }
say() { echo "== $*"; }

say "preflight"
r 'sudo -n true' || { echo "passwordless sudo needed on $T"; exit 1; }
r '[ ! -e /proc/1/root/system/bin/init ]' || { echo "tablet is running Android (sidecar session); deploy from Ubuntu"; exit 1; }
for f in system.img vendor.img; do
	r "! sudo losetup -j /android/$f 2>/dev/null | grep -q ." || { echo "/android/$f is loop-attached on the tablet, aborting"; exit 1; }
done
for f in "$IMG/system.img" "$IMG/vendor.img" "$BB"; do [ -f "$f" ] || { echo "missing $f"; exit 1; }; done
bash -n "$HERE/boot/sidecar/run.sh"; bash -n "$HERE/boot/sidecar/lib.sh"; bash -n "$HERE/boot/android-boot"

say "directories"
r 'sudo install -d -m 0755 -o 0 -g 0 /android /android/overlay /android/overlay/vendor /android/logs /android/kernel /android/modules
   sudo install -d -m 0755 -o 0 -g 0 /android/overlay/vendor/upper
   sudo install -d -m 0700 -o 0 -g 0 /android/overlay/vendor/work
   [ -d /android/data ] || sudo install -d -m 0771 -o 1000 -g 1000 /android/data'

# push_tree SRC_DIR DEST_DIR [tar mode option]: DEST becomes an exact root-owned copy of SRC
push_tree() {
	local src=$1 dst=$2 mode=${3:-go-w}
	tar -C "$src" --owner=0 --group=0 --numeric-owner --mode="$mode" -cf - . \
	| r "set -e; sudo rm -rf '$dst.new'; sudo install -d -m 0755 '$dst.new'; sudo tar -C '$dst.new' -xpf -;
	     sudo chown 0:0 '$dst.new'; sudo chmod 0755 '$dst.new';
	     [ -e '$dst' ] && sudo mv '$dst' '$dst.old'; sudo mv '$dst.new' '$dst'; sudo rm -rf '$dst.old'"
	echo "   $src -> $T:$dst"
}

if [ "${SKIP_IMAGES:-0}" != 1 ]; then
	say "images (sha256 compare, copy if different)"
	for f in system.img vendor.img; do
		want=$(sha256sum "$IMG/$f" | cut -d' ' -f1)
		have=$(r "sudo sha256sum /android/$f 2>/dev/null | cut -d' ' -f1" || true)
		if [ "$want" = "$have" ]; then echo "   $f up to date ($want)"; continue; fi
		echo "   copying $f ($(du -h "$IMG/$f" | cut -f1)) ..."
		if r 'command -v rsync >/dev/null'; then
			rsync -e "ssh ${SSHO[*]}" --rsync-path='sudo rsync' -t --inplace --partial "$IMG/$f" "$T:/android/$f.part"
		else
			r "sudo sh -c 'cat > /android/$f.part'" < "$IMG/$f"
		fi
		have=$(r "sudo sha256sum /android/$f.part | cut -d' ' -f1")
		[ "$want" = "$have" ] || { echo "   sha256 MISMATCH for $f: $have != $want"; exit 1; }
		r "sudo chmod 0644 /android/$f.part && sudo chown 0:0 /android/$f.part && sudo mv /android/$f.part /android/$f && sync"
		echo "   $f ok ($want)"
	done
fi

say "vendor overlay -> /android/overlay/vendor/upper"
push_tree "$HERE/overlay/vendor" /android/overlay/vendor/upper 'u=rwX,go=rX'

say "btservices APEX overlay (Bluetooth.apk) -> /android/overlay/btservices"
push_tree "$HERE/overlay/btservices" /android/overlay/btservices 'u=rwX,go=rX'

say "sidecar -> /android/sidecar"
ST=$(mktemp -d); trap 'rm -rf "$ST"' EXIT
cp -a "$HERE/boot/sidecar/." "$ST/"
install -m 0755 "$BB" "$ST/bin/busybox"
push_tree "$ST" /android/sidecar 'go-w'

say "android-boot, config"
r "sudo sh -c 'cat > /usr/local/sbin/android-boot && chown 0:0 /usr/local/sbin/android-boot && chmod 0755 /usr/local/sbin/android-boot'" < "$HERE/boot/android-boot"
# the initramfs sources this copy instead of its built-in one, so boot-script changes need no kernel rebuild
r "sudo sh -c 'mkdir -p /android/boot && cat > /android/boot/init.android && chown 0:0 /android/boot/init.android && chmod 0644 /android/boot/init.android'" < "$HERE/boot/initramfs/init.android"
r "[ -f /android/config ] || sudo sh -c 'cat > /android/config && chown 0:0 /android/config && chmod 0644 /android/config'" < "$HERE/boot/config.default"
r 'echo "   /android/config:"; sed "s/^/      /" /android/config'

if [ -f "$KOUT/kernel.release" ] && [ -d "$KOUT/modules/lib/modules/$(cat "$KOUT/kernel.release")" ]; then
	KREL=$(cat "$KOUT/kernel.release")
	say "kernel modules $KREL -> /android/modules/$KREL"
	MT=$ST/mods; mkdir -p "$MT"
	cp -a "$KOUT/modules/lib/modules/$KREL/." "$MT/"; rm -f "$MT/build" "$MT/source"
	push_tree "$MT" "/android/modules/$KREL" 'go-w'
	if grep -q '^CONFIG_INITRAMFS_SOURCE=".\+"' "$KOUT/config" 2>/dev/null; then
		say "kernel (has built-in initramfs) -> /android/kernel"
		for f in boot-android.efi config kernel.release s2-mainline-accel.dtb SHA256SUMS; do
			[ -f "$KOUT/$f" ] && r "sudo sh -c 'cat > /android/kernel/$f.new && chown 0:0 /android/kernel/$f.new && chmod 0644 /android/kernel/$f.new' && sudo mv /android/kernel/$f.new /android/kernel/$f" < "$KOUT/$f"
		done
		r "cd /android/kernel && sha256sum -c --ignore-missing SHA256SUMS"
	else
		echo "== kernel: $KOUT/config has no INITRAMFS_SOURCE, .efi NOT deployed (build it with INITRAMFS=..., see boot/README.md)"
	fi
fi
r sync

say "tablet state"
r 'sudo find /android -maxdepth 2 \( -path /android/data -prune -o -path /android/logs -prune \) -o -print | sort | sed "s/^/   /"'
r 'sudo /usr/local/sbin/android-boot --check' || echo "   (android-boot --check reports what is still missing; nothing was changed)"
echo "deploy done (no reboot, no modules, ESP untouched)"
