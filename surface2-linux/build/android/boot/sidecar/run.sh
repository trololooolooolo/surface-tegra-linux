#!/bin/bash
# Surface 2 Android sidecar. Started by the initramfs just before switch_root, runs in a chroot of
# the Ubuntu rootfs (/mnt_extra/host as seen from Android) while Android's init is PID 1.
# Jobs: watchdog reboot, logs (dmesg, logcat, status), Wi-Fi + DHCP + sshd on port 2222,
# keep an "ip rule ... lookup main" in front of netd's policy rules, sound server for Android
# (audio.sh). Nothing here depends on Android working.
# Usage: run.sh <boot-id>     (S2_DRYRUN=1: test mode, see README.md)
set -u
ID=${1:?boot id}
A=/android; SB=$A/sidecar; BB=$SB/bin/busybox; LOGD=$A/logs/$ID; R=/proc/1/root
DRY=${S2_DRYRUN:-0}
export PATH=$SB/bin:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin LANG=C.UTF-8
mkdir -p "$LOGD" /run/sidecar
exec >> "$LOGD/sidecar.log" 2>&1
echo -1000 2>/dev/null > /proc/self/oom_score_adj   # inherited by every job below
. $SB/lib.sh
. $SB/audio.sh

log "sidecar start, boot $ID, dry=$DRY, pid $$"
rm -f $A/reboot-now
echo $$ > /run/sidecar/pid
echo "$LOGD" > /run/sidecar/logd

# ------------------------------------------------------------------ watchdog
watchdog() {
	local max t warned=0
	while :; do
		[ -e $A/reboot-now ] && hard_reboot "/android/reboot-now present"
		max=$(cfg MAX_MINUTES 12); case "$max" in ''|*[!0-9]*) max=12;; esac
		t=$(uptime_s)
		if [ -e $A/stay ]; then
			[ $warned = 1 ] || { log "watchdog: /android/stay present, no automatic reboot"; warned=1; }
		elif [ "$t" -ge $((max * 60)) ]; then
			clean_reboot "watchdog: ${max} min elapsed (create /android/stay to keep Android running)"
		else warned=0; fi
		sleep 5
	done
}

# ------------------------------------------------------------------ logs
log_dmesg() {
	while :; do
		# /dev/kmsg appears once Android's first stage has mknod'ed it; -w dumps the whole buffer
		if [ -c /dev/kmsg ]; then dmesg -w -T >> "$LOGD/dmesg.log" 2>&1; log "dmesg exited rc=$?"; fi
		sleep 2
	done
}
log_logcat() {
	while :; do
		if [ -x $R/system/bin/logcat ] && [ -S $R/dev/socket/logdr ]; then
			# capped: a crash loop can produce >100 MB of logcat per minute
			chroot $R /system/bin/logcat -b all -v threadtime 2>&1 | head -c 262144000 >> "$LOGD/logcat.log"
			[ "$(stat -c %s "$LOGD/logcat.log" 2>/dev/null || echo 0)" -ge 262144000 ] && { log "logcat.log reached 250 MB, logging stopped"; return 0; }
			log "logcat exited rc=$?"
		fi
		sleep 5
	done
}
status() {
	local n=0 bc
	while :; do
		{
			echo "=== $(date '+%F %T') uptime $(uptime_s)s load $(cat /proc/loadavg)"
			grep -E '^(MemTotal|MemFree|MemAvailable|Buffers|Cached|SwapTotal|SwapFree|Shmem|CmaTotal|CmaFree):' /proc/meminfo | tr -s ' ' | tr '\n' ' '; echo
			ps -eo pid,ppid,uid,rss,stat,etimes,args --sort=-rss | cut -c1-160 | head -n 60
			if [ -x $R/system/bin/getprop ]; then
				timeout 5 chroot $R /system/bin/getprop 2>&1 | grep -E 'init\.svc\.|boot_completed|bootanim|sys\.powerctl|ro\.hardware|gralloc|hwc|egl'
			fi
			ip -br addr 2>&1; ip rule 2>&1 | head -n 8; ip route 2>&1 | head -n 5
		} >> "$LOGD/status.log" 2>&1
		n=$((n + 1))
		if [ -x $R/system/bin/getprop ] && [ $((n % 4)) = 1 ]; then
			timeout 10 chroot $R /system/bin/getprop > "$LOGD/getprop.txt" 2>&1
		fi
		if [ -x $R/system/bin/getprop ]; then
			bc=$(timeout 5 chroot $R /system/bin/getprop sys.boot_completed 2>/dev/null)
			[ "$bc" = 1 ] && [ ! -e /run/sidecar/booted ] && { touch /run/sidecar/booted; log "Android sys.boot_completed=1 at $(uptime_s)s"; tune_android & }
		fi
		sleep 30
	done
}
syncer() { while :; do sleep 10; sync; done; }

