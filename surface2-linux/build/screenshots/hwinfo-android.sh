#!/bin/bash
# SPDX-License-Identifier: MIT
# hwinfo-android.sh: the Android side of hwinfo.sh. Run as root in the sidecar (ssh port 2222) while
# Android is up; values come from Android's own properties and services. No serials, no addresses.
export LC_ALL=C
A=/android/sidecar/bin/a
g() { $A "getprop $1" </dev/null 2>/dev/null; }
r() { printf '  %-10s %s\n' "$1" "$2"; }
sf=$($A "dumpsys SurfaceFlinger" </dev/null 2>/dev/null)
cam=$($A "dumpsys media.camera" </dev/null 2>/dev/null)
echo "== $(tr -d '\0' < /proc/device-tree/model) running Android (booted next to Ubuntu) =="
r Android "$(g ro.build.version.release) (SDK $(g ro.build.version.sdk)), LineageOS $(g ro.lineage.version), $(g ro.build.type)"
r Device "$(g ro.product.model), ABI $(g ro.product.cpu.abilist)"
r Kernel "$(uname -r) $(uname -m)"
r CPU "$(nproc) x $(grep -q 'CPU part.*0xc0f' /proc/cpuinfo && echo Cortex-A15), governor $(cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor)"
r Memory "$(free -m | awk '/^Mem/{print $2" MiB total, "$7" MiB available"}'), zram swap $(free -m | awk '/^Swap/{print $2" MiB ("$3" used)"}')"
r Display "$($A "wm size" </dev/null | sed 's/.*: //'), density $($A "wm density" </dev/null | sed 's/.*: //'), $(echo "$sf" | sed -n 's/.*refresh-rate *: *//p' | head -1)"
r GPU "$(echo "$sf" | sed -n 's/^GLES: //p' | head -1) (ro.hardware.egl=$(g ro.hardware.egl))"
r Composer "$(g ro.hardware.hwcomposer) / gralloc $(g ro.hardware.gralloc)"
r Audio "HAL $(g ro.hardware.audio.primary) -> PipeWire in the sidecar"
r Cameras "$(echo "$cam" | sed -n 's/.*Number of camera devices: *//p' | head -1) (external-camera HAL over v4l2loopback)"
r Bluetooth "$([ "$($A "settings get global bluetooth_on" </dev/null)" = 1 ] && echo on || echo off) (btlinux HAL, hciattach in the sidecar)"
r Network "$($A "ip -br link show eth0" </dev/null | awk '{print $1" "$2}') (veth to the sidecar, which holds Wi-Fi)"
r DRM "Widevine $($A "ls /vendor/bin/hw" </dev/null | grep -q widevine && echo L3 HAL present || echo absent)"
r SELinux "$($A getenforce </dev/null)"
r Uptime "$(uptime -p | sed 's/^up //'), boot completed: $(g sys.boot_completed)"
