# Sound for native Android; sourced by run.sh and bin/a-audio (bash, functions only).
# Expects A, SB, R (=/proc/1/root), LOGD and lib.sh (log, cfg) plus wait_android from run.sh.
#
# Android's HAL is Waydroid's audio.primary.waydroid.so (ro.hardware.audio.primary=waydroid): it
# opens alsa-lib's "pulse" PCM, i.e. libpulse, with PULSE_RUNTIME_PATH=waydroid.pulse_runtime_path
# (/run/user/1000/pulse). The sidecar serves that socket with Ubuntu's PipeWire 1.6 (pipewire +
# wireplumber + pipewire-pulse, config in $SB/audio/), which plays to hw:0,0 (tegra-wm8962).
# Android's /run is a tmpfs the sidecar reaches as $R/run. Off-switch: /android/no-audio (the HAL then
# finds no server; audioserver keeps running, Android is silent).
AUD_RUN=/run/sidecar/audio              # XDG_RUNTIME_DIR of the sidecar's PipeWire (sidecar tmpfs)
AUD_PULSE=/run/user/1000/pulse          # as seen by Android; keep = waydroid.pulse_runtime_path
AUD_CARD=0
declare -F wait_android > /dev/null || wait_android() {  # same as run.sh's (for bin/a-audio)
	local i=0
	while [ ! -e $R/system/bin/init ] && [ $i -lt "$1" ]; do sleep 1; i=$((i + 1)); done
	[ -e $R/system/bin/init ]
}

audio_env() {  # environment for pipewire, wireplumber, pipewire-pulse and their clients
	export XDG_RUNTIME_DIR=$AUD_RUN PIPEWIRE_RUNTIME_DIR=$AUD_RUN XDG_CONFIG_HOME=$SB/audio \
		XDG_STATE_HOME=$AUD_RUN/state XDG_DATA_HOME=$AUD_RUN/data HOME=$AUD_RUN \
		PULSE_SERVER=unix:$R$AUD_PULSE/native PULSE_RUNTIME_PATH=$AUD_RUN/pulse
	unset DBUS_SESSION_BUS_ADDRESS DBUS_SYSTEM_BUS_ADDRESS
}

hal_owner() {  # uid:gid of Android's audio HAL process (libpulse wants to own its runtime dir)
	local p c
	for p in /proc/[0-9]*; do
		c=$(tr -d '\0' 2>/dev/null < $p/cmdline)
		case "$c" in */android.hardware.audio.service*)
			awk '/^Uid:/{u=$2} /^Gid:/{g=$2} END{print u ":" g}' $p/status 2>/dev/null; return 0;;
		esac
	done
	echo 1000:1041   # what it is in this image (vendor.audio-hal: uid system, gid audioserver)
}

audio_dir() {  # $R$AUD_PULSE: owned by the HAL's uid:gid, 0700 (libpulse fchowns/fchmods it otherwise and fails)
	local o=${1:-$(hal_owner)} d=$R$AUD_PULSE
	mkdir -p "$d" || return 1
	chmod 0755 $R/run/user 2>/dev/null
	chown "$o" "${d%/*}" "$d" && chmod 0700 "${d%/*}" "$d"
}

amx() { amixer -q -c $AUD_CARD cset name="$1" "$2" 2>/dev/null || log "audio: amixer '$1' $2 failed"; }

audio_route() {  # speaker or headphones, from the codec's jack detection ('Headphone Jack')
	if [ "$(amixer -c $AUD_CARD cget iface=CARD,name='Headphone Jack' 2>/dev/null | sed -n 's/.*: values=//p')" = on ]; then
		amx 'Speaker Switch' off,off; amx 'Int Spk Switch' off; amx 'Speakers Switch' off
		amx 'Headphone Volume' "$(cfg AUDIO_HEADPHONE 115)"; amx 'Headphone Switch' on,on; amx 'Headphones Switch' on
		echo headphones
	else
		amx 'Headphone Switch' off,off; amx 'Headphones Switch' off
		amx 'Speaker Volume' "$(cfg AUDIO_SPEAKER 127)"; amx 'Speaker Switch' on,on; amx 'Int Spk Switch' on; amx 'Speakers Switch' on
		echo speaker
	fi
}