# Settings for CPU-only rendering, applied once per boot after boot_completed (they live in /data, so
# a wiped /data gets them again). Transitions are composed by SurfaceFlinger on llvmpipe (~60 ms a
# frame), so window/transition animations are off; error dialogs are hidden because System UI can miss
# its start-up deadline; the cached-app freezer stays off (see kernel/patches/binder_pending_frozen_compat.py).
# The screen must never turn off: the panel stays black after a second enable.
# /android/no-tune skips this.
tune_android() {
	[ -e $A/no-tune ] && return
	timeout 60 chroot $R /system/bin/sh -c 'settings put global window_animation_scale 0; settings put global transition_animation_scale 0; settings put global animator_duration_scale 0; settings put global hide_error_dialogs 1; settings put global cached_apps_freezer disabled; settings put system screen_off_timeout 2147483647; svc power stayon true' >/dev/null 2>&1
	# CPU at full speed: with schedutil the first frames of every gesture are drawn at a low frequency
	[ -e $A/no-performance ] || for c in /sys/devices/system/cpu/cpufreq/policy*; do echo performance > $c/scaling_governor; done 2>/dev/null
	grep -q debugfs /proc/mounts || mount -t debugfs debugfs /sys/kernel/debug 2>/dev/null
	log "tune_android done rc=$?"
	# Bluetooth.apk is overlaid after the first boot, so the default grants never gave it its runtime permissions;
	# without BLUETOOTH_CONNECT every profile service refuses to start ("GattService: Permission denied!") and
	# enabling Bluetooth times out in BLE_TURNING_ON. Granting is idempotent and stored in /data.
	[ -e $A/no-bt ] || timeout 60 chroot $R /system/bin/sh -c 'for p in CONNECT SCAN ADVERTISE; do pm grant com.android.bluetooth android.permission.BLUETOOTH_$p; done' >/dev/null 2>&1 \
		&& log "bt: runtime permissions granted to com.android.bluetooth"
}

