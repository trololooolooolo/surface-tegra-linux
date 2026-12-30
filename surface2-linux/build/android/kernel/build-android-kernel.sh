#!/bin/bash
# Android-capable variant of the Surface 2 7.4 kernel. Re-runnable. Does not touch build/kernel-mainline.
# Env: ANDROID_CMDLINE (appended to built-in cmdline), INITRAMFS (cpio/cpio.gz/dir -> CONFIG_INITRAMFS_SOURCE),
#      RUST_BINDER=auto|0|1 (auto: enable Rust binder only if `make rustavailable` passes), J, MINFREE_MB.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
KM=$HERE/../../kernel-mainline
K=${K:-$HERE/../../../downloads/linux/linux-7.4-rc5}; K=$(cd "$K" && pwd)
OUT=$HERE/out; J=${J:-$(nproc)}; MINFREE_MB=${MINFREE_MB:-1500}
BASECFG=$KM/accel/config
export ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf-
# private Rust toolchain (rustup + bindgen-cli + libclang>=17 from the PyPI wheel), see ../toolchain
TC=$HERE/../toolchain
if [ -d "$TC/cargo/bin" ]; then export RUSTUP_HOME=$TC/rustup CARGO_HOME=$TC/cargo LIBCLANG_PATH=$TC/libclang PATH=$TC/cargo/bin:$PATH; fi
D=arch/arm/boot/dts/nvidia
free_mb(){ df -Pm "$K" | awk 'NR==2{print $4}'; }
[ "$(free_mb)" -ge "$MINFREE_MB" ] || { echo "free space < ${MINFREE_MB} MB, abort"; exit 1; }
mkdir -p "$OUT"
cd "$K"
SAVED=$(mktemp "$OUT/.config.saved.XXXXXX")
cp .config "$SAVED"
restore(){ rc=$?; if [ -n "${WATCH:-}" ]; then kill "$WATCH" 2>/dev/null || true; fi
  cp "$SAVED" "$K/.config" && rm -f "$SAVED"; echo "[trap] tree .config restored (rc=$rc)"; exit $rc; }
trap restore EXIT INT TERM

