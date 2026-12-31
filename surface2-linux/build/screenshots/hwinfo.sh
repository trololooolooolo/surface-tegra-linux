#!/bin/bash
# SPDX-License-Identifier: MIT
# hwinfo.sh: one screen of hardware facts for the Surface 2 (no serial numbers, no MAC addresses).
export LC_ALL=C
r() { printf '  %-10s %s\n' "$1" "$2"; }
dt() { tr -d '\0' < "/proc/device-tree/$1" 2>/dev/null; }
echo "== $(dt model) =="
r System "$(. /etc/os-release; echo "$PRETTY_NAME"), kernel $(uname -r) $(uname -m)"
r SoC "$(dt compatible | sed 's/nvidia,/ NVIDIA /;s/microsoft,[a-z0-9-]*//' | xargs)"
r CPU "$(nproc) x $(grep -q 'CPU part.*0xc0f' /proc/cpuinfo && echo Cortex-A15 || lscpu | sed -n 's/^Model name: *//p' | head -1) ($(lscpu | sed -n 's/^CPU max MHz: *//p' | cut -d. -f1) MHz max), $(grep -m1 Features /proc/cpuinfo | grep -oE 'neon|vfpv4|idiva|lpae' | xargs)"
r Governor "$(cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor 2>/dev/null), now $(awk '{printf "%d ", $1/1000}' /sys/devices/system/cpu/cpu*/cpufreq/scaling_cur_freq 2>/dev/null)MHz"
r Memory "$(free -m | awk '/^Mem/{print $2" MiB total, "$7" MiB available"}'), swap $(free -m | awk '/^Swap/{print $2}') MiB, CMA $(awk '/CmaTotal/{print $2/1024}' /proc/meminfo) MiB"
r Storage "$(lsblk -dno NAME,SIZE,MODEL 2>/dev/null | grep -v -E 'loop|zram|boot|rpmb' | xargs | sed 's/ mmcblk/, mmcblk/g')"
r Root "$(df -h / | awk 'NR==2{print $2" total, "$4" free ("$1")"}')"
r Display "$(for c in /sys/class/drm/card*-*; do [ "$(cat $c/status)" = connected ] && echo "${c##*/card?-} $(head -1 $c/modes)"; done | xargs)"
r GPU "$(. /opt/grate/env 2>/dev/null; DISPLAY=${DISPLAY:-:0} es2_info 2>/dev/null | sed -n 's/^GL_RENDERER: //p;s/^GL_VERSION: //p' | xargs | sed 's/ OpenGL/, OpenGL/')"
r DRM "$(for d in /sys/bus/platform/drivers/tegra-{dc,dsi,hdmi,gr2d,gr3d}/*.*; do [ -e $d ] && basename $(dirname $d); done 2>/dev/null | sort | uniq -c | awk '{printf "%s%s ", $2, ($1>1?"x"$1:"")}')"
r Wi-Fi "$(basename $(readlink /sys/class/net/mlan0/device/driver 2>/dev/null) 2>/dev/null) $(cat /sys/class/net/mlan0/device/uevent 2>/dev/null | sed -n 's/^SDIO_ID=/SDIO /p'), $(iw dev mlan0 link 2>/dev/null | sed -n 's/.*freq: \([0-9]*\).*/\1 MHz/p;s/.*tx bitrate: \([0-9.]* MBit\/s\).*/\1/p' | xargs | sed 's/ MHz /MHz, /')"
r Bluetooth "$(hciconfig 2>/dev/null | sed -n 's/^\(hci[0-9]\):.*Bus: \([A-Z]*\).*/\1 (\2)/p') $(hciconfig 2>/dev/null | grep -oE 'UP RUNNING|DOWN' | head -1)"
r Sound "$(sed -n 's/^ *[0-9]* \[[^]]*\]: *//p' /proc/asound/cards | xargs)"
r Cameras "$(for v in /sys/bus/i2c/devices/*/name; do n=$(cat $v); case $n in ov5693|ar0330) echo -n "$n ";; esac; done)"
r Input "$(sed -n 's/^N: Name="\(.*\)"/\1/p' /proc/bus/input/devices | sort -u | paste -sd, | sed 's/,/, /g' | fold -s -w 100 | sed '2,$s/^/             /')"
r Battery "$(for b in /sys/class/power_supply/*; do [ "$(cat $b/type)" = Battery ] && echo "$(cat $b/capacity)% $(cat $b/status), $(awk '{printf "%.2f V", $1/1e6}' $b/voltage_now), $(awk '{printf "%.1f Wh full", $1/1e6}' $b/energy_full 2>/dev/null || awk '{printf "%d mAh full", $1/1000}' $b/charge_full 2>/dev/null)"; done)"
r Thermal "$(for z in /sys/class/thermal/thermal_zone*; do echo "$(cat $z/type) $(awk '{printf "%.0f", $1/1000}' $z/temp 2>/dev/null)C"; done | xargs | sed 's/C /C, /g')"
u="$(for d in /sys/bus/usb/devices/[0-9]*-[0-9.]*; do [ -e $d/idVendor ] && echo "$(cat $d/idVendor):$(cat $d/idProduct) $(cat $d/product 2>/dev/null)"; done | paste -sd, | sed 's/,/, /g')"; [ -n "$u" ] && r USB "$u"