# Mixer: Ubuntu's own saved state first (alsa-restore.service writes it at every Ubuntu shutdown;
# Ubuntu has no UCM for this card, PipeWire's ACP sets the speaker path there), then fixed levels:
# digital playback 0 dB (96) because Android scales every stream itself, speaker +6 dB (127, Ubuntu's
# value), headphones -6 dB (115). Microphones: the two internal mics are digital (DMIC); Ubuntu's state
# has 'Input Mode' Analog, which records digital zero. Digital + capture +12 dB (112).
# /android/config: AUDIO_DIGITAL, AUDIO_SPEAKER, AUDIO_HEADPHONE, AUDIO_CAPTURE, AUDIO_INPUT_MODE.
audio_mixer() {
	local st=/var/lib/alsa/asound.state
	if [ -f $st ]; then alsactl -I -U -f $st restore $AUD_CARD 2>/dev/null; log "audio: alsactl restore of $st rc=$?"
	else log "audio: no $st, using kernel mixer defaults"; fi
	amx 'Digital Playback Volume' "$(cfg AUDIO_DIGITAL 96)"
	amx 'SPKOUTL PGA' DAC; amx 'SPKOUTR PGA' DAC; amx 'HPOUTL PGA' DAC; amx 'HPOUTR PGA' DAC
	amx 'Input Mode' "$(cfg AUDIO_INPUT_MODE Digital)"; amx 'Digital Capture Volume' "$(cfg AUDIO_CAPTURE 112)"
	amx 'Capture Switch' on,on
	log "audio: route $(audio_route)"
}

audio_on() { [ ! -e $A/no-audio ] && [ ! -e $AUD_RUN/stop ]; }

audio_daemon() {  # audio_daemon NAME CMD...: restart loop
	local n=$1 rc; shift
	while audio_on; do
		# umask 0: the pulse socket must be writable for the HAL's uid (its directory is 0700, HAL-owned)
		( umask 0000; exec "$@" ) >> "$LOGD/audio-$n.log" 2>&1
		rc=$?
		# pipewire-pulse does not exit when the core goes away: restart both clients with a new core
		[ "$n" = pipewire ] && pkill -x wireplumber; [ "$n" = pipewire ] && pkill -x pipewire-pulse
		log "audio: $n exited rc=$rc"; sleep 3
	done
}

audio_keeper() {  # follow the headphone jack; keep the socket dir owned by the HAL's uid
	local last="" now o
	while audio_on; do
		now=$(amixer -c $AUD_CARD cget iface=CARD,name='Headphone Jack' 2>/dev/null | sed -n 's/.*: values=//p')
		[ -n "$last" ] && [ "$now" != "$last" ] && log "audio: jack $now, route $(audio_route)"
		last=$now
		o=$(hal_owner); [ "$(stat -c %u:%g $R$AUD_PULSE 2>/dev/null)" = "$o" ] || { audio_dir "$o" && log "audio: $AUD_PULSE chowned to $o"; }
		[ -S $R$AUD_PULSE/native ] && case "$(stat -c %a $R$AUD_PULSE/native)" in 666|777) ;; *) chmod 0666 $R$AUD_PULSE/native;; esac
		sleep 2
	done
	log "audio: keeper stopped"
}

audio_running() { [ -s $AUD_RUN/pid ] && kill -0 "$(cat $AUD_RUN/pid)" 2>/dev/null; }

android_audio() {
	[ -e $A/no-audio ] && { log "android_audio: /android/no-audio present, skipped (null HAL selected by init.android)"; return 0; }
	[ -e /proc/asound/card$AUD_CARD ] || { log "android_audio: no ALSA card $AUD_CARD"; return 1; }
	command -v pipewire-pulse >/dev/null && command -v wireplumber >/dev/null \
		|| { log "android_audio: pipewire-pulse/wireplumber missing in the Ubuntu rootfs"; return 1; }
	wait_android 120 || { log "android_audio: Android's init not up after 120 s"; return 1; }
	mkdir -p $AUD_RUN && chmod 0700 $AUD_RUN && rm -f $AUD_RUN/stop
	echo $BASHPID > $AUD_RUN/pid
	audio_env
	audio_mixer
	audio_dir || { log "android_audio: cannot create $R$AUD_PULSE"; return 1; }
	log "android_audio: socket dir $AUD_PULSE owner $(stat -c %u:%g $R$AUD_PULSE), starting PipeWire $(pipewire --version | sed -n 's/.*libpipewire //p' | head -n 1)"
	audio_daemon pipewire pipewire &
	sleep 1
	audio_daemon wireplumber wireplumber -p s2-android &
	audio_daemon pulse pipewire-pulse &
	local i=0; while [ ! -S $R$AUD_PULSE/native ] && [ $i -lt 20 ]; do sleep 1; i=$((i + 1)); done
	[ -S $R$AUD_PULSE/native ] && chmod 0666 $R$AUD_PULSE/native && log "android_audio: $AUD_PULSE/native ready at $(uptime_s)s" \
		|| log "android_audio: WARN no $AUD_PULSE/native after 20 s"
	audio_keeper
	wait
}