# DTS + idempotent patches (same as build-accel.sh; already applied in the tree)
cp "$KM/dts/tegra114-microsoft-surface-2-accel.dts" "$K/$D/"
grep -q surface-2-accel.dtb $D/Makefile || sed -i 's/^\(\s*\)tegra114-microsoft-surface-2-drm.dtb \\/&\n\1tegra114-microsoft-surface-2-accel.dtb \\/' $D/Makefile
for p in "$KM"/patches/*.py; do python3 "$p" "$K"; done
# Android-only fixes (Rust binder on 32-bit ARM, tegra-drm/host1x/VI); they touch only code the accel kernel does not build.
# Order matters for the tegra_gem_* chain (each one edits code the previous one added): an alphabetical glob
# only worked on an already-patched tree. Listed scripts run first in this order, any others afterwards.
ORDER="host1x_bo_pin_lookup_per_bo host1x_cache_gather_mappings tegra_gem_cached_mmap_param tegra_gem_fault_around tegra_gem_cached_yuv tegra_gem_cached_dumb"
for n in $ORDER; do python3 "$HERE/patches/$n.py" "$K"; done
for p in "$HERE"/patches/*.py; do case " $ORDER " in *" $(basename "$p" .py) "*) continue;; esac; python3 "$p" "$K"; done

# 1. base = config running on the tablet
cp "$BASECFG" .config
BASE=$(grep '^CONFIG_CMDLINE=' .config | sed 's/^CONFIG_CMDLINE="//; s/"$//')

# 2. AOSP fragment, minus lines that must not be applied
FRAG=$OUT/android-base.filtered.config
grep -v -E '^(CONFIG_(CC_IS_CLANG|AS_IS_LLVM|LD_IS_LLD|STATIC_USERMODEHELPER|PREEMPT)=)' "$HERE/android-base-6.12.config" > "$FRAG"
# (compiler-identity symbols are not settable; STATIC_USERMODEHELPER would break modprobe/hotplug; PREEMPT kept as in base)
./scripts/kconfig/merge_config.sh -m .config "$FRAG" "$HERE/android-extra.config" > "$OUT/merge.log" 2>&1 || true

C=./scripts/config
$C --set-str LOCALVERSION "-surface2-android" --disable LOCALVERSION_AUTO
$C --module DRM_PANEL_SAMSUNG_LTL106HL02 --module DRM_TEGRA
$C --set-val CMA_SIZE_MBYTES 256
# keep what the tablet needs even if the fragment said otherwise
$C --enable MODULES --enable MODULE_UNLOAD
$C --enable VT --enable FRAMEBUFFER_CONSOLE --enable DRM_SIMPLEDRM
# The same kernel must still boot Ubuntu (default path of the initramfs): systemd/udev need FHANDLE, Xorg needs SYSV shm.
$C --enable SYSVIPC --enable IPC_NS --enable FHANDLE --enable DEVMEM
$C --set-str LSM "landlock,lockdown,yama,integrity,selinux,bpf"
$C --set-str ANDROID_BINDER_DEVICES "binder,hwbinder,vndbinder"
$C --enable CMDLINE_FORCE
# SELinux is compiled in but off by default: the Waydroid-patched Android init has all SELinux calls stubbed out
# and Ubuntu does not use it. Override with ANDROID_CMDLINE="selinux=1 ..." if a stock init is ever used.
ANDROID_CMDLINE=${ANDROID_CMDLINE-selinux=0}
$C --set-str CMDLINE "$BASE${ANDROID_CMDLINE:+ $ANDROID_CMDLINE}"
if [ -n "${INITRAMFS:-}" ]; then
  $C --enable BLK_DEV_INITRD --enable RD_GZIP --set-str INITRAMFS_SOURCE "$(readlink -f "$INITRAMFS")"
else $C --set-str INITRAMFS_SOURCE ""; fi
# Rust binder (the only binder left in 7.4)
RB=${RUST_BINDER:-auto}
if [ "$RB" = auto ]; then make -s rustavailable >/dev/null 2>&1 && RB=1 || RB=0; fi
if [ "$RB" = 1 ]; then $C --enable RUST --enable ANDROID_BINDER_IPC_RUST --disable MODVERSIONS; rustc --version | tee "$OUT/rust.versions"; bindgen --version | tee -a "$OUT/rust.versions"; echo "Rust binder: ON"; else echo "Rust binder: OFF (no usable rustc/bindgen)"; fi
make olddefconfig >/dev/null

# 3. reports
cp .config "$OUT/config"
{
 echo "## requested vs final"
 while IFS= read -r l; do
   case "$l" in CONFIG_*=*) ;; *) continue;; esac
   s=${l%%=*}; want=${l#*=}; got=$(grep -E "^$s=" .config | cut -d= -f2- || true)
   [ -z "$got" ] && got=off
   ok=OK; [ "$got" = off ] && ok=MISSING; [ "$want" = y ] && [ "$got" = m ] && ok=MODULE
   [ "$got" = off ] && { if grep -rqE "^\s*config ${s#CONFIG_}\$" --include='Kconfig*' . 2>/dev/null; then ok="MISSING(dep)"; else ok="MISSING(no-symbol)"; fi; }
   echo "$s want=$want got=$got $ok"
 done < <(cat "$FRAG" "$HERE/android-extra.config" | sort -u)
 echo "## base y/m -> off"
 grep -E '^CONFIG_[A-Za-z0-9_]+=[ym]$' "$BASECFG" | while IFS== read -r s v; do
   n=$(grep -E "^$s=" .config | cut -d= -f2- || true); [ -z "$n" ] && echo "$s $v -> off" || true; done
 echo "## base y -> m or m -> y"
 grep -E '^CONFIG_[A-Za-z0-9_]+=[ym]$' "$BASECFG" | while IFS== read -r s v; do
   n=$(grep -E "^$s=" .config | cut -d= -f2- || true); [ -n "$n" ] && [ "$n" != "$v" ] && echo "$s $v -> $n" || true; done
} > "$OUT/config-check.txt"
echo "config check written: $OUT/config-check.txt"

# 4. build, with disk guard
( while sleep 20; do [ "$(free_mb)" -lt "$MINFREE_MB" ] && { echo "DISK LOW: killing make"; pkill -TERM -P $$ make; break; }; done ) & WATCH=$!
make -j$J zImage nvidia/tegra114-microsoft-surface-2-accel.dtb modules
rm -rf "$OUT/modules"; mkdir -p "$OUT/modules"
make modules_install INSTALL_MOD_PATH="$OUT/modules" INSTALL_MOD_STRIP=1
KREL=$(cat include/config/kernel.release)
cp arch/arm/boot/zImage "$OUT/boot-android.efi"
cp $D/tegra114-microsoft-surface-2-accel.dtb "$OUT/s2-mainline-accel.dtb"
echo "$KREL" > "$OUT/kernel.release"
( cd "$OUT" && sha256sum boot-android.efi s2-mainline-accel.dtb config > SHA256SUMS )
ls -l "$OUT"; echo "kernel release: $KREL"
