# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What this is

A workspace (not a git repo, no test suite, no linter) for bringing up Linux on one physical **Microsoft Surface 2** (NVIDIA Tegra 4 / T114, ARMv7 32-bit armhf, 2 GB RAM, 32 GB eMMC). It holds project notes, one boot script, and vendored third-party resources. Project documentation is written in **Polish**; keep that language when editing the existing `.md` files.

## Current direction (read before trusting older docs)

The project **pivoted on 2026-12-20**. `README.md`, `boot-method.md`, `build.md` and the lower half of `STATUS.md` still describe the old path as primary; they are stale on that point.

- **Active path: Yahallo + EFI-stub.** Secure Boot is already permanently disabled on the device (Phase 1 done via `resources/surface2-revival/unlock-usb/`). Boot is UEFI → `bootarm.efi` → `boot.efi` (kernel EFI-stub) → `cmdline.txt` + DTB → ext4 rootfs on `/dev/mmcblk0p2`. The work order is **`task-fable-build.md`**: build the freshest touch-first Ubuntu armhf system, installed on eMMC via a USB installer.
- **Parked path: U-Boot coldboot over RCM** (`boot-surface2.sh`, `resources/fusee/`, `resources/uboot/`). The fusée exploit works but `nvflash_v3.08.1700` hangs right after "started". Built artifacts are kept as an inactive fallback — do not use or extend them unless asked.

`STATUS.md` (top section) is the source of truth for state; update it when state changes.

## State as of 2026-12-22 (supersedes the kernel notes below)

The tablet runs Ubuntu 26.04 + XFCE from eMMC on a **self-built mainline kernel 7.4-rc5 ("accel")**, not the pinned 5.17: `build/kernel-mainline/` (`build-accel.sh`, `dts/…-accel.dts`, `patches/`, `tablet/` services). Display is real `tegra-drm` loaded as a module before X (`surface2-accel-display.service`), X uses `xf86-video-opentegra` (EXA + Xv). Things that cost hours and are easy to break:

- gr2d/gr3d must stay `power/control=on` (HEG domain does not come back → every 2D job times out); built-in tegra-drm hangs boot → keep it modular.
- GPIO K6 is the touchscreen supply, not a panel reset (accel DTS). UART-D needs the `serial1` alias + `reset-names = "serial"` for `/dev/ttyTHS1`.
- Bluetooth = Windows RT firmware `sd8797_uapsta_p215.bin` installed as the Wi-Fi firmware + `hciattach` (not `btattach`) via `surface2-bt.service`. Never reload `mwifiex_sdio` on a running system (probe -16, tablet drops off the network); change firmware only across a reboot with `surface2-fw-guard`.
- `reboot` works on 7.4; on 5.17 it hangs. ESP keeps `boot-fast.efi` (7.4 simpledrm) and `boot-5.17.efi` as fallbacks; `kswitch try <file>` boots a kernel once.
- VLC needs the `LD_PRELOAD` shim (`build/vlc-fix/`); the hardware H.264 decoder cannot do CABAC, software decode + Xv is the working path.
- The installer is now a **golden capture of the tablet**: `build/07-build-golden-installer.sh` → `build/out/golden/initrd` (must stay < 420 MiB). Run `STAGE=pull` as the user and `sudo env STAGE=pack HOME=$HOME` for the rest; it is at 409 MiB, so anything new installed on the tablet needs a matching exclude (Chromium, WebKitGTK 6.0 and the build tools are already left out). Stages 03/04/05b still build the old 5.17 + Phosh system.
- 3D: a patched grate Mesa (own fragment compiler for Tegra 4, GLES 2.0 only) lives in `/opt/grate` on the tablet; sources `downloads/grate/mesa`, patch/tests/notes in `build/grate3d/` (`sync.sh` builds and installs on the tablet and prints `BUILD-OK`; run `tests/run-t4.sh` after any compiler change). Chromium and GTK 4 need GLES 3.0 and cannot be accelerated; the accelerated browser is `build/browser/surface2-browser` (WebKitGTK 4.1); it must keep `Malloc=1` (WebKit's own allocator crashes the page process on this armhf system) and the iPad user agent. Video in it depends on two more things: the patched `libgstgl-1.0.so.0` in `/opt/grate/lib` (`build/gst-gl/`, must match the installed GStreamer version) and `v4l2slh264dec:NONE` (the hardware decoder yields green frames). Ad blocking rules come from `build/browser/make-adblock.py`. YouTube videos picked in the browser are handed to `surface2-youtube` (mpv + Xv); in-page playback is CPU-bound in YouTube's own scripts.
- The tablet's `tegra-drm.ko` carries `patches/tegra_gem_ro_cached_mmap.py` (read-only GEM mmaps are CPU-cached; the grate driver syncs through the dma-buf before each read, `GRATE_NO_READ_MAP=1` turns it off). Previous module is `tegra-drm.ko.prev` next to it. Browser scroll is measured with `build/grate3d/tests/wheelbench.sh` (frames actually shown), not `wkbench.py`'s rAF figure. Battery: the charger can sit idle with AC online (unresolved) and logind powers off at 2 % — check capacity before long benchmark runs.
- The X driver is a patched `xf86-video-opentegra` (source `~/src/xf86-video-opentegra` on the tablet, patch in `build/opentegra/`): its 3D composite path must accept Y-mirrored sources, because WebKitGTK presents every accelerated frame that way; without it Xorg composites each frame in software and browser scrolling halves. Changing it needs `sudo systemctl restart lightdm` (closes the user's session); `opentegra_drv.so.good` next to the module is the previous build. Profile with `build/opentegra/gsample.sh` (no `perf` for armhf).
- Browser frames go to X as GPU buffers: the X driver has a minimal DRI3 (`build/opentegra/add-dri3.py`, test `t-dri3.c`) and the browser's window process preloads `s2present.so` (`build/browser/s2present/`). `/opt/grate/env` sets `LIBGL_DRI3_DISABLE=1` so Mesa clients stay on DRI2. An Xorg crash leaves the tablet at the greeter: `sudo systemctl restart lightdm` logs the user back in.
- YouTube in the browser is mpv embedded in the page (`build/browser/ytembed/`, class `YtEmbed` in `surface2-browser`): `page.js` switches the page's own player off, pauses endless animations and reports the player rectangle; mpv (Xv, HLS avc1 ≤1080p) draws in a child window there. 1080p25/30 plays with 0 dropped frames, 50/60 fps films are decoded with `skipframe=nonref` (`scripts/s2-hfr.lua`) because full 1080p60 decoding exceeds the CPU. There is one Xv port: a stale mpv blocks every later player. Measure with `build/browser/tests/ytembed-bench.sh`; screenshots (`build/grate3d/tests/shot.py`, 24-bit xwd) show the overlay as magenta.
- Charging: `surface2-charge-keeper` (`build/charger/`) logs the charger registers plus adapter voltage/current to `/var/log/surface2-charger.log`; stalls on AC are unexplained, look for `DRAIN on AC` there.
- GPU buffers come from CMA: the kernel must be built with `./build-accel.sh "--set-val CMA_SIZE_MBYTES 256" "--module DRM_PANEL_SAMSUNG_LTL106HL02"` (without the second argument the panel driver silently becomes built-in). `/tmp` on the tablet is wiped by a reboot; never `pkill -f` with a pattern that is in your own ssh command line.
- The tablet is reached as `surface@surface2.lan` (same SSH key); many steps need the user to power-cycle it by hand, so batch risky tests.

## Hard constraints

- **Surface 2 ≠ Surface RT.** APX PID `0955:7335` (T114) vs `0955:7130` (Tegra 3). A T114 payload must never be sent to `7130` and vice versa. RCM combo on Surface 2 is Power + Volume-**UP**. `boot-surface2.sh` enforces the PID check; preserve that guard in anything that talks to APX.
- **Kernel is pinned to `5.17.0-rc4-next-20220217-g21d89a4d51a7`** (the prebuilt `boot.efi`). It is the newest kernel known to work on tegra114 (DSI panel, grate GPU, WiFi). Do not attempt a newer kernel as a first step; "freshness" comes from userspace. Kernel, modules and DTB must come from the same build — modules are extracted from Open-RT images, not built here.
- **Use the golden DTB**: `resources/surface2-revival/boot/tegra114-microsoft-surface-2.dtb` (22487 B; generator `scripts/build_golden_dtb.py`). The other DTBs (`resources/kernel/*.dtb`, the one inside the boot-chain zip, Open-RT's 2024-09-30 one) cause a black screen or IRQ storm.
- **USB installer must be two-tier**: `initrd.gz` < 50 MB, with `rootfs.tar.gz` / `boot.tar.gz` as separate files on the FAT32 stick. Monolithic images hang the Surface 2 UEFI for minutes (slow USB 2.0 reads).
- **Type Cover on this unit is physically dead** — an on-screen keyboard is mandatory in any UI.
- Installing to eMMC wipes Windows RT. Nothing is written to the device without the user's explicit decision. Recovery image: `/home/user/surfacert/Surface2_BMR_60.2.19.0.zip`.
- Required runtime fixes (WiFi `surface-wifi.service` replacing the stock `wpa_supplicant` unit, `mlan0` power-save off, HDMI PHY calibration, `RebootWatchdogSec=5s`) are documented in `resources/surface2-revival/README.md` §2 and §5.

## Topology

This machine is a VM with no USB access to the tablet. The Surface 2 is cabled to a laptop (`ubuntu@192.0.2.10`, key `~/.ssh/id_surface`), which is the USB host; `boot-surface2.sh` drives it over SSH. The sibling project `/home/user/surfacert` (Surface RT) holds shared firmware/recovery files and is the model several scripts here were derived from.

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
