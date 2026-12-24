# Task for the Fable agent — Surface 2: the freshest system with touch

## Goal
Build and boot on the **Microsoft Surface 2 (Tegra 4 / T114)** the freshest possible **touch** Linux system, installed on the internal **eMMC** (`/dev/mmcblk0`). **Preference: Ubuntu.** Boot via the unlocked UEFI (Secure Boot already disabled) + an EFI-stub kernel.

## Starting state (ready)
- **Phase 1 DONE:** Secure Boot permanently disabled on this unit (Golden Keys + Yahallo from Windows RT). The device will run an unsigned EFI loader.
- We have the full **boot chain + kernel 5.17** and the **golden DTB** locally (see Resources).
- Windows RT 8.1 is still on the eMMC — installing Linux on the eMMC will overwrite it (a conscious decision; recovery is preserved, see Resources).

## Hard constraints (this is NOT an ordinary ARM — read carefully)
- SoC **Tegra 4 / T114**, **ARMv7 32-bit (armhf)**, 2 GB RAM, eMMC 32 GB, 10.6" 1920×1080 DSI display (Samsung 106HL02 panel) + micro-HDMI.
- **Kernel pinned at ~5.17.** The supplied `boot.efi` = `5.17.0-rc4-next-20220217-g21d89a4d51a7` (EFI-stub). This is **the freshest kernel known to work** on tegra114 (DSI panel, grate GPU, WiFi). **Do NOT build a newer kernel to start** — mainline tegra114 did not go further; it is a dead end. We get "freshness" from **userspace (new Ubuntu)**, not from the kernel.
- **Touch:** Atmel maXTouch (USB `03EB:843C`, ABS_X/Y `0..4095`) — works with 5.17.
- **WiFi:** Marvell (SD8897/SD8797, `mwifiex`/SDIO, `mlan0` interface) — requires a closed firmware blob (`mrvl/sd8897_uapsta.bin` or `sd8797_uapsta.bin`).
- **GPU:** the Tegra 4 has a **`grate`** driver (experimental, GLES2). A GLES2 compositor on Wayland (wlroots/Phosh) should work; X11 is more likely software only.
- **The Type Cover does NOT work** (hardware-faulty — see the project note). That is why **an on-screen keyboard is mandatory**.

## Boot method
The chain (EFI-stub, non-invasive for the logic — but the install goes onto the eMMC):
```
UEFI (Secure Boot OFF/Yahallo)
  → /boot/efi/efi/boot/bootarm.efi  (or efi/microsoft/boot/bootmgfw.efi = test.efi)
  → /boot/efi/boot.efi              (kernel 5.17 EFI-stub)
  → cmdline.txt + golden DTB
  → ext4 rootfs on /dev/mmcblk0p2
```
- **Booting from USB during install:** from the powered-off device hold **Volume-DOWN**, press/release **Power**, release Vol-Down at the Surface logo. (If the firmware does not see the flash drive directly — insert it through a **USB hub**; that is a confirmed workaround on this unit.)
- `cmdline.txt` (verified):
  ```
  dtb=tegra114-microsoft-surface-2.dtb root=/dev/mmcblk0p2 console=tty1 consoleblank=0 loglevel=7 systemd.show_status=true cpuidle.off=1 rootwait rw
  ```

## eMMC layout (`/dev/mmcblk0`, MBR/msdos table)
| Part | Size | FS | Mount | Contents |
|---|---|---|---|---|
| `mmcblk0p1` | 128 MB | FAT32 | `/boot/efi` | `boot.efi`, `test.efi`, `efi/boot/bootarm.efi`, `efi/microsoft/boot/bcd`, `cmdline.txt`, **golden** `tegra114-microsoft-surface-2.dtb` |
| `mmcblk0p2` | rest (~29 GB) | ext4 | `/` | Ubuntu armhf rootfs |

## What to build / deliver
Preferred format: a **two-tier USB installer** (per surface2-revival), because the Surface 2 UEFI reads USB 2.0 slowly (~2–5 MB/s):
1. `initrd.gz` **< 50 MB** (modules + tools + `/init` only), loads in ~2 s.
2. Large payloads (`rootfs.tar.gz`, `boot.tar.gz`) as **separate files on the installer's FAT32**; `/init` mounts the medium and streams onto the eMMC. **Do not pack a monolith** (UEFI hangs 3+ min).
The installer: partitions `mmcblk0`, writes the boot chain + golden DTB + cmdline to p1, unpacks the rootfs onto p2, injects WiFi/SSH, generates fresh host keys, reboots into the eMMC.
Alternative: a ready-made eMMC image to write (if simpler to start).

