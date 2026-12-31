# surface-tegra-linux

Tools, scripts and notes for running Linux on NVIDIA Tegra-based Microsoft Surface
tablets:

| Project | Device | SoC | APX PID | Boot method |
|---|---|---|---|---|
| [`surfacert/`](surfacert/) | Surface RT | Tegra 3 (tegra30) | `0955:7130` | APX/RCM → fusée → U-Boot → kernel from SD |
| [`surface2-linux/`](surface2-linux/) | Surface 2 | Tegra 4 (tegra114) | `0955:7335` | UEFI (Secure Boot off) → EFI-stub kernel (5.17, now mainline 7.4-rc5) → eMMC |

These are **personal tools and notes** — not a ready-made distribution. They describe
a specific setup (a VM driving a laptop that acts as the USB host for a tablet in APX
mode), so treat the scripts as a starting point to adapt to your own network/hardware.

## Screenshots

| Ubuntu 26.04 + XFCE (1080p30 in VLC) | Android 13 next to Ubuntu |
|---|---|
| ![Ubuntu](surface2-linux/screenshots/ubuntu-vlc-1080p.jpg) | ![Android](surface2-linux/screenshots/android-app-drawer.png) |

More, with notes on how they were taken: [surface2-linux/screenshots/](surface2-linux/screenshots/README.md).

## Android (Surface 2, experimental)

`surface2-linux/build/android/` boots **native Android 13** (LineageOS 20, the Waydroid `waydroid_arm`
images) on the Surface 2 **next to Ubuntu**, from files on the Ubuntu partition, as a one-shot boot of a
second 7.4-rc5 kernel build (Rust binder, built-in initramfs). A helper ("sidecar") from the Ubuntu root
provides Wi-Fi, sound and a root ssh on port 2222. With our port of the grate Mesa driver Android renders on the
Tegra 4 GPU (GLES 2.0); sound, Bluetooth (pairing untested), both cameras, Google Play and Widevine L3
(Netflix at 540p) work, with known gaps (no screen-off/suspend, Play Protect uncertified, SELinux off). Done on
one tablet only. Requirements, third-party inputs (not redistributed), build and install steps:
[`surface2-linux/INSTALL.md`](surface2-linux/INSTALL.md).

## ⚠️ Hardware safety
A Tegra payload is SoC-specific. **A tegra30 (RT) payload must NEVER reach a
Surface 2 (`0955:7335`), and vice versa** — risk of damage. The `boot-*.sh` scripts
have a built-in USB PID check and refuse to start on the wrong device.

## Configuration (placeholders)
The code is scrubbed of private data. The scripts and documentation use
placeholders — replace them with your own:

| Placeholder | Meaning |
|---|---|
| `user@laptop.lan`, `user@192.0.2.10` | account and host of the laptop acting as the USB host (APX) |
| `tablet.lan`, `surface2.lan` | the tablet once the system is up (WiFi/eth) |
| `vm.lan` / `wsl.lan` | the controlling machine / WSL on the laptop |
| `host.lan`, `192.168.x.x`, `192.0.2.x`, `nas.example` | other addresses/hosts on the LAN |
| `$HOME` / `/home/user`, `id_surface` | home directory and SSH key |

The two subprojects were scrubbed separately, hence two placeholder styles (RT: `*.lan`
names; Surface 2: the `192.0.2.x` documentation range per RFC 5737) — both are
fictitious. Most scripts honor environment variables (`LAPTOP`, `SSH_KEY`,
`TABLET`). For exactly what does and does not go into the Surface 2 part, and why,
see [`surface2-linux/PUBLISHING.md`](surface2-linux/PUBLISHING.md). Licenses:
[`LICENSE`](LICENSE) (MIT for our own code; patches/DTS per upstream, GPL-2.0/MIT/LGPL).

## Community projects (we build on them — we do not vendor them here)
- Open-SurfaceRT — https://openrt.gitbook.io/open-surfacert/
- U-Boot (board surface-rt / surface-2) — https://docs.u-boot.org/en/latest/board/microsoft/
- fusee-tools (Tegra RCM) — codeberg.org/vizPilot/fusee-tools
- dxmxzj/surface2-revival — Yahallo + EFI-stub recipe (Surface 2)
- sidchintamaneni/surface-2-arch-linux — bootstrap from open-rt images

Large artifacts (ISO/eMMC images, extracted rootfs, firmware, clones of the above
repositories) are **not** in this repo — see `.gitignore`.

## NOTICE / DISCLAIMER

- Our own materials are for **research and learning on your own hardware**. No
  warranty; use at your own risk. Modifying a device may damage it and void its
  warranty.
- This repository does **not redistribute** any Microsoft software, firmware, or
  keys. Third-party tools are only **linked** to their original, public sources.
- "Microsoft", "Surface", "Windows", "Tegra" and "NVIDIA" are trademarks of their
  respective owners; used purely descriptively (nominatively) to identify the
  hardware. This project is not affiliated with or endorsed by Microsoft or NVIDIA.
