# Shared helpers for the sidecar and the helper commands (bash; sourced, not executed).
# Expects A (=/android), SB (=/android/sidecar), BB (static busybox) and LOGD to be set.

uptime_s() { local u; read -r u _ < /proc/uptime; echo "${u%%.*}"; }

log() {
	echo "$(date '+%T') [$(uptime_s)] $*"
	[ -c /dev/kmsg ] && echo "s2-sidecar: $*" 2>/dev/null > /dev/kmsg   # never create it: Android init mknods /dev/kmsg and dies on EEXIST
	return 0
}

cfg() {  # cfg KEY DEFAULT: value from /android/config (KEY=VALUE lines; the file is never sourced)
	local v
	v=$(sed -n "s/^[[:space:]]*$1=//p" $A/config 2>/dev/null | tail -n 1 | tr -d "\"'")
	echo "${v:-$2}"
}

hard_reboot() {  # never depends on Android: sync, emergency remount ro, reboot(2), sysrq b
	log "HARD REBOOT: $*"
	rm -f $A/reboot-now
	sync
	echo s 2>/dev/null > /proc/sysrq-trigger; sleep 2
	echo u 2>/dev/null > /proc/sysrq-trigger; sleep 1
	"$BB" reboot -f
	sleep 5
	echo b > /proc/sysrq-trigger
}

clean_reboot() {  # ask Android's init (sys.powerctl), fall back to hard_reboot after 45 s
	log "reboot requested: $*"
	sync
	if [ -x /proc/1/root/system/bin/setprop ]; then
		timeout 10 chroot /proc/1/root /system/bin/setprop sys.powerctl reboot,sidecar \
			&& log "sys.powerctl=reboot,sidecar set, waiting up to 45 s"
		sleep 45
	fi
	hard_reboot "Android did not reboot by itself ($*)"
}

moddir() {  # directory with modules.dep for the running kernel
	local d
	for d in $A/modules/$(uname -r) /lib/modules/$(uname -r); do
		[ -f "$d/modules.dep" ] && { echo "$d"; return 0; }
	done
	return 1
}

loadmod() {  # loadmod NAME: insmod NAME and its modules.dep dependencies (not via modprobe:
	         # Ubuntu's kmod would look in /usr/lib/modules, the Android kernel's are in /android)
	local d line f deps x rev="" n
	d=$(moddir) || { log "no modules.dep for $(uname -r)"; return 1; }
	line=$(grep -E "(^|/)$1\.ko:" "$d/modules.dep" | head -n 1)
	[ -n "$line" ] || { log "$1 not in $d/modules.dep"; return 1; }
	f=${line%%:*}; deps=${line#*:}
	for x in $deps; do rev="$x $rev"; done
	for x in $rev $f; do
		n=$(basename "$x" .ko); n=${n//-/_}
		[ -e /sys/module/$n ] && continue
		insmod "$d/$x" && log "insmod $x" || { log "insmod $x FAILED"; return 1; }
	done
}

make_wpa_conf() {  # make_wpa_conf OUT: wpa_supplicant config from /android/wpa_supplicant.conf
	               # if present, else from the NetworkManager Wi-Fi connections (PSK only)
	local out=$1 f ssid psk n=0
	install -m 600 /dev/null "$out"
	if [ -f $A/wpa_supplicant.conf ]; then cat $A/wpa_supplicant.conf > "$out"; return 0; fi
	echo "ctrl_interface=/run/wpa_supplicant" >> "$out"
	for f in /etc/NetworkManager/system-connections/*.nmconnection; do
		[ -f "$f" ] || continue
		grep -q '^type=wifi' "$f" || continue
		ssid=$(sed -n 's/^ssid=//p' "$f" | head -n 1)
		psk=$(sed -n 's/^psk=//p' "$f" | head -n 1)
		[ -n "$ssid" ] || continue
		if [ -n "$psk" ]; then
			if [[ $psk =~ ^[0-9a-fA-F]{64}$ ]]; then
				printf 'network={\n\tssid="%s"\n\tpsk=%s\n\tscan_ssid=1\n}\n' "$ssid" "$psk" >> "$out"
			else
				wpa_passphrase "$ssid" "$psk" | grep -v '^\s*#psk=' | sed 's/^}/\tscan_ssid=1\n}/' >> "$out" || continue
			fi
		else
			printf 'network={\n\tssid="%s"\n\tkey_mgmt=NONE\n}\n' "$ssid" >> "$out"
		fi
		n=$((n + 1))
	done
	[ $n -gt 0 ]
}

android_env() {  # print NUL-separated environment for commands run inside Android
	local p pid="" c
	# bash builtins only: a fork per process made every `a` call cost 2-4 s (and a core) with
	# ~200 processes, and that time sat inside a-bench's measured interval
	for p in /proc/[0-9]*; do
		c=; read -r -d '' c 2>/dev/null < $p/cmdline
		[ "$c" = zygote ] && { pid=${p#/proc/}; break; }
	done
	if [ -z "$pid" ]; then
		for p in /proc/[0-9]*; do
			c=; read -r c 2>/dev/null < $p/comm
			[ "$c" = servicemanager ] && { pid=${p#/proc/}; break; }
		done
	fi
	if [ -n "$pid" ] && [ -r /proc/$pid/environ ]; then
		tr '\0' '\n' < /proc/$pid/environ | grep -E '^[A-Za-z_][A-Za-z0-9_]*=' | grep -v '^PATH=' | tr '\n' '\0'
	else
		printf '%s\0' ANDROID_ROOT=/system ANDROID_DATA=/data ANDROID_STORAGE=/storage \
			ANDROID_ART_ROOT=/apex/com.android.art ANDROID_I18N_ROOT=/apex/com.android.i18n \
			ANDROID_TZDATA_ROOT=/apex/com.android.tzdata ANDROID_ASSETS=/system/app EXTERNAL_STORAGE=/sdcard
	fi
	printf '%s\0' PATH=/product/bin:/apex/com.android.runtime/bin:/apex/com.android.art/bin:/system_ext/bin:/system/bin:/system/xbin:/odm/bin:/vendor/bin:/vendor/xbin \
		HOME=/ TERM="${TERM:-xterm}"
}