# ------------------------------------------------------------------ network
wait_android() {  # wait until PID 1 is Android's init (switch_root done), max $1 s
	local i=0
	while [ ! -e $R/system/bin/init ] && [ $i -lt "$1" ]; do sleep 1; i=$((i + 1)); done
	[ -e $R/system/bin/init ]
}
network() {
	wait_android 120 || log "WARN: PID 1 is still not Android's init after 120 s, starting network anyway"
	log "PID 1 root has /system/bin/init (uptime $(uptime_s)s)"
	# firmware is read by the kernel relative to PID 1's root: /mnt_extra/host = this chroot
	echo -n /mnt_extra/host/usr/lib/firmware > /sys/module/firmware_class/parameters/path \
		&& log "firmware_class.path=$(cat /sys/module/firmware_class/parameters/path)"
	if [ -e /sys/module/mwifiex_sdio ]; then log "mwifiex_sdio already loaded, not touching it"
	elif [ -e /run/sidecar/mwifiex.tried ]; then log "mwifiex_sdio load already attempted once, not retrying"
	else touch /run/sidecar/mwifiex.tried; loadmod mwifiex_sdio || log "ERROR: mwifiex_sdio did not load"; fi
	local i=0
	while [ ! -e /sys/class/net/mlan0 ] && [ $i -lt 60 ]; do sleep 1; i=$((i + 1)); done
	[ -e /sys/class/net/mlan0 ] || { log "ERROR: no mlan0 after 60 s, network disabled"; return 1; }
	log "mlan0 present"
	ip link set mlan0 up; iw dev mlan0 set power_save off && log "mlan0 power_save off"
	make_wpa_conf /run/sidecar/wpa.conf || { log "ERROR: no Wi-Fi credentials"; return 1; }
	wpa_supplicant -B -i mlan0 -D nl80211 -c /run/sidecar/wpa.conf -P /run/sidecar/wpa.pid \
		-f "$LOGD/wpa_supplicant.log" && log "wpa_supplicant started"
	( while :; do "$BB" udhcpc -f -i mlan0 -s $SB/udhcpc.script -x hostname:surface2 -t 10 -T 3 -A 10 \
		>> "$LOGD/udhcpc.log" 2>&1; log "udhcpc exited rc=$?"; sleep 5; done ) &
	i=0; while ! ip -4 addr show mlan0 | grep -q inet && [ $i -lt 60 ]; do sleep 1; i=$((i + 1)); done
	log "mlan0: $(ip -br -4 addr show mlan0)"
	if [ -e /android/no-ssh ]; then log "/android/no-ssh: sshd not started (no remote access to the sidecar)"; else sshd_loop & fi
	android_net &
	zram_swap
	rule_keeper &
}
# Android has no Wi-Fi HAL here; the sidecar owns mlan0. Android only needs to believe it is online:
# a veth pair whose Android end is called eth0 (EthernetTracker takes eth\d), with dnsmasq on the
# other end handing out an address and itself as DNS. Real traffic leaves through the main table
# (rule 100, kept by rule_keeper) and mlan0. Skipped when /android/no-net exists.
android_net() {
	[ -e $A/no-net ] && { log "android_net: /android/no-net present, skipped"; return 0; }
	command -v dnsmasq >/dev/null || { log "android_net: no dnsmasq in the Ubuntu rootfs"; return 1; }
	local up; up=$(sed -n 's/^nameserver //p' /run/systemd/resolve/stub-resolv.conf 2>/dev/null | head -n 1)
	ip link show eth0 >/dev/null 2>&1 || ip link add eth0 type veth peer name s2eth || { log "android_net: veth failed"; return 1; }
	ip addr replace 10.0.9.1/24 dev s2eth; ip link set s2eth up
	dnsmasq --conf-file=/dev/null --pid-file=/run/sidecar/dnsmasq.pid --interface=s2eth --bind-interfaces \
		--except-interface=lo --dhcp-range=10.0.9.2,10.0.9.2,255.255.255.0,12h --dhcp-option=3,10.0.9.1 \
		--dhcp-option=6,10.0.9.1 --server="${up:-1.1.1.1}" --no-resolv \
		--dhcp-leasefile=/run/sidecar/dnsmasq.leases --log-facility="$LOGD/dnsmasq.log" \
		&& log "android_net: eth0 <-> s2eth 10.0.9.1, dnsmasq upstream ${up:-1.1.1.1}"
}

# 2 GB of RAM and Google services: without swap the page cache thrashes (memory pressure "some" 75 %,
# load 20). Compressed swap in RAM, 1.5 GB (about 2.7:1 in practice). Skipped by /android/no-zram.
zram_swap() {
	[ -e $A/no-zram ] && return 0
	[ -e /sys/block/zram0/disksize ] || { log "zram_swap: no zram0"; return 1; }
	[ "$(cat /sys/block/zram0/disksize)" = 0 ] || return 0
	echo $((1536 * 1024 * 1024)) > /sys/block/zram0/disksize && mkswap /dev/zram0 > /dev/null \
		&& swapon -p 10 /dev/zram0 && log "zram_swap: 1536 MiB on"
	echo 100 > /proc/sys/vm/swappiness; echo 0 > /proc/sys/vm/page-cluster
}

sshd_loop() {
	mkdir -p /run/sshd; chmod 0755 /run/sshd
	while :; do
		log "starting sshd on port 2222"
		/usr/sbin/sshd -D -e -p 2222 -o UsePAM=no -o PrintLastLog=no -o PidFile=/run/sidecar/sshd.pid \
			-o "SetEnv=PATH=$SB/bin:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin" \
			>> "$LOGD/sshd.log" 2>&1
		log "sshd exited rc=$?"; sleep 5
	done
}
rule_keeper() {  # netd's RouteController ends with "32000: unreachable"; keep main table first
	while :; do
		ip rule show 2>/dev/null | grep -q '^100:.*lookup main' || { ip rule add pref 100 lookup main && log "added ip rule 100 lookup main"; }
		ip -6 rule show 2>/dev/null | grep -q '^100:.*lookup main' || ip -6 rule add pref 100 lookup main 2>/dev/null
		# the default route disappears after Android's netd starts; put it back
		[ -s /run/sidecar/gw ] && ! ip route show default | grep -q mlan0 && ip route replace default via "$(cat /run/sidecar/gw)" dev mlan0 && log "restored default route"
		iw dev mlan0 get power_save 2>/dev/null | grep -q ': on' && iw dev mlan0 set power_save off
		sleep 10
	done
}

