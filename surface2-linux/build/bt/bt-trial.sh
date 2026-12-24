#!/bin/bash
# One-off trial: switch the 88W8797 to the Windows RT FP62_WIN7 p215 firmware (has UART Bluetooth),
# reload Wi-Fi, power the BT side and attach it. Runs detached; log in /var/log/surface2-bt-trial.log
exec >/var/log/surface2-bt-trial.log 2>&1
set -x
F=/lib/firmware/mrvl
[ -f $F/sd8797_uapsta.bin.linux ] || cp $F/sd8797_uapsta.bin $F/sd8797_uapsta.bin.linux
cp /tmp/sd8797_uapsta_p215.bin $F/sd8797_uapsta_p215.bin
cp $F/sd8797_uapsta_p215.bin $F/sd8797_uapsta.bin; sync
modprobe -r mwifiex_sdio; sleep 2; modprobe mwifiex_sdio; sleep 8
dmesg | grep -iE "mwifiex" | tail -12
gpioinfo -c gpiochip0 2>/dev/null | sed -n '81,86p' || gpioinfo gpiochip0 | sed -n '82,87p'
gpioset --daemonize -c gpiochip0 84=1 82=1 || gpioset -z -c gpiochip0 84=1 82=1
sleep 1
systemd-run --unit=surface-btattach btattach -B /dev/ttyTHS1 -P h4 -S 3000000
sleep 6
hciconfig -a 2>&1 || true
bluetoothctl list
dmesg | grep -iE "bluetooth|hci|ttyTHS" | tail -10
for i in $(seq 1 12); do iw dev mlan0 link | grep -q SSID && { echo WIFI_OK; break; }; sleep 5; done
iw dev mlan0 link | head -3
echo TRIAL_DONE
