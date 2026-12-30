#!/bin/bash
# Offline ELF audit of out/: headers, TEXTREL, DT_NEEDED against what a /vendor library may use on
# LOS 20 (LLNDK + VNDK-SP v33 + /vendor/lib), and every undefined dynamic symbol resolved against
# the libraries it would actually bind to on the device (extracted Waydroid images).
set -uo pipefail
G=$(cd "$(dirname "$0")" && pwd)
IMG=/home/user/surface2-linux/build/android/images/waydroid
SYS=$IMG/system-tree/system
VNDK=$SYS/apex/com.android.vndk.current
VEND=$IMG/vendor-tree
NM=$G/ndk/android-ndk-r26d/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-nm
OUT=$G/out
LLNDK=" $(tr '\n' ' ' < "$VNDK/etc/llndk.libraries.33.txt") "
VNDKSP=" $(tr '\n' ' ' < "$VNDK/etc/vndksp.libraries.33.txt") "
rc=0

# where a NEEDED name is found for a vendor (sphal) library: ours, LLNDK (/system/lib), VNDK-SP (apex)
locate() {
  local n=$1
  local ours; ours=$(find "$OUT/vendor" -name "$n" | head -1)
  if [ -n "$ours" ]; then echo "ours:$ours"; return; fi
  if [[ "$LLNDK" == *" $n "* ]] && [ -e "$SYS/lib/$n" -o -L "$SYS/lib/$n" ]; then
    local t="$SYS/lib/$n"
    # /system/lib/libc.so -> /apex/com.android.runtime/lib/bionic/libc.so (absolute, inside the image)
    if [ -L "$t" ]; then t=$(readlink "$t"); case "$t" in /apex/*) t=$SYS$t ;; esac; fi
    [ -f "$t" ] && { echo "llndk:$t"; return; }
  fi
  if [[ "$VNDKSP" == *" $n "* ]] && [ -f "$VNDK/lib/$n" ]; then echo "vndk-sp:$VNDK/lib/$n"; return; fi
  if [ -f "$VEND/lib/$n" ]; then echo "vendor:$VEND/lib/$n"; return; fi
  echo "MISSING"
}
# libc/libm/libdl are in /system/lib/bootstrap or apex runtime; the /system/lib copies are fine for symbols
defsyms() { "$NM" -D --defined-only "$1" 2>/dev/null | awk '{print $NF}' | sed 's/@.*//'; }

for f in $(cd "$OUT" && find . -type f | sort); do
  p=$OUT/$f
  echo "=================== $f ($(stat -c %s "$p") B)"
  file -b "$p"
  readelf -h "$p" | grep -E "Type:|Machine:|Flags:" | sed 's/^ */  /'
  if readelf -d "$p" | grep -q TEXTREL; then echo "  TEXTREL: YES  <-- BAD"; rc=1; else echo "  TEXTREL: none"; fi
  readelf -d "$p" | grep -E "SONAME|RUNPATH|RPATH" | sed 's/^ */  /'
  readelf -lW "$p" | grep -q "GNU_STACK.*RWE" && { echo "  executable stack  <-- BAD"; rc=1; }
  tmp=$(mktemp); : > "$tmp"
  for n in $(readelf -d "$p" | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p'); do
    where=$(locate "$n")
    printf "  NEEDED %-26s %s\n" "$n" "${where%%:*}"
    [ "$where" = MISSING ] && rc=1 || defsyms "${where#*:}" >> "$tmp"
  done
  # the dri driver is dlopen()ed by EGL; it needs nothing from EGL, but list it anyway
  sort -u "$tmp" -o "$tmp"
  und=$("$NM" -D --undefined-only "$p" | awk '{print $NF}' | sed 's/@.*//' | sort -u)
  nund=$(echo "$und" | grep -c . || true)
  miss=$(comm -23 <(echo "$und" | grep .) "$tmp")
  weak=$("$NM" -D --undefined-only "$p" | awk '$1=="w"{print $NF}' | sed 's/@.*//' | sort -u)
  hard=$(comm -23 <(echo "$miss" | grep .) <(echo "$weak" | grep .))
  echo "  undefined symbols: $nund, unresolved: $(echo "$miss" | grep -c . || true) (strong: $(echo "$hard" | grep -c . || true))"
  [ -n "$miss" ] && echo "$miss" | sed 's/^/    unresolved: /'
  [ -n "$hard" ] && rc=1
  rm -f "$tmp"
  case "$f" in
    *libEGL_grate.so) D=$(defsyms "$p"); for s in eglGetDisplay eglGetPlatformDisplay eglInitialize eglGetProcAddress eglCreateWindowSurface; do
        grep -qx "$s" <<< "$D" && echo "  exports $s" || { echo "  MISSING export $s"; rc=1; }; done ;;
    *libGLESv2_grate.so) D=$(defsyms "$p"); echo "  exports $(echo "$D" | grep -c '^gl') gl* symbols";
        # extension entry points (glEGLImageTargetTexture2DOES ...) come from eglGetProcAddress
        for s in glDrawArrays glTexImage2D glReadPixels glGenFramebuffers glBlendFuncSeparate; do
        grep -qx "$s" <<< "$D" && echo "  exports $s" || { echo "  MISSING export $s"; rc=1; }; done ;;
    *tegra_dri.so) defsyms "$p" | grep -E "^__driDriverGetExtensions" | sed 's/^/  exports /' ;;
  esac
done
echo "audit rc=$rc"
exit $rc