# ------------------------------------------------------------------ bluetooth
# The 88W8797's Bluetooth side sits on UART-D (/dev/ttyTHS1, 3 Mbaud, RTS/CTS) and exists only with the
# Windows RT p215 combo firmware that mwifiex already loads (same as Ubuntu's surface2-bt.service: power
# lines PK4 + PK2 high, 2 s, hciattach; btattach times out on HCI Reset). The kernel's hci0 stays DOWN
# (auto-off, no bluetoothd here): Android's HAL (vendor btlinux) takes it over the HCI user channel and
# switches the rfkill "hci0" state, hence that file goes to uid/gid bluetooth (1002). /android/no-bt skips it.
android_bt() {
	[ -e $A/no-bt ] && { log "android_bt: /android/no-bt present, skipped"; return 0; }
	local i=0 n=0 r
	while [ ! -e /sys/class/net/mlan0 ] && [ $i -lt 120 ]; do sleep 1; i=$((i + 1)); done
	[ -e /dev/ttyTHS1 ] || { log "android_bt: no /dev/ttyTHS1"; return 1; }
	dmesg | grep -q 'mwifiex.*14\.62\.17\.p215' || { log "android_bt: Wi-Fi firmware without UART Bluetooth (no p215 in dmesg)"; return 1; }
	gpioset -z -c gpiochip0 84=1 82=1 || { log "android_bt: gpioset PK4/PK2 failed"; return 1; }
	sleep 2
	while [ $n -lt 5 ]; do
		n=$((n + 1))
		hciattach -n -s 3000000 /dev/ttyTHS1 any 3000000 flow >> "$LOGD/hciattach.log" 2>&1 &
		local pid=$!
		i=0; while [ ! -e /sys/class/bluetooth/hci0 ] && [ $i -lt 15 ] && kill -0 $pid 2>/dev/null; do sleep 1; i=$((i + 1)); done
		if [ -e /sys/class/bluetooth/hci0 ]; then
			for r in /sys/class/rfkill/rfkill*; do
				[ "$(cat $r/type 2>/dev/null)" = bluetooth ] && chown 1002:1002 $r/state && chmod 0664 $r/state
			done
			log "android_bt: hci0 up ($(hciconfig hci0 2>/dev/null | grep -o "BD Address: [0-9A-F:]*")), hciattach pid $pid, attempt $n"
		else log "android_bt: no hci0 after attempt $n"; fi
		wait $pid; log "android_bt: hciattach exited rc=$?"; sleep 5
	done
	log "android_bt: giving up after $n attempts"
}

# Idle blanking: only the backlight goes off (the panel cannot be re-enabled, see boot/README.md). After
# BLANK_SEC seconds (in /android/config, default 300) without touch or buttons, unless a window keeps the screen
# on (video); a touch or button wakes, the power button blanks at once (overlay keylayout GPIO_Buttons.kl
# hides that key from Android). /android/no-blank skips it. Log: blank.log.
android_blank() {
	[ -e $A/no-blank ] && { log "android_blank: /android/no-blank present, skipped"; return 0; }
	local s; s=$(cfg BLANK_SEC 300); case "$s" in ''|*[!0-9]*) s=300;; esac
	while [ ! -e /run/sidecar/booted ]; do sleep 5; done
	log "android_blank: backlight off after $s s idle"
	exec /android/sidecar/bin/s2blank --idle "$s" --power-key --busy-cmd /android/sidecar/bin/a-blank-busy --log "$LOGD/blank.log"
}

