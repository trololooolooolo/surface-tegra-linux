#!/bin/bash
# Build the grate (Tegra 4) Mesa for Android 13 (bionic, armv7, API 33) + test program eglt.
# Everything happens under this directory; downloads/grate/{mesa,libdrm} are only read.
#   ./build.sh            full build (re-sync sources, apply patches, configure, compile, collect out/)
#   STEP=mesa ./build.sh  skip source sync and libdrm (incremental mesa rebuild)
#   STEP=test ./build.sh  only rebuild test/eglt
set -euo pipefail
G=$(cd "$(dirname "$0")" && pwd)
ROOT=/home/user/surface2-linux
API=33
NDK=${NDK:-$G/ndk/android-ndk-r26d}
TC=$NDK/toolchains/llvm/prebuilt/linux-x86_64
TRIPLE=armv7a-linux-androideabi
CC="$TC/bin/${TRIPLE}${API}-clang"
CXX="$TC/bin/${TRIPLE}${API}-clang++"
STEP=${STEP:-all}
ARCHFLAGS="-march=armv7-a -mfloat-abi=softfp -mfpu=neon -mthumb"
SYSROOT_PREFIX=$G/work/prefix          # static libdrm + its pkg-config file
MESA=$G/src/mesa
DRM=$G/src/libdrm
BMESA=$G/work/build-mesa
BDRM=$G/work/build-libdrm
OUT=$G/out
[ -x "$CC" ] || { echo "NDK missing: $CC (download android-ndk-r26d-linux.zip into $G/ndk)"; exit 1; }
mkdir -p "$G/work" "$OUT"

cross_file() {
cat > "$G/work/android-armv7.ini" <<EOF
[binaries]
c = '$CC'
cpp = '$CXX'
ar = '$TC/bin/llvm-ar'
strip = '$TC/bin/llvm-strip'
nm = '$TC/bin/llvm-nm'
pkgconfig = '/usr/bin/pkg-config'

[properties]
needs_exe_wrapper = true
pkg_config_libdir = '$SYSROOT_PREFIX/lib/pkgconfig'

[built-in options]
c_args = [$(printf "'%s'," $ARCHFLAGS) '-fPIC']
cpp_args = [$(printf "'%s'," $ARCHFLAGS) '-fPIC']
c_link_args = [$(printf "'%s'," $ARCHFLAGS) '-Wl,--no-undefined', '-Wl,-z,defs', '-Wl,--build-id=sha1', '-Wl,--undefined-version', '-Wl,--exclude-libs,libdrm.a']
cpp_link_args = [$(printf "'%s'," $ARCHFLAGS) '-static-libstdc++', '-Wl,--no-undefined', '-Wl,-z,defs', '-Wl,--build-id=sha1', '-Wl,--undefined-version', '-Wl,--exclude-libs,libdrm.a']

[host_machine]
system = 'linux'   # Mesa 22.2 only enables DRI for 'linux' (docs/android.rst uses the same)
cpu_family = 'arm'
cpu = 'armv7'
endian = 'little'
EOF
}

sync_sources() {
  # Fresh copies of the source trees, then our patches on top (never touch downloads/ in place).
  mkdir -p "$G/src"
  rsync -a --delete --exclude .git --exclude .gitlab-ci "$ROOT/downloads/grate/mesa/" "$MESA/"
  rsync -a --delete --exclude .git "$ROOT/downloads/grate/libdrm/" "$DRM/"
  for p in "$G"/patches/mesa-*.patch; do
    [ -e "$p" ] || continue
    echo "== patch $(basename "$p")"; patch -d "$MESA" -p1 --no-backup-if-mismatch < "$p"
  done
  for p in "$G"/patches/libdrm-*.patch; do
    [ -e "$p" ] || continue
    echo "== patch $(basename "$p")"; patch -d "$DRM" -p1 --no-backup-if-mismatch < "$p"
  done
}

