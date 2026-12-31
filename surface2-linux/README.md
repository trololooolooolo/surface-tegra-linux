# Surface 2 — Linux (Tegra 4 / tegra114)

A package for bringing up Linux on the **Microsoft Surface 2** (NVIDIA **Tegra 4 / T114** SoC, ARMv7 32-bit). The operating system is being developed in this directory (`/home/user/surface2-linux`). This is clean development of new boot code/configuration — nothing is overwritten on the device without an explicit decision (the default path loads U-Boot into RAM, leaving the internal system untouched).

> **Current state (2026-12-30) — read this before the rest of this file, which describes the original U-Boot plan:**
> the tablet runs **Ubuntu 26.04 + XFCE on a self-built mainline kernel 7.4-rc5** (GPU via tegra-drm, grate Mesa,
> patched opentegra) and, as an experiment, **native Android 13 (LineageOS 20 / Waydroid images) next to Ubuntu**
> with GPU rendering, sound, Bluetooth, cameras and Widevine L3 (`build/android/`). How to reproduce it and what is
> missing: **[INSTALL.md](INSTALL.md)**. What is and is not in this export: [PUBLISHING.md](PUBLISHING.md).
> Day-by-day log: [STATUS.md](STATUS.md); map of everything: [CLAUDE.md](CLAUDE.md).

## ⚠️ This is NOT the Surface RT

The Surface 2 and the Surface RT are **different silicon** and the boot chains do NOT carry over 1:1:

| | Surface RT | **Surface 2** |
|---|---|---|
| SoC | Tegra 3 (tegra30) | **Tegra 4 (tegra114 / T114)** |
| APX USB PID | `0955:7130` | **`0955:7335`** |
| RCM (entering APX) | Power + Volume-**DOWN** | **Power + Volume-UP** |
| fusee payload | tegra30 | **T114** (`payloads/out/T114/patch_irom.bin`) |
| nvflash | v1.13.87205 | **v3.08.1700** |
| BCT | `surface-rt.bct` | **`surface-2.bct`** |

**Safety rule (hard):** the T114 payload may be sent ONLY to a device with PID `0955:7335`. Never to `0955:7130` (Surface RT). And vice versa — the tegra30 payload never to `7335`. The `boot-surface2.sh` script enforces this condition and refuses to start if it sees the wrong PID.

## Screenshots

See [screenshots/](screenshots/README.md) (Ubuntu and Android, taken 2026-12-31).

## Boot chain (confirmed)

1. Surface 2 in RCM/APX mode: **Power + Volume-UP** (from a full OFF) → the host sees `0955:7335`.
2. `fusee-launcher.py payloads/out/T114/patch_irom.bin` — the RCM exploit loads a stage into IRAM.
3. `nvflash_v3.08.1700_miniloader_patched --setbct --bct bct/surface-2.bct --configfile utils/flash.cfg --bl u-boot-dtb-tegra.bin --go` — loading U-Boot into RAM.
4. U-Boot looks for `extlinux.conf` first on **microSD**, then on **eMMC**. (Volume-DOWN while loading → bootmenu: mount SD/eMMC as mass storage, fastboot, poweroff, U-Boot console.)

Details: **[boot-method.md](boot-method.md)**. Building the binaries: **[build.md](build.md)**. Work status and gaps: **[STATUS.md](STATUS.md)**.

> **⚠️ PIVOT 2026-12-20:** the boot method was changed from U-Boot/RCM (stuck at nvflash) to **Yahallo + EFI-stub (kernel 5.17)** per `dxmxzj/surface2-revival`. Phase 1 (unlocking Secure Boot) DONE. **Task for the agent to build the system: [task-fable-build.md](task-fable-build.md)** — the freshest Ubuntu with touch on eMMC.

## Directory layout

```
surface2-linux/
├── README.md             — this file
├── boot-method.md        — the exact boot procedure + safety
├── hardware.md           — Surface 2 specs, PIDs, differences vs RT
├── build.md              — how to build the T114 payload and the surface-2 U-Boot
├── STATUS.md             — what we have / what is missing / next steps
├── boot-surface2.sh      — boot script with a PID safeguard (7335, not 7130)
└── resources/
    ├── REFERENCES.md     — sources (repos, documentation, threads)
    ├── fusee/fusee-tools/ — coldboot toolchain (run_bootloader.sh, surface-2.bct, nvflash, payload sources, submodules)
    ├── kernel/           — tegra114-microsoft-surface-2.dtb, zImage 3.4 (bootfiles), (eventually 5.17)
    ├── uboot/            — (eventually) u-boot-dtb-tegra.bin from surface-2_defconfig
    └── firmware/         — pointers to the Surface 2 UEFI firmware and WiFi blobs
```

## Status in brief

- ✅ Coldboot toolchain (fusee-tools) with `surface-2.bct`, nvflash v3.08, submodules — complete.
- ✅ DTB `tegra114-microsoft-surface-2.dtb` (confirmed `model = "Microsoft Surface 2"`).
- ✅ Reference `zImage` 3.4 + `uboot.env`.
- ⏳ **To be built:** the `patch_irom.bin` payload (T114) and `u-boot-dtb-tegra.bin` (`surface-2_defconfig`). The build step requires approval (auto-mode).
- ⏳ **To be decided:** the target kernel version (the latest known to boot ≈ 5.17), rootfs/distribution, storage medium (microSD vs eMMC).