# ------------------------------------------------------------------ cameras
# Rear OV5693 (CSI-A) and front AR0330 (CSI-B) on I2C3 feed the staging tegra-video VI/CSI (built in).
# The sensor drivers are modules and Android has no module loader: insmod them here (I2C + camera
# regulators/GPIOs only, nothing on the SDIO/Wi-Fi path). They give raw 10-bit Bayer only (/dev/video1
# rear, /dev/video2 front), and Android 13's external camera HAL takes MJPEG only, so s2cam
# (../../camera/s2cam.c) converts each sensor into an MJPEG v4l2loopback node: /dev/video10 rear,
# /dev/video11 front. It holds the VI's contiguous buffers from boot on (later in a session CMA
# allocations of that size fail) and streams a sensor only while a client has its node open.
# The camera provider is restarted once both bridges have set their format (it skips devices that
# have none when they appear). /android/no-camera skips all of it; /android/camera-test additionally
# stores a few raw frames per sensor in the log directory (before s2cam takes the sensors).
android_camera() {
	[ -e $A/no-camera ] && { log "android_camera: /android/no-camera present, skipped"; return 0; }
	loadmod ov5693 || log "android_camera: ov5693 not loaded"
	loadmod ar0330 || log "android_camera: ar0330 not loaded"
	local v n rear="" front="" lb=$SB/modules/v4l2loopback.ko
	sleep 2
	for v in /sys/class/video4linux/video*; do
		n=$(cat $v/name 2>/dev/null)
		case "$n" in *vi-output-0) rear=/dev/${v##*/};; *vi-output-1) front=/dev/${v##*/};; esac
	done
	log "android_camera: rear=${rear:-none} front=${front:-none}"
	if [ -e $A/camera-test ]; then
		[ -n "$rear" ] && cam_test rear $rear 1296 972 BG10
		[ -n "$front" ] && cam_test front $front 1160 772 BA10
	fi
	# Cameras are offered to Android by default on the GPU variant (PROPS=*.grate): grate patch 0015 samples the
	# YV12 preview buffers and the patched minigbm (grate/gralloc/) describes their planes. With llvmpipe (vendor
	# Mesa 26) a preview is untested since the minigbm fix and crashed SurfaceFlinger before it, so there the
	# bridge stays opt-in (/android/camera-on). /android/no-camera (above) switches everything off. research/camera.md.
	case "$(cfg PROPS waydroid.prop)" in
	*.grate) log "android_camera: GPU variant, cameras offered to Android";;
	*) [ -e $A/camera-on ] || { log "android_camera: llvmpipe variant and no /android/camera-on, cameras not offered to Android"; return 0; };;
	esac
	[ -f $lb ] || { log "android_camera: no $lb, no Android cameras"; return 1; }
	[ -e /sys/module/v4l2loopback ] || insmod $lb devices=2 video_nr=10,11 exclusive_caps=1,1 max_buffers=4 \
		card_label="Surface 2 rear camera","Surface 2 front camera" && log "android_camera: v4l2loopback loaded" \
		|| { log "android_camera: v4l2loopback insmod failed"; return 1; }
	[ -n "$rear" ] && cam_bridge rear $rear /dev/video10 -w 1296 -h 972 -b BGGR -W 640 -H 480 -r -m &   # -r -m together = top/bottom flip only (user-verified orientation)
	[ -n "$front" ] && cam_bridge front $front /dev/video11 -w 1160 -h 772 -b GRBG -W 576 -H 384 -m &   # -m: left/right swapped (user report)
	# the provider must see the MJPEG format: restart it once Android's init runs and the bridges are up
	wait_android 120; local i=0
	while [ $i -lt 120 ] && ! grep -q 'held; output' $LOGD/s2cam-*.log 2>/dev/null; do sleep 1; i=$((i + 1)); done
	sleep 3
	i=0; while [ $i -lt 120 ] && [ "$(timeout 5 chroot $R /system/bin/getprop init.svc.vendor.camera-provider-2-7-ext 2>/dev/null)" != running ]; do sleep 2; i=$((i + 2)); done
	timeout 10 chroot $R /system/bin/setprop ctl.restart vendor.camera-provider-2-7-ext \
		&& log "android_camera: camera provider restarted"
}
cam_bridge() {  # cam_bridge NAME SENSOR_NODE LOOPBACK_NODE s2cam-options...: waits for both nodes, restarts s2cam
	local name=$1 in=$2 out=$3 i=0 k=0; shift 3
	while { [ ! -c $in ] || [ ! -c $out ]; } && [ $i -lt 90 ]; do sleep 1; i=$((i + 1)); done
	while [ $k -lt 20 ]; do
		k=$((k + 1))
		$SB/bin/s2cam -i $in -o $out "$@" >> $LOGD/s2cam-$name.log 2>&1
		log "android_camera: s2cam $name exited rc=$? (run $k)"; sleep 5
	done
}
cam_test() {  # cam_test NAME NODE W H FOURCC; the node is Android's (ueventd's coldboot, a few s after
	# switch_root): the sidecar must not create anything in /dev, and its own tmpfs mounts are nodev
	local d=$2 o=$LOGD/cam-$1-$3x$4.raw i=0
	while [ ! -c $d ] && [ $i -lt 60 ]; do sleep 1; i=$((i + 1)); done
	{ echo "== $1 $3x$4 $5 ($d)"; v4l2-ctl -d $d --set-fmt-video=width=$3,height=$4,pixelformat=$5 && v4l2-ctl -d $d --get-fmt-video
	  timeout 20 v4l2-ctl -d $d --stream-mmap=3 --stream-count=6 --stream-to=$o; echo "rc=$?"; } >> $LOGD/camera.log 2>&1
	log "android_camera: test $1 $3x$4 -> $(stat -c %s $o 2>/dev/null || echo 0) bytes"
}

