#!/bin/bash
# Safety net: put the stock linux-firmware image back and reboot.
F=/lib/firmware/mrvl
[ -f $F/sd8797_uapsta.bin.linux ] && cp $F/sd8797_uapsta.bin.linux $F/sd8797_uapsta.bin
sync; echo "bt-restore: stock firmware restored, rebooting" > /dev/kmsg; systemctl reboot
