# Sourced by the rescue /init with the eMMC root mounted on $T.
# Put the stock linux-firmware image for the 88W8797 back (undo the Bluetooth firmware trial).
F=$T/lib/firmware/mrvl
[ -d "$F" ] || F=$T/usr/lib/firmware/mrvl
if [ -f $F/sd8797_uapsta.bin.linux ]; then
    cp $F/sd8797_uapsta.bin.linux $F/sd8797_uapsta.bin && echo "    WiFi: przywrocony standardowy firmware"
else
    echo "    WiFi: brak kopii sd8797_uapsta.bin.linux - bez zmian"
fi
rm -f $T/var/lib/surface2-kernel-try
tail -40 $T/var/log/surface2-bt-trial.log 2>/dev/null
sync