## Rootfs (Ubuntu preference)
- **Base Ubuntu 22.04 armhf (jammy)** — verified (surface2-revival). A safe start.
- **"The freshest":** try **Ubuntu 24.04 armhf (noble) userspace** on the 5.17 kernel — 24.04 glibc requires a kernel ≥ 3.x, so 5.17 is formally sufficient; verify that nothing requires newer syscalls/cgroup v2 specifics. If there are problems → fall back to 22.04.
- **Build:** `debootstrap` (jammy/noble) armhf → add:
  - kernel modules `5.17.0-rc4-next-20220217-g21d89a4d51a7` (extract from the open-rt image — as sidchintamaneni's `build.sh` does, `rdump /usr/lib/modules/$KVER`),
  - Marvell firmware (`mrvl/sd8897_uapsta.bin`/`sd8797_uapsta.bin`) + `regulatory.db`,
  - `wpa_supplicant`, `i2c-tools`.
- A touch-first UI (see below).

## Touch interface (touch-first) — to choose/test
- **Phosh** (GNOME mobile shell, wlroots/GLES2) — best on a 1080p tablet; built-in on-screen keyboard (squeekboard). **Recommended to start.**
- Alternative: GNOME (touch mode) + `onboard`/`squeekboard`.
- Minimal: a lightweight kiosk/tablet shell (like `rt-shell` on the RT — Wayland/wlroots).
Requirements: Wayland + GLES2 on `grate`, an on-screen keyboard (Type Cover dead), correct 1080p resolution and orientation.

## Known hardware fixes (MUST be applied)
1. **Golden DTB** — use `resources/surface2-revival/boot/tegra114-microsoft-surface-2.dtb` (22487 B, 5 fixes: panel `reset-gpios` active-high; the IRQ96 storm from `tps65090` removed; `regulator-always-on` for dcdc3/regen1/regen2/usb3/wifi; HDMI enable + ddc + ldo4). Do **NOT** use the open-rt DTB from 2024-09-30 (black screen after ~1 s) or the raw one from the boot chain (2022). Generator: `resources/surface2-revival/scripts/build_golden_dtb.py`.
2. **wpa_supplicant:** mask the Ubuntu default, use your own `surface-wifi.service` `Type=simple`, `Restart=always`, a watchdog loop in the foreground (details: surface2-revival README, Fix 4). WiFi power save off: `iw dev mlan0 set power_save off`.
3. **micro-HDMI** (if used): TMDS PHY calibration (`resources/surface2-revival/appliance/surface-hdmi-phy.py`).
4. **Fast reboot / watchdog:** `RebootWatchdogSec=5s`, `fast-reboot` (surface2-revival).

## Resources (everything local in /home/user/surface2-linux/resources/, unless a URL)
- **Boot chain + kernel:** `resources/boot-chain/surface-2-rpi-bookworm-bootfiles.zip` — `boot.efi` (5.17, 7.36 MB), `test.efi`, `efi/boot/bootarm.efi`, `efi/microsoft/boot/bcd`, `cmdline.txt`, DTB (2022 — use golden instead).
- **Golden DTB + scripts + appliance:** `resources/surface2-revival/` (build-usb-installer.sh, build_lean_initrd.py, auto-install.sh, appliance/, unlock-usb/ already used in Phase 1).
- **Bootstrap from open-rt (a pattern for extracting modules/firmware):** `resources/surface-2-arch-linux/build.sh` (sidchintamaneni).
- **Open-RT mirror** `https://files.open-rt.party/Linux/Distro/`:
  - `archlinux-surface2.img.xz` (269 MB) — ready-made Arch ARM for the Surface 2 (source of 5.17 modules/firmware),
  - `rpi-bookworm-bootable-usb-winpe-installer-surface2.img.xz` (3.7 GB) — WinPE installer + RPi OS (modules/firmware),
  - `ubuntu-22.04-surface.img.xz`, `debian-12.5.0-armhf-srt.img.xz`, `surface-2-debian-usb-bootfiles.zip`, `surface2-rpi-bookworm-preboot-emmc.zip`.
- **DTB (various variants):** `resources/kernel/*.dtb` (including mainline `-0b`/`-13`).
- **Fallback boot (INACTIVE — do not use):** `resources/fusee/` (fusee-tools T114) + `resources/uboot/` (U-Boot surface-2). The U-Boot/RCM path got stuck at `nvflash` — abandoned in favor of EFI-stub.
- **Windows RT recovery (in case a rollback is needed):** `/home/user/surfacert/Surface2_BMR_60.2.19.0.zip`.

## Validation (success criteria)
1. Boot from USB (Vol-Down+Power, possibly through a hub) → kernel 5.17 comes up, **the 1080p screen lights up** (proof of a correct golden DTB).
2. Install onto the eMMC → reboot **into the eMMC without USB**.
3. **WiFi `mlan0`** connects to a network.
4. **Touch** works (maXTouch) + an on-screen keyboard.
5. A **touch-first UI** starts (Phosh/alternative), the grate GPU renders.

## References
- surface2-revival README: `resources/surface2-revival/README.md` (the full recipe, 5 fixes, appliance, partitions, boot chain).
- sidchintamaneni README/build.sh: `resources/surface-2-arch-linux/`.
- U-Boot surface-2 (fallback): https://docs.u-boot.org/en/latest/board/microsoft/surface-2.html
- Open-RT: https://open-rt.gitbook.io/open-surfacert/
- Full project status: `/home/user/surface2-linux/STATUS.md`, `boot-method.md`, `hardware.md`.
