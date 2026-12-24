# Tegra114 external-USB mux handoff (XUSB_PADCTL -> USB1 EHCI).
# Extracted verbatim from dxmxzj/surface2-revival scripts/build_lean_initrd.py; needs /usr/bin/devmem2.
# Helper functions for Tegra 114 MMIO register access via /usr/bin/devmem2
mmio_read() {
    /usr/bin/devmem2 "$1" w 2>/dev/null | awk '/Value at address/ {print $NF}'
}

mmio_write() {
    /usr/bin/devmem2 "$1" w "$2" >/dev/null 2>&1
}

tegra_usb_keep_awake() {
    for d in /sys/bus/platform/devices/7d000000.usb* /sys/bus/platform/devices/ci_hdrc* /sys/bus/usb/devices/usb* /sys/bus/usb/devices/1-*; do
        [ -e "$d/power/control" ] && echo on > "$d/power/control" 2>/dev/null || true
    done
}

ffz16() {
    local v=$(( $1 & 0xffff ))
    local b=0
    while [ "$b" -lt 16 ]; do
        if [ $(( (v >> b) & 1 )) -eq 0 ]; then
            echo "$b"
            return 0
        fi
        b=$(( b + 1 ))
    done
    echo 16
}

tegra_usb_mux_handoff() {
    [ -x /usr/bin/devmem2 ] || return 0
    tegra_usb_keep_awake

    # 1. CAR (0x60006000):
    #    - Deassert XUSB_PADCTL reset (bit 14 of RST_DEV_W_CLR 0x6000643c)
    #    - Enable CLK_ENB_USB2_TRK (bit 18 of CLK_OUT_ENB_Y_SET 0x6000629c) & divisor 6 (0x600066cc)
    #    - Assert XUSB_HOST (bit 25) & XUSB_DEV (bit 31) in RST_DEV_U_SET (0x60006310)
    #      and XUSB_SS (bit 28) in RST_DEV_W_SET (0x60006438) so UEFI XUSB releases the port
    #    - Clear UTMIPLL IDDQ override in UTMIPLL_HW_PWRDN_CFG0 (0x6000652c)
    mmio_write 0x6000643c 0x00004000
    mmio_write 0x600066cc 0x00000006
    mmio_write 0x6000629c 0x00040000
    mmio_write 0x60006310 0x82000000
    mmio_write 0x60006438 0x10000000
    PWRDN=$(mmio_read 0x6000652c)
    [ -n "$PWRDN" ] && mmio_write 0x6000652c $(printf "0x%x" $(( (PWRDN & ~0x2) | 0x1 )))

    # 2. PMC (0x7000e400):
    #    - Clear Port 0 power-down bits [3:0] in PMC_USB_AO (0x7000e4f0)
    #    - Disable PMC sleepwalk & RCTRL/TCTRL override on Port 0 in PMC_SLEEP_CFG (0x7000e5fc)
    #    - Clear walk pointer & wake alarm in PMC_TRIGGERS (0x7000e5ec)
    AO=$(mmio_read 0x7000e4f0)
    [ -n "$AO" ] && mmio_write 0x7000e4f0 $(printf "0x%x" $(( AO & ~0xf )))
    SLP=$(mmio_read 0x7000e5fc)
    [ -n "$SLP" ] && mmio_write 0x7000e5fc $(printf "0x%x" $(( (SLP & ~0xff) | 0xc0 )))
    mmio_write 0x7000e5ec 0x00001001

    # 3. Ensure GPIO PK1 (5V VBUS on external USB port, 0x6000d2a8) is enabled and HIGH
    mmio_write 0x6000d288 0x0202
    mmio_write 0x6000d298 0x0202
    mmio_write 0x6000d2a8 0x0202

    # 4. XUSB_PADCTL (0x7009f000) — Tegra 114 register offsets (nv_xhci_tegra.c tegra114_padctl_offsets):
    #    - 0x01c (ELPG_PROGRAM_0): clear AUX_MUX_LP0_CLAMP* (bits 24..26) & clamp SSP0/SSP1 (bits 16..22 = 0x00770000)
    #    - 0x004 (USB2_PAD_MUX_0): write 0x0 so BOTH UTMI Pad 0 (bits [1:0]) & UTMI Pad 1 (bits [3:2])
    #      and Bias Pad (bits [19:18]) are owned by SNPS
    #    - 0x00c (SNPS_OC_MAP_0 = 0x1ff) & 0x010 (USB2_OC_MAP_0 = 0x3f): disable false overcurrent
    #    - 0x090 / 0x094 (USB2_OTG_PAD0/1_CTL_0): clear PD (1<<19), PD2 (1<<20), PD_ZI (1<<21)
    #    - 0x098 / 0x09c (USB2_OTG_PAD0/1_CTL_1): clear PD_DR (1<<2)
    #    - 0x0a0 (USB2_BIAS_PAD_CTL_0): clear PD (1<<12) & PD_TRK (1<<13)
    ELPG=$(mmio_read 0x7009f01c)
    if [ -n "$ELPG" ]; then
        mmio_write 0x7009f01c $(printf "0x%x" $(( (ELPG & ~0x07000000) | 0x00770000 )))
    fi
    mmio_write 0x7009f004 0x00000000
    mmio_write 0x7009f00c 0x000001ff
    mmio_write 0x7009f010 0x0000003f

    for addr in 0x7009f090 0x7009f094; do
        V=$(mmio_read "$addr")
        [ -n "$V" ] && mmio_write "$addr" $(printf "0x%x" $(( V & ~0x00380000 )))
    done
    for addr in 0x7009f098 0x7009f09c; do
        V=$(mmio_read "$addr")
        [ -n "$V" ] && mmio_write "$addr" $(printf "0x%x" $(( V & ~0x00000004 )))
    done
    BIAS=$(mmio_read 0x7009f0a0)
    [ -n "$BIAS" ] && mmio_write 0x7009f0a0 $(printf "0x%x" $(( BIAS & ~0x00003000 )))

    # 5. If USB1 (0x7d000000) has probed, ensure PHY & UTMIP transceivers are awake and calibrated
    if [ -d /sys/bus/usb/devices/usb1 ]; then
        tegra_usb_keep_awake
        SUSP=$(mmio_read 0x7d000400)
        if [ -n "$SUSP" ]; then
            # Clear USB_SUSP_SET (bit 14) & UTMIP_RESET (bit 11), set UTMIP_PHY_ENABLE (bit 12)
            mmio_write 0x7d000400 $(printf "0x%x" $(( (SUSP & ~0x4800) | 0x1000 )))
        fi
        DEVLC=$(mmio_read 0x7d0001b4)
        if [ -n "$DEVLC" ] && [ $(( DEVLC & 0x00400000 )) -ne 0 ]; then
            # Clear HOSTPC1_DEVLC_PHCD (bit 22)
            mmio_write 0x7d0001b4 $(printf "0x%x" $(( DEVLC & ~0x00400000 )))
        fi
        # Ensure UTMIP_BIAS_CFG0 (0x7d00080c) has OTGPD (bit 11) & BIASPD (bit 10) cleared
        BCFG0=$(mmio_read 0x7d00080c)
        [ -n "$BCFG0" ] && mmio_write 0x7d00080c $(printf "0x%x" $(( BCFG0 & ~0x00000c00 )))
        # Ensure UTMIP_XCVR_CFG0 (0x7d000808) & CFG1 (0x7d000838) power-down bits are cleared
        XCFG0=$(mmio_read 0x7d000808)
        [ -n "$XCFG0" ] && mmio_write 0x7d000808 $(printf "0x%x" $(( XCFG0 & ~0x00054000 )))
        XCFG1=$(mmio_read 0x7d000838)
        if [ -n "$XCFG1" ]; then
            # Copy fuse-calibrated TERM_RANGE_ADJ from PAD0_CTL_1 (0x7009f098 bits [6:3]) if non-zero
            P0CTL1=$(mmio_read 0x7009f098)
            TADJ=$(( (P0CTL1 >> 3) & 0xf ))
            [ "$TADJ" -eq 0 ] && TADJ=6
            mmio_write 0x7d000838 $(printf "0x%x" $(( (XCFG1 & ~0x003c0015) | (TADJ << 18) )))
        fi
        # Tegra 114 UTMIP_SPARE_CFG0 (0x7d000834): clear FUSE_SETUP_SEL (bit 3) & FUSE_ATERM_SEL (bit 4)
        # so software-programmed XCVR_SETUP and TERM_RANGE_ADJ in CFG0/CFG1 are used directly
        SPARE=$(mmio_read 0x7d000834)
        [ -n "$SPARE" ] && mmio_write 0x7d000834 $(printf "0x%x" $(( SPARE & ~0x18 )))

        # Run Tegra 114 UTMIP bias tracking (utmi_phy_set_snps_trking_data in tegra_usb_pmc.c):
        # Enable PDTRK_COUNT(5) | PDTRK_POWERUP (0x2a, keeping PDTRK_POWERDOWN bit 0 = 0),
        # pulse BIAS_MASTER_PROG_VAL (0x7000e670 bit 1), read UTMIP_BIAS_STS0 (0x7d000840),
        # and program PMC_UTMIP_TERM_PAD_CFG (0x7000e5f8)!
        BCFG1=$(mmio_read 0x7d00083c)
        if [ -n "$BCFG1" ]; then
            BM=$(mmio_read 0x7000e670)
            [ -n "$BM" ] && mmio_write 0x7000e670 $(printf "0x%x" $(( BM | 0x2 )))
            mmio_write 0x7d00083c $(printf "0x%x" $(( (BCFG1 & ~0xf9) | 0x2a )))
            [ -n "$BM" ] && mmio_write 0x7000e670 $(printf "0x%x" $(( BM & ~0x2 )))
            [ -n "$BM" ] && mmio_write 0x7000e670 $(printf "0x%x" $(( BM | 0x2 )))
            STS0=$(mmio_read 0x7d000840)
            if [ -n "$STS0" ] && [ $(( STS0 & 0xffffffff )) -ne 0 ]; then
                R_FFZ=$(ffz16 $(( STS0 & 0xffff )))
                T_FFZ=$(ffz16 $(( (STS0 >> 16) & 0xffff )))
                RCTRL=$(( (0xf + R_FFZ) & 0x1f ))
                TCTRL=$(( (0xf + T_FFZ) & 0x1f ))
                mmio_write 0x7000e5f8 $(printf "0x%x" $(( (TCTRL << 5) | RCTRL )))
            else
                mmio_write 0x7000e5f8 0x000003ff
            fi
            # Leave BIAS_MASTER_PROG_VAL=0 and PDTRK powered up (0x2a) so hardware tracking stays live
            [ -n "$BM" ] && mmio_write 0x7000e670 $(printf "0x%x" $(( BM & ~0x2 )))
        fi

        # Ensure Tegra 114 PORTSC1 (0x7d000174) has PORT_POWER (bit 12 = 0x1000) enabled (masking RWC bits 0x2a)
        PSC=$(mmio_read 0x7d000174)
        if [ -n "$PSC" ] && [ $(( PSC & 0x1000 )) -eq 0 ]; then
            mmio_write 0x7d000174 $(printf "0x%x" $(( (PSC & ~0x2a) | 0x1000 )))
        fi
    fi
}

tegra_usb_vbus_cycle() {
    # Power-cycle 5V VBUS (GPIO PK1 0x6000d2a8) WITHOUT unbinding 7d000000.usb
    tegra_usb_keep_awake
    mmio_write 0x6000d2a8 0x0200
    sleep 1
    tegra_usb_mux_handoff
    mmio_write 0x6000d2a8 0x0202
    sleep 1
}