build_libdrm() {
  rm -rf "$BDRM" "$SYSROOT_PREFIX"
  meson setup "$BDRM" "$DRM" --cross-file "$G/work/android-armv7.ini" \
    --prefix "$SYSROOT_PREFIX" --libdir lib --buildtype release \
    -Ddefault_library=static -Db_staticpic=true \
    -Dlibkms=false -Dintel=false -Dradeon=false -Damdgpu=false -Dnouveau=false -Dvmwgfx=false \
    -Domap=false -Dexynos=false -Dfreedreno=false -Dtegra=false -Dvc4=false -Detnaviv=false \
    -Dcairo-tests=false -Dman-pages=false -Dvalgrind=false -Dinstall-test-programs=false -Dudev=false
  ninja -C "$BDRM" install
}

build_mesa() {
  if [ ! -f "$BMESA/build.ninja" ]; then
    # Only the grate gallium driver; no LLVM, no Vulkan, no GLX/GBM; Android platform via the
    # stub libraries Mesa builds itself (the real ones exist on the device).
    meson setup "$BMESA" "$MESA" --cross-file "$G/work/android-armv7.ini" \
      --prefix /vendor --libdir lib --buildtype release -Db_ndebug=true --wrap-mode=nofallback \
      -Dplatforms=android -Dandroid-stub=true -Dplatform-sdk-version=$API \
      -Dgallium-drivers=grate -Dvulkan-drivers= -Ddri-drivers= \
      -Dllvm=disabled -Ddraw-use-llvm=false -Dshared-llvm=disabled \
      -Degl=enabled -Dgles1=enabled -Dgles2=enabled -Dopengl=true -Dshared-glapi=enabled \
      -Dglx=disabled -Dgbm=disabled -Dglvnd=false \
      -Degl-lib-suffix=_grate -Dgles-lib-suffix=_grate \
      -Ddri-drivers-path=/vendor/lib/grate -Ddri-search-path=/vendor/lib/grate \
      -Dgallium-vdpau=disabled -Dgallium-va=disabled -Dgallium-xvmc=disabled -Dgallium-omx=disabled \
      -Dgallium-xa=disabled -Dgallium-nine=false -Dgallium-opencl=disabled \
      -Dshader-cache=disabled -Dzlib=disabled -Dzstd=disabled \
      -Dvalgrind=disabled -Dlibunwind=disabled -Dlmsensors=disabled -Dselinux=false \
      -Dbuild-tests=false -Dtools= -Dperfetto=false -Dosmesa=false -Dxlib-lease=disabled
  fi
  ninja -C "$BMESA"
}

collect() {
  # meson install drops the build-tree RUNPATHs and makes tegra_dri.so out of the megadriver
  local ST=$G/work/stage S="$TC/bin/llvm-strip"
  rm -rf "$ST" "$OUT/vendor"
  DESTDIR="$ST" meson install -C "$BMESA" --no-rebuild >/dev/null
  mkdir -p "$OUT/vendor/lib/egl" "$OUT/vendor/lib/grate"
  for f in libEGL_grate.so libGLESv2_grate.so libGLESv1_CM_grate.so; do
    install -m644 "$ST/vendor/lib/$f" "$OUT/vendor/lib/egl/$f"     # EGL loader: /vendor/lib/egl/lib*_<ro.hardware.egl>.so
  done
  install -m644 "$ST/vendor/lib/libglapi_grate.so" "$OUT/vendor/lib/"  # found by soname via /vendor/lib
  install -m644 "$ST/vendor/lib/grate/tegra_dri.so" "$OUT/vendor/lib/grate/"
  for f in $(find "$OUT/vendor" -name '*.so'); do "$S" --strip-unneeded "$f"; done
  if readelf -d $(find "$OUT/vendor" -name '*.so') | grep -E "RUNPATH|RPATH|TEXTREL"; then
    echo "RUNPATH/TEXTREL left in output"; exit 1
  fi
}

build_test() {
  mkdir -p "$OUT/test"
  "$CC" $ARCHFLAGS -O2 -Wall -Wextra -fPIE -pie \
    -o "$OUT/test/eglt" "$G/test/eglt.c" -ldl
  "$TC/bin/llvm-strip" "$OUT/test/eglt"
}

cross_file
case "$STEP" in
  all)  sync_sources; build_libdrm; rm -rf "$BMESA"; build_mesa; collect; build_test ;;
  mesa) build_mesa; collect; build_test ;;
  test) build_test ;;
  *) echo "unknown STEP=$STEP"; exit 1 ;;
esac
( cd "$OUT" && find . -type f | sort | xargs ls -l )
