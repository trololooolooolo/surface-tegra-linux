# Surface 2: what this export contains

Produced by `build/make-public-export.py` from the working directory (not itself published: its scrub rules
name the private values they remove). Only our own scripts, sources and notes. The script replaces home
paths, LAN addresses, the SSH key name, e-mail addresses, the tablet's Bluetooth address and the Android
device identifiers by placeholders (`/home/user`, `192.0.2.x`, `id_surface`, `user@example.com`,
`00:00:5E:00:53:01`, `<GSF_ANDROID_ID>`, `<ANDROID_SECURE_ID>`), and it fails if the Wi-Fi credentials, any
private marker (names, addresses, MAC addresses, key fingerprints, token formats) or any binary file is still
found. This export passed with 0 findings. `surface2.lan` / `tablet.lan` are kept as placeholder host names.

How the export is made: the script copies files verbatim (the working notes are Polish) and writes
`.export-manifest.txt` (sha256 per exported file) and `.export-skipped.txt`. The repository is English: files
that changed since the previous export are merged into the English copies and the new Polish text is
translated in the exported copy (the Polish originals stay in the working directory). `INSTALL.md` and this
file are written in English directly (`public-docs/` in the working directory). During translation, details
that only describe the owner's home or accounts (what the camera test photos show, nearby device types, the
number of streaming profiles) were replaced by neutral wording.

## Images
The only images are the reviewed screenshots in `screenshots/` (sources: `public-docs/screenshots/`); the
tools that made the VLC one are in `build/screenshots/`.

## Left out on purpose
- Everything binary or generated: root filesystems, installer images, kernels, DTBs, modules (`*.ko`), `*.so`,
  `*.efi`, `*.apk`, `*.img`, initramfs `*.cpio`, ELF programs (`s2cam`, `dumbread`, the Bluetooth HAL), the
  bionic stub libraries of `fastm/`, `out*/`, logs, `*.prev`, `__pycache__`, the generated
  `browser/adblock.json` (built from public filter lists by `browser/make-adblock.py`).
- Third-party files: Microsoft's boot files and BCD stores, Open-RT kernel payload, `busybox`/`xz` packages,
  the vendored reference repositories (see `resources/REFERENCES.md` and `INSTALL.md` §1), the NDK, the Rust
  toolchain, AOSP/Mesa/libdrm source checkouts (`src/`, `downloads/`), the Waydroid/GloDroid/GSI images
  (`build/android/images/`), GApps, the Widevine HAL binaries, `Bluetooth.apk`, the binary-patched
  `libminigbm_gralloc_gbm_mesa.so` (only the patch script is here), Windows RT firmware.
- `build/grate3d/exp/` and `tests/tr-*.txt`: dumps made with NVIDIA's closed shader compiler from L4T used as a
  black box, and traces of the reference driver.
- Captured data: ftrace/command-buffer traces, decoded command buffers and process samples in
  `build/android/grate/drawer/` (`*.trace*`, `*.decoded`, `ps-*.txt`), screenshots, the camera sample photos.
- `build/wifi.txt`, the golden system capture, backups (`backup-*`).

## Patches against other projects (our changes, upstream context included)
| File | Applies to | Upstream licence |
|---|---|---|
| `build/grate3d/20-grate-driver.patch` (+ `01-c23-once.py`) | grate-driver Mesa 22.2.4, commit `4621b88e` (`src/gallium/drivers/grate`, one NIR file) | MIT |
| `build/android/grate/patches/mesa-0001…0015-*.patch` | the same Mesa tree after `20-grate-driver.patch`, built for Android | MIT |
| `build/opentegra/opentegra-surface2.patch` (+ `add-dri3.py`, `allow-flip.py`) | grate-driver xf86-video-opentegra, commit 9be4b4a | MIT |
| `build/grate3d/10-grate-tests-glsltest.py` | grate-driver/grate tests | MIT |
| `build/kernel-mainline/patches/*.py` | Linux 7.4-rc5 (`drivers/gpu/drm/tegra`, `drivers/gpu/host1x`) | GPL-2.0 |
| `build/android/kernel/patches/*.py` | Linux 7.4-rc5 (tegra-drm, host1x, staging tegra-video VI, Rust binder, alarmtimer, seccomp) | GPL-2.0 |
| `build/kernel-mainline/dts/*-accel.dts` | includes the Surface 2 DTS of `surface-2-arch-linux` (not shipped) | GPL-2.0 |
| `build/android/kernel/*.config` | kernel config fragments (`android-base-6.12.config` is AOSP's fragment) | GPL-2.0 / Apache-2.0 (AOSP) |
| `build/android/camera/build-v4l2loopback.sh` (inline patch) | umlaeute/v4l2loopback | GPL-2.0 |
| `build/android/bluetooth/build-hal.sh` (inline fixes to AOSP sources) | AOSP `btlinux` Bluetooth HAL, android-13.0.0_r83 | Apache-2.0 |
| `build/android/overlay/vendor/etc/vintf/**`, `permissions/*.xml` | AOSP-format manifests; files with an AOSP header keep it | Apache-2.0 |
| `build/android/grate/gralloc/patch-minigbm-yv12.py` | binary patch of GloDroid's minigbm gralloc (`gbm_mesa`) | script MIT; patched library BSD-3-Clause (minigbm) |
| `build/gst-gl/patch-gstgl.py` | GStreamer `gst-libs/gst/gl` | LGPL-2.1+ |

Not copied but required: the base kernel patch set of `sidchintamaneni/surface-2-arch-linux` (MIT repository;
`kernel/patches/apply.sh`, its Python scripts, `.patch` files and `files/ar0330.c`), commit
`77003dce95209aa12854859789359325373aceea`, applied by its `kernel/make-kit.sh` **before** our scripts
(`INSTALL.md` §3.1).

Suggested licensing (to be confirmed by the repository owner): the patches follow their upstream licence;
everything else MIT. Only the files listed above with SPDX headers carry one.

## State of the pieces
- `build/01..06`: the first installer (kernel 5.17 + Phosh), not maintained since 2026-12-22. Historical;
  stage 02 needs the Open-RT images.
- `build/07-build-golden-installer.sh`: captures a working tablet over SSH; cannot be reproduced without one.
- The running Ubuntu system (kernel 7.4-rc5, opentegra, grate Mesa, browser) was assembled on the tablet with
  the scripts in the subdirectories; there is no from-scratch recipe for it yet (`INSTALL.md` §2.2).
- `build/android/`: native Android 13 next to Ubuntu (experiment, 2026-12-25 onwards), reproducible from the
  scripts given the third-party inputs of `INSTALL.md` §1, but only ever run on one tablet.
- `STATUS.md` and `CLAUDE.md` are working notes of one home setup (host names `surface2.lan`, a laptop used as
  USB host), written as a day-by-day log; `STATUS.md` was translated from Polish.
