#!/bin/bash
# guard.sh LIMIT_KB SECONDS: force-stop the camera app if SUnreclaim exceeds LIMIT_KB (sidecar, root)
lim=${1:-200000}; end=$(( $(date +%s) + ${2:-600} ))
while [ $(date +%s) -lt $end ]; do
	su=$(sed -n 's/^SUnreclaim: *\([0-9]*\).*/\1/p' /proc/meminfo)
	if [ "$su" -gt "$lim" ]; then
		/android/sidecar/bin/a "am force-stop org.lineageos.aperture" </dev/null
		echo "$(date +%T) guard: SUnreclaim $su kB > $lim, camera app stopped" >> /tmp/guard.log; exit 1
	fi
	sleep 2
done
