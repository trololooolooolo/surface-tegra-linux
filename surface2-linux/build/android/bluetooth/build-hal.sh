#!/bin/bash
# Builds AOSP's android.hardware.bluetooth@1.1-service.btlinux (HCI user channel HAL) for the
# Waydroid LOS 20 armv7 vendor, with the NDK r26d clang but AOSP 13's own libc++ headers (the
# platform libc++.so in the VNDK apex uses namespace std::__1, the NDK's would be std::__ndk1).
# Sources (android-13.0.0_r83, android.googlesource.com, see ../research/bluetooth.md): src/
#   btlinux/  packages/modules/Bluetooth system/vendor_libs/linux/interface
#   hal-bt/   hardware/interfaces bluetooth/      libhidl/ system/libhidl     libbase/ system/libbase
#   core-*    system/core lib{utils,cutils,system} logging/ system/logging liblog
#   libcxx/ libcxxabi/  external/libcxx{,abi} include/
# HIDL C++ headers are generated with Ubuntu's hidl-gen 10.0.0+r36 (tools/hidl-gen, apt-get download).
# Links against the image's own libs (VNDK v33 apex, LLNDK liblog, android.hardware.bluetooth@1.x).
# Output: out/vendor/bin/hw/android.hardware.bluetooth@1.1-service.btlinux, out/vendor/lib/android.hardware.bluetooth@1.{0,1}.so
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd); S=$HERE/src; O=$HERE/out
NDK=$HERE/../grate/ndk/android-ndk-r26d/toolchains/llvm/prebuilt/linux-x86_64
CXX="$NDK/bin/clang++ --target=armv7a-linux-androideabi33"
SYS=$HERE/../images/waydroid/system-tree/system
VNDK=$SYS/apex/com.android.vndk.current/lib
HG=$HERE/tools/hidl-gen
export LD_LIBRARY_PATH=$HG/usr/lib/x86_64-linux-gnu/android
mkdir -p "$O/gen" "$O/obj" "$O/link" "$O/vendor/bin/hw" "$O/vendor/lib"

# 1. HIDL headers
R=$O/roots; rm -rf "$R"; mkdir -p "$R/hardware/interfaces" "$R/system/libhidl"
cp -r "$S/hal-bt" "$R/hardware/interfaces/bluetooth"; cp -r "$S/libhidl/transport" "$R/system/libhidl/"
touch "$R/hardware/interfaces/current.txt" "$R/system/libhidl/transport/current.txt"
for fq in android.hardware.bluetooth@1.0 android.hardware.bluetooth@1.1 android.hidl.base@1.0 android.hidl.manager@1.0; do
	"$HG/usr/bin/hidl-gen" -o "$O/gen" -L c++-headers -r android.hardware:"$R/hardware/interfaces" \
		-r android.hidl:"$R/system/libhidl/transport" "$fq"
done
# hidl-gen 10 emits non-inline variable template specialisations (duplicate symbols); hidl-gen 13 adds inline
grep -rl 'template<> constexpr' "$O/gen" | xargs sed -i 's/^template<> constexpr /template<> inline constexpr /'

# 2. link stubs: the real libs of the image (only their dynamic symbols matter)
for l in libhidlbase libutils libcutils libbase libc++; do cp "$VNDK/$l.so" "$O/link/"; done
cp "$SYS/lib/liblog.so" "$O/link/"
for v in 1.0 1.1; do cp "$SYS/lib/android.hardware.bluetooth@$v.so" "$O/link/"; cp "$SYS/lib/android.hardware.bluetooth@$v.so" "$O/vendor/lib/"; done

# 3. compile
INC=(-nostdinc++ -isystem "$S/libcxx" -isystem "$S/libcxxabi"
	-I "$O/gen" -I "$S/libhidl/base/include" -I "$S/libhidl/transport/include" -I "$S/libhidl/transport/token/1.0/utils/include"
	-I "$S/core-libutils/include" -I "$S/core-libcutils/include" -I "$S/core-libsystem/include"
	-I "$S/logging/include_vndk" -I "$S/libbase/include" -I "$S/libfmq" -I "$S/libfmq-base" -I "$S/libhwbinder" -I "$S/btlinux")
FL=(-march=armv7-a -mfpu=neon -mfloat-abi=softfp -mthumb -O2 -fPIE -std=gnu++17 -fno-exceptions -fno-rtti -Wno-everything
	-D__ANDROID_VNDK__ -DLOG_TAG='"android.hardware.bluetooth@1.1-btlinux"')
# Packet callbacks into a dead client (com.android.bluetooth killed, e.g. by a system_server restart) return a
# transport error; AOSP leaves those Return<void>s unchecked, so their destructor aborts the HAL. Check them.
mkdir -p "$O/src"; cp "$S/btlinux/"*.cc "$O/src/"
python3 - "$O/src/bluetooth_hci.cc" <<'PY'
import sys, re
p = sys.argv[1]; s = open(p).read()
n = 0
for cb, fn in (("cb", "hciEventReceived"), ("cb", "aclDataReceived"), ("cb", "scoDataReceived"), ("cb_1_1", "isoDataReceived")):
    pat = re.compile(r"%s->%s\(packet\);" % (cb, fn))
    s, k = pat.subn('{ auto r = %s->%s(packet); if (!r.isOk()) ALOGE("%s: client gone"); }' % (cb, fn, fn), s); n += k
assert n == 4, n
open(p, "w").write(s)
PY
for f in hci_packetizer h4_protocol bluetooth_hci service async_fd_watcher; do
	$CXX "${FL[@]}" "${INC[@]}" -c "$O/src/$f.cc" -o "$O/obj/$f.o"
done
B=$O/vendor/bin/hw/android.hardware.bluetooth@1.1-service.btlinux
$CXX --target=armv7a-linux-androideabi33 -pie -nostdlib++ -Wl,--no-undefined -Wl,-z,relro -Wl,-z,now -Wl,--hash-style=both \
	"$O"/obj/*.o -L "$O/link" "$O/link/android.hardware.bluetooth@1.0.so" "$O/link/android.hardware.bluetooth@1.1.so" \
	-lhidlbase -lutils -lcutils -lbase -llog -lc++ -o "$B"
"$NDK/bin/llvm-strip" "$B"
"$NDK/bin/llvm-readelf" -d "$B" | grep NEEDED
"$NDK/bin/llvm-readelf" -A "$B" | grep -E "Tag_CPU_arch|Tag_CPU_name" || true
sha256sum "$B" "$O"/vendor/lib/*.so