# ------------------------------------------------------------------ never suspend
# Android's SystemSuspend writes "mem" to /sys/power/state after the screen times out. Resume is
# untested on this board and would also freeze the watchdog, so: hold a kernel wakelock (suspend
# attempts that use wakeup_count abort) and make the state file read-only in Android's view.
no_suspend() {
	echo s2-sidecar > /sys/power/wake_lock 2>/dev/null && log "wake_lock s2-sidecar held"
	wait_android 120 || return 0
	local t=$R/sys/power/state
	: > /run/sidecar/empty
	mount --bind /run/sidecar/empty $t && mount -o remount,bind,ro $t \
		&& log "/sys/power/state masked in Android's root" || log "WARN: could not mask /sys/power/state"
	mount --bind /run/sidecar/empty /sys/power/state 2>/dev/null && mount -o remount,bind,ro /sys/power/state 2>/dev/null
}

# ------------------------------------------------------------------ kernel memory watch
# Once a minute: unreclaimable slab and the kmalloc-128 cache (a camera-time leak of ~600 MB in
# kmalloc-128 OOM-killed boot 49) -> $LOGD/slab.log, so a growing kernel leak is visible before the OOM.
slab_watch() {
	while :; do
		su=$(sed -n 's/^SUnreclaim: *\([0-9]*\).*/\1/p' /proc/meminfo)
		k=$(awk '$1 == "kmalloc-128" { print $2, $3; exit }' /proc/slabinfo 2>/dev/null)
		echo "$(date +%H:%M:%S) SUnreclaim_kB=$su kmalloc128_active_total=${k:-?}" >> "$LOGD/slab.log"
		sleep 60
	done
}

# ------------------------------------------------------------------ main
if [ "$DRY" = 1 ]; then
	log "TEST MODE: no watchdog reboot, no Wi-Fi/sshd; checking helpers and log jobs for 20 s"
	for t in dmesg chroot timeout ip iw wpa_supplicant wpa_passphrase /usr/sbin/sshd insmod setsid "$BB" \
		pipewire wireplumber pipewire-pulse alsactl amixer; do
		command -v "$t" > /dev/null && log "have $t" || log "MISSING $t"
	done
	"$BB" udhcpc --help > /dev/null 2>&1; log "busybox udhcpc rc=$? (1 = help printed)"
	make_wpa_conf /run/sidecar/wpa.conf && log "wpa conf generated: $(grep -c . /run/sidecar/wpa.conf) lines, ssid $(sed -n 's/^\s*ssid=//p' /run/sidecar/wpa.conf)"
	log "cfg MAX_MINUTES=$(cfg MAX_MINUTES 12) mods for $(uname -r): $(moddir || echo none)"
	log_dmesg & status &
	sleep 20
	log "TEST MODE done"; touch "$LOGD/sidecar.test-done"; kill 0
	exit 0
fi
watchdog &
slab_watch &
no_suspend &
log_dmesg &
syncer &
status &
( wait_android 120; log_logcat ) &
network &
( wait_android 120; android_bt ) &
android_camera &
android_blank &
# sound: independent of Wi-Fi (audioserver opens the HAL ~7 s after Android's init starts); waits for
# Android's init itself and touches neither /dev/kmsg nor the network. /android/no-audio skips it.
android_audio &
wait
