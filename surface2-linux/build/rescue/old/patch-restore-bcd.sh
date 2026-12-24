# Sourced by the rescue /init with the eMMC root mounted on $T.
# Put back the original single-entry boot configuration and the 5.17 kernel as default.
mkdir -p /mnt/esp
if mount -t vfat /dev/mmcblk0p1 /mnt/esp; then
    B=/mnt/esp/efi/microsoft/boot
    ls -l /mnt/esp $B 2>&1 | head -30
    if [ -f $B/bcd.orig ]; then
        cp $B/bcd $B/bcd.menu-failed
        cp $B/bcd.orig $B/bcd && echo "    BCD: przywrocony oryginal (bcd.orig)"
    else
        echo "    BCD: brak bcd.orig - bez zmian"
    fi
    if [ -f /mnt/esp/boot-5.17.efi ]; then cp /mnt/esp/boot-5.17.efi /mnt/esp/boot.efi && echo "    kernel domyslny: 5.17"; fi
    rm -f $B/bcd.LOG* $B/*.regtrans-ms $B/*.blf
    sync; umount /mnt/esp
else
    echo "    [BLAD] nie moge zamontowac partycji EFI"
fi
rm -f $T/var/lib/surface2-kernel-try
