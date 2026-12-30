#!/bin/sh
# Log the Type Cover detect line, hotplug interrupt count and the accessory id once a second; print changes.
last=""
i=0
while [ $i -lt 900 ]; do
  g=$(grep "gpio-144" /sys/kernel/debug/gpio | awk "{print \$(NF-1)}")
  q=$(awk "/i2c-hotplug/{print \$2+\$3+\$4+\$5}" /proc/interrupts)
  h=$(awk "/Hall/{print \$(NF-1)}" /sys/kernel/debug/gpio)
  s=$(i2ctransfer -f -y -a 0 w2@0x00 0x58 0x00 r8 2>/dev/null | python3 -c "import sys; print(bytes(int(x,16) for x in sys.stdin.read().split()).decode(\"latin1\"))" 2>/dev/null)
  n=$(grep -c "^N:" /proc/bus/input/devices)
  cur="detect=$g irq=$q hall=$h accessory=$s inputs=$n"
  [ "$cur" != "$last" ] && echo "$(date +%T) $cur" && last="$cur"
  i=$((i+1)); sleep 1
done
