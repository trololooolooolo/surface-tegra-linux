# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What this is

A workspace (not a git repo, no test suite, no linter) for bringing up Linux on one physical **Microsoft Surface 2** (NVIDIA Tegra 4 / T114, ARMv7 32-bit armhf, 2 GB RAM, 32 GB eMMC). It holds project notes, one boot script, and vendored third-party resources. Project documentation is written in **Polish**; keep that language when editing the existing `.md` files.

## Current direction (read before trusting older docs)

The project **pivoted on 2026-12-20**. `README.md`, `boot-method.md`, `build.md` and the lower half of `STATUS.md` still describe the old path as primary; they are stale on that point.

- **Active path: Yahallo + EFI-stub.** Secure Boot is already permanently disabled on the device (Phase 1 done via `resources/surface2-revival/unlock-usb/`). Boot is UEFI → `bootarm.efi` → `boot.efi` (kernel EFI-stub) → `cmdline.txt` + DTB → ext4 rootfs on `/dev/mmcblk0p2`. The work order is **`task-fable-build.md`**: build the freshest touch-first Ubuntu armhf system, installed on eMMC via a USB installer.
- **Parked path: U-Boot coldboot over RCM** (`boot-surface2.sh`, `resources/fusee/`, `resources/uboot/`). The fusée exploit works but `nvflash_v3.08.1700` hangs right after "started". Built artifacts are kept as an inactive fallback — do not use or extend them unless asked.

`STATUS.md` (top section) is the source of truth for state; update it when state changes.

## Hard constraints

- **Surface 2 ≠ Surface RT.** APX PID `0955:7335` (T114) vs `0955:7130` (Tegra 3). A T114 payload must never be sent to `7130` and vice versa. RCM combo on Surface 2 is Power + Volume-**UP**. `boot-surface2.sh` enforces the PID check; preserve that guard in anything that talks to APX.
- **Kernel is pinned to `5.17.0-rc4-next-20220217-g21d89a4d51a7`** (the prebuilt `boot.efi`). It is the newest kernel known to work on tegra114 (DSI panel, grate GPU, WiFi). Do not attempt a newer kernel as a first step; "freshness" comes from userspace. Kernel, modules and DTB must come from the same build — modules are extracted from Open-RT images, not built here.
- **Use the golden DTB**: `resources/surface2-revival/boot/tegra114-microsoft-surface-2.dtb` (22487 B; generator `scripts/build_golden_dtb.py`). The other DTBs (`resources/kernel/*.dtb`, the one inside the boot-chain zip, Open-RT's 2024-09-30 one) cause a black screen or IRQ storm.
- **USB installer must be two-tier**: `initrd.gz` < 50 MB, with `rootfs.tar.gz` / `boot.tar.gz` as separate files on the FAT32 stick. Monolithic images hang the Surface 2 UEFI for minutes (slow USB 2.0 reads).
- **Type Cover on this unit is physically dead** — an on-screen keyboard is mandatory in any UI.
- Installing to eMMC wipes Windows RT. Nothing is written to the device without the user's explicit decision. Recovery image: `$HOME/surfacert/Surface2_BMR_60.2.19.0.zip`.
- Required runtime fixes (WiFi `surface-wifi.service` replacing the stock `wpa_supplicant` unit, `mlan0` power-save off, HDMI PHY calibration, `RebootWatchdogSec=5s`) are documented in `resources/surface2-revival/README.md` §2 and §5.

## Topology

This machine is a VM with no USB access to the tablet. The Surface 2 is cabled to a laptop (`ubuntu@laptop.lan`, key `~/.ssh/id_surface`), which is the USB host; `boot-surface2.sh` drives it over SSH. The sibling project `$HOME/surfacert` (Surface RT) holds shared firmware/recovery files and is the model several scripts here were derived from.

## Layout that matters

- `task-fable-build.md` — goal, eMMC partition layout (MBR: p1 128 MB FAT32 `/boot/efi`, p2 ext4 `/`), validated `cmdline.txt`, success criteria.
- `hardware.md` — device facts (touch: Atmel maXTouch USB `03EB:843C`; WiFi: Marvell SD8897/8797 `mwifiex`, `mlan0`; panel: Samsung 106HL02 DSI).
- `resources/surface2-revival/` — vendored clone of `dxmxzj/surface2-revival` (Ubuntu 22.04 on eMMC). The recipe being followed: golden DTB, installer scripts (`scripts/build-usb-installer.sh` → `build_lean_initrd.py`, `auto-install.sh`), systemd units, appliance helpers. Its scripts assume the author's paths (`/home/dxm/...`, `/mnt/d/...`) and a "golden backup" tarball captured from an already-working unit, which does not exist here — the rootfs must be built from scratch (debootstrap armhf).
- `resources/surface-2-arch-linux/` — vendored clone of `sidchintamaneni/surface-2-arch-linux`. `build.sh` is the reference for pulling kernel modules/firmware out of Open-RT images without root (`debugfs rdump`, mtools) and assembling an eMMC image; `kernel/` has the 5.17 config and patches.
- `resources/boot-chain/surface-2-rpi-bookworm-bootfiles.zip` — `boot.efi`, `test.efi`, `bootarm.efi`, `bcd`, `cmdline.txt`.
- `resources/REFERENCES.md` — upstream URLs, including the Open-RT mirror (`https://files.open-rt.party/Linux/Distro/`) for large images.

Both vendored clones have their own `.git`; treat them as upstream references and put project-specific work outside them.

## Commands

```bash
# Parked RCM path only
./boot-surface2.sh --check        # verify APX PID on the laptop, launch nothing
./boot-surface2.sh                # PID check -> run_bootloader.sh -s T114 on the laptop

# Fallback binaries (already built; see build.md)
make -C resources/fusee/fusee-tools/payloads T114 CROSS_COMPILE=arm-linux-gnueabihf-
( cd resources/uboot/u-boot-s2 && CROSS_COMPILE=arm-linux-gnueabihf- make surface-2_defconfig && CROSS_COMPILE=arm-linux-gnueabihf- make -j"$(nproc)" )

# Reference installer builds (vendored repos)
resources/surface-2-arch-linux/build.sh                       # downloads Open-RT images into ./downloads, writes ./out
BACKUP_DIR=... WIFI_CONF=... resources/surface2-revival/scripts/build-usb-installer.sh <out-dir>
```

Only `arm-linux-gnueabihf-` is installed on this VM (no `arm-none-eabi-`).
