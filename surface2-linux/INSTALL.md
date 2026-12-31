# Surface 2: installing Linux and native Android — what we know, what we did, what is missing

This is a guide for another **Microsoft Surface 2** owner. It is written from the notes
(`STATUS.md`, `CLAUDE.md`, the READMEs under `build/`) and from the scripts in this directory.
**Everything here was done on one single tablet.** No step has been repeated on a second device;
steps marked **(untested elsewhere)** are known to work only on that one unit, steps marked
**(never run)** were not executed in the form written here.

The paths in the scripts (`/home/user/surface2-linux`, `surface@surface2.lan`, `id_surface`,
`192.0.2.x`) are placeholders for your own machine, tablet and key (see the top-level `README.md`).

---

## 0. Read this first

- **Surface 2 only.** Tegra 4 (T114), USB APX PID **`0955:7335`**. The **Surface RT** (Tegra 3,
  `0955:7130`) is a different SoC: nothing here applies to it, and a T114 payload must never be sent to
  a `7130` device (or the other way round). `boot-surface2.sh` refuses to talk to the wrong PID; keep
  that check in anything you derive from it.
- **Installing to the eMMC wipes Windows RT.** The Ubuntu installers repartition the internal eMMC
  (p1 FAT32 ESP, p2 ext4 root). Back up whatever you need first.
- **Way back:** Microsoft's Surface 2 recovery image (BMR; a zip with a complete Windows RT 8.1 system —
  ours was `Surface2_BMR_60.2.19.0.zip`), downloaded from Microsoft's Surface recovery-image page and
  written to a USB stick as Microsoft describes. We never had to restore, so the restore is **untested**.
  The Secure Boot unlock (§2.1) is permanent.
- **Type Cover:** on our unit the cover is physically dead (no detection interrupt at all; it did not work
  under Windows either), so everything was built for touch plus an on-screen keyboard. Whether a working
  cover is detected by our kernel is unknown (the `i2c-hotplug-gpio` path exists but could never be exercised).
- Nothing in this repository is a finished distribution: it is scripts and patches plus a log of what
  worked on one tablet.

## 1. What you have to obtain yourself

None of the following is redistributed here. Checksums are those of the files we used.

| What | Where from | Notes / sha256 |
|---|---|---|
| Secure Boot unlock ("Yahallo") | the procedure and tools of `dxmxzj/surface2-revival` (https://github.com/dxmxzj/surface2-revival, `unlock-usb/`), see `resources/REFERENCES.md` | permanent |
| Boot files (`bootarm.efi`, `test.efi`, `boot.efi`, BCD, `cmdline.txt`) | `surface-2-rpi-bookworm-bootfiles.zip` from the community sources in `resources/REFERENCES.md` (Open-RT mirror https://files.open-rt.party/Linux/) | Microsoft's boot manager + an EFI-stub kernel; the BCD decides which `.efi` runs |
| Golden DTB for the 5.17 kernel | `tegra114-microsoft-surface-2.dtb` (22487 B) from `surface2-revival/boot/` | other DTBs gave a black screen or an IRQ storm on 5.17 |
| Wi-Fi/Bluetooth combo firmware `FP62_WIN7 14.62.17.p215` | the Windows RT Marvell driver `mrvlsd8797.sys` from your own Surface recovery image / Windows RT install; we cut the firmware out of that driver | our `sd8797_uapsta_p215.bin`: `97cc4df3d978db1485c3531c13749cc91d12eae7570c38edeabfd2dd9e6d8b74`. The extraction is **not scripted here (open item)**. Only this firmware gives UART Bluetooth; linux-firmware's `sd8797_uapsta.bin` gives Wi-Fi only |
| Linux 7.4-rc5 source | the kernel.org release-candidate tarball `linux-7.4-rc5.tar.gz` (the exact download URL was not recorded) | our copy: `f0571c1b8c3d456aba382c78b3e797ff586532074f06a4650bf4a5347c490899` |
| Base kernel patch set, Surface 2 DTS, config fragment | `sidchintamaneni/surface-2-arch-linux` (MIT), https://github.com/sidchintamaneni/surface-2-arch-linux, commit **`77003dce95209aa12854859789359325373aceea`**, directory `kernel/` | not copied here, see §3.1 |
| grate Mesa | https://github.com/grate-driver/mesa, commit `4621b88ee2e0f2cdbcb76d9f14eda4922c0123f4` | §3.3 |
| grate libdrm | https://github.com/grate-driver/libdrm, commit `c2656a3308de94136053f0284451ba2724f11a8a` | unmodified (Android build) |
| grate tests (optional) | https://github.com/grate-driver/grate, commit `d4f95540de060b1b2e25cd4494021c4e036c1ef8` | `build/grate3d/10-grate-tests-glsltest.py` adds a tool to it |
| xf86-video-opentegra | grate-driver's `xf86-video-opentegra`, base commit `9be4b4a` | `build/opentegra/opentegra-surface2.patch` |
| Waydroid LineageOS 20 **system**, GAPPS variant (in use) | https://sourceforge.net/projects/waydroid/files/images/system/lineage/waydroid_arm/ → `lineage-20.0-20260926-GAPPS-waydroid_arm-system.zip` | `97df844650a19089c33936b1e2d1c79a9443118d75c7cc22dce1d6ef160d788c` (matches Waydroid's OTA JSON https://ota.waydro.id/system/lineage/waydroid_arm/GAPPS.json) |
| … or the VANILLA system (no Google apps) | same directory, `lineage-20.0-20260927-VANILLA-waydroid_arm-system.zip` | `c36f1298165c572c803c0d76ed6086d37e7639dbb3d8bcec0f5e16984e494152` |
| Waydroid **vendor** | https://sourceforge.net/projects/waydroid/files/images/vendor/waydroid_arm/ → `lineage-20.0-20261022-MAINLINE-waydroid_arm-vendor.zip` | `c3e903a28f5e42c48a6e9bd6af5f70d9762a635cdddde1608e10c2622e6a78d5` |
| drm_hwcomposer and minigbm gralloc for the vendor overlay | GloDroid v0.7.0: https://github.com/GloDroid/glodroid_manifest/releases/download/v0.7.0/gd-v0.7.0-opi_pc-userdebug.tar.gz (built from Apache-2.0 sources) | tarball `e14430b4469687c852ae99526357ed5ad1400b639d2a5aa957ffceabf5749402`; `hwcomposer.drm.so` and `libminigbm_gralloc_gbm_mesa.so` (+ its allocator/mapper services) come from its vendor partition; the minigbm library is then patched by `build/android/grate/gralloc/patch-minigbm-yv12.py` |
| Widevine L3 HAL (only for DRM video, e.g. Netflix) | Google's proprietary CDM as shipped in a Rockchip Android 13 SDK mirror: https://github.com/khadas/android_vendor_widevine commit `7b85318c` (the armv7-a build) | `libwvaidl.so` `8a9e06bf2d9c2ed8d07dc9b9e643d6171ab991fdf6afc91954e26d7a1165d2cc`, `android.hardware.drm-service.widevine` `3398e854555e6f010f4dadf32d6be551e7b3ddb323b05c449034f9c10327114d`. Check the blob's licence terms yourself. `build/android/research/widevine.md` |
| `Bluetooth.apk` (missing in Waydroid's btservices APEX) | the LineageOS 20 GSI of the same build id: https://sourceforge.net/projects/andyyan-gsi/files/lineage-20-td/ → `lineage-20.0-20251021-UNOFFICIAL-a64_bvN.img.gz`, file `system/apex/com.android.btservices/app/Bluetooth@TQ3A.230901.001/Bluetooth.apk` | gz `62551575a4134813274ed2b255bc695523e8b5dd991b53269c7019227cb65e4e`, apk `9c19c7d494699b64fa20fea16029efaf11a7c67b37b4a01bd44f8143780bdfbf`. `build/android/research/bluetooth.md` |
| AOSP sources for the Bluetooth HAL | android.googlesource.com, tag `android-13.0.0_r83` (projects listed in `build/android/bluetooth/build-hal.sh`), plus Ubuntu's `hidl-gen` package | Apache-2.0 |
| v4l2loopback (camera bridge) | https://github.com/umlaeute/v4l2loopback (commit in `research/camera.md`) | GPL-2.0 |
| Android NDK r26d | `https://dl.google.com/android/repository/android-ndk-r26d-linux.zip` | `eefeafe7ccf177de7cc57158da585e7af119bb7504a63604ad719e4b2a328b54` |
| Rust toolchain for the Android kernel | rustup (rustc 1.101), `bindgen-cli` 0.72, libclang ≥ 17 (we used 18 from the PyPI `libclang` wheel) | installed privately in `build/android/toolchain/` |
| VLC for Android (optional; the only player here that does 1080p30) | VideoLAN, `VLC-Android-3.7.1-armeabi-v7a.apk` | `a6a7f940e4bd190c9a70f3f0dc97c1c402c10200af20edac7a1d452b24abd8a0` |

## 2. Ubuntu on the eMMC

### 2.1 Boot chain (done once, untested elsewhere)

UEFI with Secure Boot permanently off → Microsoft's `bootarm.efi` → BCD entry → `test.efi` → `boot.efi`
(an EFI-stub Linux kernel) → command line built into the kernel (`CONFIG_CMDLINE_FORCE`; `dtb=<file>`
names the DTB on the ESP) → ext4 root on `/dev/mmcblk0p2`. Unlock Secure Boot with the surface2-revival
procedure first. (The older U-Boot-over-RCM path, `boot-surface2.sh` / `boot-method.md`, is parked:
nvflash hangs after "started".)

### 2.2 Honest state of reproducibility

- The system we actually use — **Ubuntu 26.04 + XFCE on kernel 7.4-rc5 "accel"** (tegra-drm, the patched
  opentegra X driver, grate Mesa in `/opt/grate`, the GPU browser, VLC shim, Bluetooth, charger logger) —
  exists only as a **golden capture of our tablet**: `build/07-build-golden-installer.sh` pulls the running
  root filesystem over SSH and packs it into an installer initrd. It cannot be run without a working
  tablet, and the capture itself is not published (it is a full system image with our state in it).
- `build/01`…`06` build an **older, different system from scratch**: Ubuntu 26.04 armhf + Phosh on the
  Open-RT **5.17** kernel, as a two-tier USB installer (`initrd` < 50 MB plus `rootfs.tar.gz` as separate
  files on a FAT32 stick; monolithic images make the Surface UEFI read USB for minutes). Not maintained
  since 2026-12-22; stage 02 needs the Open-RT images. This is the only from-scratch recipe here.
- **There is no from-scratch recipe for the current system yet (open item).** It would take, all of which
  exists as separate pieces in `build/`:
  1. a debootstrap rootfs (stage 01) with XFCE, LightDM, Onboard, NetworkManager and PipeWire instead of
     Phosh — stage 03's package list must be rewritten; the golden system's package list is not exported;
  2. the 7.4 kernel and its modules (§3.1) and `build/kernel-mainline/tablet/install.sh` (kswitch, X driver
     selection, kernel guard, `surface2-accel-display.service`);
  3. `build/overlay/` and the runtime fixes of `resources/surface2-revival/README.md` §2/§5 (Wi-Fi unit,
     `mlan0` power save off, HDMI PHY calibration, `RebootWatchdogSec=5s`);
  4. grate Mesa built on the tablet into `/opt/grate` (`build/grate3d/`), the patched `xf86-video-opentegra`
     (`build/opentegra/`), the patched `libgstgl` (`build/gst-gl/`), the VLC shim (`build/vlc-fix/`), the browser
     (`build/browser/`), `build/bt/`, `build/charger/`, `build/touch/`, `build/xfce/setup-xfce.sh`;
  5. the p215 firmware as `/lib/firmware/mrvl/sd8797_uapsta.bin` (for Bluetooth; change firmware only across
     a reboot, never by reloading `mwifiex_sdio` on a running system — the chip does not come back).

### 2.3 Installing the 5.17 + Phosh system from scratch (untested elsewhere)

Follow `build/README.md`: run stages 01–06 on an x86 Linux host (`debootstrap qemu-user-static
binfmt-support systemd-container mtools ntfs-3g`), copy `out/media/` to a FAT32 (MBR) stick, boot the
tablet from it (Volume-DOWN + Power); the installer verifies the archive, counts down (hold Power to abort)
and wipes the eMMC. The result has user `surface` (lock PIN `1234`, passwordless sudo, SSH by key only:
the installer puts `~/.ssh/id_surface.pub` into the `authorized_keys` of **both `surface` and `root`**).

## 3. Building the pieces

### 3.1 Kernel 7.4-rc5 for Ubuntu ("accel")

```sh
tar xzf linux-7.4-rc5.tar.gz; K=$PWD/linux-7.4-rc5
S2A=/path/to/surface-2-arch-linux        # checkout of commit 77003dce95209aa12854859789359325373aceea
# (a) base: kernel/patches/apply.sh, the Surface 2 DTS (kernel/dts/*.dts + dts Makefile),
#     tegra_defconfig + kernel/surface2.config, first build ("kit"):
$S2A/kernel/make-kit.sh "$K" kit
# (b) ours on top: build/kernel-mainline/patches/*.py + the accel DTS, CMA 256 MB, panel as a module:
K="$K" surface2-linux/build/kernel-mainline/build-accel.sh "--set-val CMA_SIZE_MBYTES 256" "--module DRM_PANEL_SAMSUNG_LTL106HL02"
```

- `apply.sh` needs `git` (it uses `git apply` for three `.patch` files; that also works outside a repository).
- Without the second argument the panel driver silently becomes built-in; a built-in tegra-drm hangs the boot.
- The resulting configuration of our build: `build/kernel-mainline/accel/config`.
- On the tablet: `kswitch` (`build/kernel-mainline/kit/kswitch`) manages the ESP; `kswitch try <efi>` boots a
  kernel once, a hang + power cycle returns to the default kernel. gr2d/gr3d must stay `power/control=on`.

### 3.2 Kernel for Android (same tree, second configuration)

```sh
build/android/boot/mk-initramfs.sh                        # -> boot/out/initramfs.cpio (busybox from build/installer/bb)
INITRAMFS=$PWD/build/android/boot/out/initramfs.cpio build/android/kernel/build-android-kernel.sh
```

- Needs the tree from §3.1 configured and built (it starts from `build/kernel-mainline/accel/config`),
  ≥ 1.5 GB free space, and a Rust toolchain that passes `make rustavailable` (binder exists only in Rust in
  7.4; `RUST_BINDER=auto|0|1`). A private toolchain in `build/android/toolchain/` is picked up automatically.
- Applies `build/kernel-mainline/patches/*.py`, then `build/android/kernel/patches/*.py`. The `tegra_gem_*`
  scripts form a chain, each editing code added by the previous one:
  `tegra_gem_cached_mmap_param` → `tegra_gem_fault_around` → `tegra_gem_cached_yuv` → `tegra_gem_cached_dumb`
  (and `host1x_cache_gather_mappings` after `host1x_bo_pin_lookup_per_bo`). Until 2026-12-30 the script
  applied them alphabetically, which only worked on an already-patched tree; it now applies the explicit
  `ORDER=` list first and the rest afterwards.
- Merges the AOSP fragment `android-base-6.12.config` (minus a few lines) and `android-extra.config`;
  `LOCALVERSION=-surface2-android`; SELinux compiled in but off (`selinux=0` in the built-in command line).
  The same kernel boots Ubuntu whenever `/android/next` is absent.
- The Android patches land in the **shared** tree; the script swaps the tree's `.config` and restores it on
  exit, so the next Ubuntu build compiles them too where the Ubuntu config builds that code. The Ubuntu
  kernel running on our tablet was built **before** the VI/host1x fixes (§5).
- `build/android/camera/build-v4l2loopback.sh` must run right after the kernel build (out-of-tree module
  against `kernel/out/config`; it patches v4l2loopback's MJPEG frame size inline).

**Replay check (2026-12-30).** Pristine extract of `linux-7.4-rc5.tar.gz` → `apply.sh` (commit `77003dce`) →
accel DTS → `build/kernel-mainline/patches/*.py` → `build/android/kernel/patches/*.py` in the new order → a
second pass of everything (idempotence; no errors). Compared file by file with our working kernel tree:
all source files identical except `arch/arm/boot/dts/nvidia/Makefile` and the three Surface 2 `.dts` files,
which come from `make-kit.sh`'s DTS step (not part of the replay; the working tree's copies are byte-identical
to `surface-2-arch-linux/kernel/dts/`). Everything else present only in the working tree is build output.
In the old alphabetical order on a pristine tree `tegra_gem_cached_yuv.py` and `tegra_gem_cached_dumb.py` fail.

### 3.3 grate Mesa

- **Ubuntu:** grate-driver/mesa `4621b88e` + `git apply build/grate3d/20-grate-driver.patch` +
  `python3 build/grate3d/01-c23-once.py <mesa>` (build fix for glibc ≥ 2.41) reproduces our tree exactly
  (checked 2026-12-30, every tracked file compared; `02-`/`03-*.py` are already contained in the patch and are
  no-ops). It is built and installed on the tablet into `/opt/grate`; `build/grate3d/sync.sh` shows how we
  pushed sources into a meson build tree on the tablet (that tree's configuration is not part of this export —
  open item). GLES 2.0 only; Chromium and GTK 4 need GLES 3.0.
- **Android:** `build/android/grate/build.sh` with NDK r26d in `build/android/grate/ndk/`. It copies the Ubuntu
  tree above and libdrm, applies `patches/mesa-0001…0015`, builds libdrm statically and Mesa's grate driver
  for API 33 armv7; output in `out/vendor/lib/` (copy into `build/android/overlay/vendor/lib/`) plus the test
  program `out/test/eglt`. `audit.sh` checks the libraries against the image's LLNDK/VNDK. Details:
  `build/android/grate/README.md`. These patches are **not** ported back to the Ubuntu driver.

### 3.4 Other Android components

- **Bluetooth HAL:** `build/android/bluetooth/build-hal.sh` (AOSP `btlinux` HIDL 1.1 HAL; NDK clang with AOSP's
  own libc++ headers; HIDL headers from `hidl-gen`; links against the extracted Waydroid system tree).
- **Camera bridge:** `build/android/camera/build.sh` (`s2cam`; needs `turbojpeg.h` + `libturbojpeg.so` from
  Ubuntu's `libturbojpeg0-dev` in `camera/sysroot/`).
- **libs2fastm** (llvmpipe variant only): `build/android/fastm/README.md`; the bionic stub libraries it links
  against are tiny binaries and not exported.
- **minigbm YV12 fix:** `build/android/grate/gralloc/patch-minigbm-yv12.py` patches GloDroid's
  `libminigbm_gralloc_gbm_mesa.so` (only the script is published).
- **Vendor overlay** (`build/android/overlay/`, see its README): our `.prop`, `.rc`, VINTF and permission
  files are here; the binaries listed in §1 (hwcomposer, minigbm, grate libraries, Bluetooth HAL, Widevine HAL)
  you add yourself, plus `overlay/btservices/app/Bluetooth@TQ3A.230901.001/Bluetooth.apk`.

## 4. Android next to Ubuntu (untested elsewhere)

Android runs from files on the Ubuntu root; no repartitioning. The detailed description is
`build/android/boot/README.md`.

```
/android/system.img, vendor.img      Waydroid images (raw ext4, unpacked from the zips), loop-mounted read-only
/android/overlay/vendor/upper        overlay for /vendor (from build/android/overlay/vendor)
/android/overlay/btservices/         Bluetooth.apk overlay for the btservices APEX
/android/data/                       Android's /data
/android/kernel/, /android/modules/  boot-android.efi (+ config, dtb, kernel.release) and its modules
/android/sidecar/                    the sidecar scripts, bin/ helpers, modules/v4l2loopback.ko
/android/logs/<n>/                   logs of each Android boot
/android/config                      KEY=VALUE, read (never sourced) by the initramfs and the sidecar
/usr/local/sbin/android-boot         Ubuntu side: checks, arms the one-shot boot, reboots
```

`/android/config` (defaults: `build/android/boot/config.default`): `MAX_MINUTES` (minutes until the sidecar
reboots to Ubuntu, default 12), `PROPS` (`waydroid.prop` = llvmpipe, `waydroid.prop.grate` = GPU — what we use,
`waydroid.prop.angle` = rejected plan B), `SYSTEM_IMG`, `VENDOR_IMG`, `LOGICAL` (`native`, `1280x720`, `960x540`:
display-controller scaling; the density in the prop file must match: 213/142/107), and the sound keys
`AUDIO_DIGITAL`, `AUDIO_SPEAKER`, `AUDIO_HEADPHONE`, `AUDIO_CAPTURE`, `AUDIO_INPUT_MODE`.

Steps, as we ran them from the build machine while the tablet ran Ubuntu:

```sh
build/android/deploy.sh             # images (sha256-compared), overlay, sidecar, android-boot, kernel + modules
                                    # env: TABLET=user@host KEY=~/.ssh/key SKIP_IMAGES=1; needs passwordless sudo
ssh <tablet> sudo android-boot --check
ssh <tablet> sudo android-boot      # writes /android/next, `kswitch try boot-android.efi`, reboots ONCE
```

`kswitch setup` must have been run once on the tablet, and the ESP must hold `s2-mainline-accel.dtb`.
`android-boot` refuses below 31 % battery. The Android kernel's initramfs consumes `/android/next`; without it
(and after any hang + power cycle) the tablet boots Ubuntu. Back to Ubuntu: `a-reboot`, the `MAX_MINUTES`
watchdog, or a power cycle. Android is **always a one-shot boot**.

**The sidecar** is a process tree from the Ubuntu root that keeps running next to Android (chroot, root,
`oom_score_adj -1000`): watchdog, logs, Wi-Fi (`mwifiex` loaded once; credentials generated in RAM from
NetworkManager's connection files), DHCP, network for Android, PipeWire for sound, Bluetooth attach, cameras,
zram swap, `tune_android` (animations off, error dialogs hidden, `performance` governor, screen always on).

**Security: the sidecar starts Ubuntu's `sshd` on port 2222** (all interfaces, i.e. your Wi-Fi LAN), with
Ubuntu's host keys and users' `authorized_keys` and `UsePAM=no`. Whoever holds a key Ubuntu accepts — our
installers put the installer's key into `root`'s `authorized_keys` as well as `surface`'s — gets a **root
shell** next to Android, and `a <cmd>` runs commands as root inside Android. To switch it off, create the file
`/android/no-ssh` from Ubuntu before `android-boot` (added 2026-12-31, not yet tested on the tablet): you then
lose the helpers below and depend on the watchdog (`MAX_MINUTES`, unless `/android/stay` exists) or a power
cycle to get back to Ubuntu. Android runs with SELinux off.

Helpers in `/android/sidecar/bin` (on the PATH of the sidecar's ssh): `a [cmd]`, `a-shot file.png`, `a-reboot`,
`a-audio`, `a-bench` (Settings scrolling), `a-bench-drawer`, `a-crc` (display-controller frame CRCs).

Control files in `/android/`:

| File | Effect |
|---|---|
| `stay` | no automatic reboot to Ubuntu (remove it again!) |
| `reboot-now` | hard reboot at once |
| `no-net` | no veth/dnsmasq network for Android (the sidecar keeps its own Wi-Fi and sshd) |
| `no-audio` | no PipeWire in the sidecar, null audio HAL (not checked with a full boot) |
| `no-zram` | no zram swap |
| `no-ssh` | the sidecar does not start `sshd` on port 2222 (no remote shell; untested) |
| `no-bt` | no `hciattach`, no Bluetooth.apk overlay, no BT permission grants |
| `no-camera` | no camera modules / v4l2loopback / s2cam |
| `no-blank` | no idle blanking (see below); the power button then does nothing |
| `camera-on` | offer the cameras on the llvmpipe variant too (on by default with `PROPS=*.grate`) |
| `camera-test` | store raw test frames of both sensors in the log directory |
| `no-tune` | skip `tune_android` |
| `no-performance` | keep the `schedutil` governor |
| `no-cached-mmap` | llvmpipe variant without `tegra_drm.cached_mmap=1` |
| `cached-dumb` | GPU variant with `tegra_drm.cached_dumb=1` — abandoned experiment (no gain, breaks CPU/GPU coherence) |

Android's network: a veth pair `eth0` (Android) / `s2eth` (sidecar, 10.0.9.1) with `dnsmasq`; Android shows
**Ethernet**, not Wi-Fi.

## 5. What works and what does not (Android on our unit, December 2026)

| Area | State | Numbers (from `STATUS.md`) |
|---|---|---|
| Boot | LineageOS 20 (Android 13, armv7), GAPPS image, to the launcher | `boot_completed` in ~100 s; `/android` ~1.6 GB |
| Graphics, GPU variant (`waydroid.prop.grate`, 1920×1080) | grate GLES 2.0 in SurfaceFlinger and apps; WebView on the GPU | Settings scrolling 51 fps (≈ 57 fps with the corrected `a-bench` of 2026-12-28 — old and new a-bench figures are not comparable); app drawer 44–53 ms per frame; Wikipedia in the Jelly browser median 38–40 ms per frame |
| Graphics, llvmpipe variant | software rendering | Settings 31 fps, app drawer 250–300 ms per frame at 1080p; 50 fps at `LOGICAL=960x540` (blurry) |
| Video | system software H.264: 720p30 smooth, 1080p ~7 fps. **VLC 3.7.1 with hardware acceleration off: 1080p30 smooth** (9 late frames of ~450, 144 % CPU). 1080p60 impossible in software | YouTube app at the 480p30 it chose: 30.0 fps (after the audio fix); 720p in the YouTube app not measured |
| Netflix | plays with Widevine **L3** (HDCP unprotected) | 960×540, 24 Hz, 24.5–25.1 fps |
| Google Play / GMS | Play Store installs apps, sign-in works; see known problems | ~890 MB used after boot with several Google apps disabled |
| Sound | speaker playback (Waydroid's Pulse HAL → PipeWire in the sidecar); internal mics need mixer `Input Mode` = Digital | first sound after 30 s of silence ~0.5–0.75 s late; recording in Android, headphones, A/V sync in VLC untested |
| Bluetooth | switches on, scanning finds devices, survives Ubuntu→Android | **pairing untested**; scanning cuts Wi-Fi to ~4.5 MB/s (from 12.5) and raises ping to ~110 ms |
| Cameras | rear OV5693 and front AR0330 live preview in Aperture (GPU variant), photos saved | 14–15 fps preview; rear orientation flags `s2cam -r -m` (top/bottom flip, verified by the user); VIDEO mode in Aperture does not start; llvmpipe variant untested since the minigbm fix |
| Touch | maXTouch as a direct touchscreen | used interactively; no dedicated test |
| Network | Ethernet over veth through the sidecar | Wi-Fi belongs to the sidecar |

Known problems / not done:

- **Google apps close themselves:** GMS enforces the missing Play Protect certification
  (`UncertifiedDeviceActivity`). Registering the GSF android_id at https://www.google.com/android/uncertified
  did not change `uncertified_status=1` after several check-ins — unresolved (`research/google-play.md`).
- **Idle blanking is backlight-only (added 2026-12-31):** `build/blank/s2blank` switches the backlight off after
  5 minutes without touch or buttons (not while a video plays) and back on at the next touch, which is not
  passed to the app; on Android the power button blanks at once (`BLANK_SEC` in `/android/config`), on Ubuntu
  it is `surface2-blank.service` (`IDLE=` in `/etc/default/surface2-blank`). Checked over ssh, including a
  wake-up by an event on the real touch device; not yet confirmed by eye or with the physical button. Only the
  backlight is saved: the SoC keeps running.
- **The panel itself cannot be turned off, no suspend:** the panel stays black after a second enable (any mode
  change, screen off/on), so the sidecar keeps the screen on and `tegra-drm` gets its parameters at insmod.
- 1080p H.264 only through VLC's own decoder; the hardware decoder (tegra-vde) cannot do CABAC.
- Camera VIDEO mode; preview colours confirmed in daylight on the front camera only.
- SELinux disabled, Play Protect uncertified, userdebug/test-keys image.
- One-shot boot only; Ubuntu is always the default.
- The **Ubuntu** kernel on our tablet lacks the VI capture-leak fixes (`tegra_vi_stop_spin_fence_leak.py`,
  `tegra20_vi_one_raw_stream.py`) and the host1x pin/gather patches; the Android grate patches (0001–0015) are
  not in the Ubuntu driver.
- SwiftShader/ANGLE (`waydroid.prop.angle`) crashes SurfaceFlinger; the wallpaper service is kept disabled
  (it makes every layer GPU-composited and doubles the app drawer frame).
- Rust binder on 32-bit ARM needed two fixes (`binder_free_buffer_u64.py`, `binder_pending_frozen_compat.py`);
  the cached-app freezer is off.

## 6. Security and legal notes

- Proprietary pieces you must obtain yourself; none are in this repository: Microsoft's boot files, UEFI and
  Wi-Fi/Bluetooth firmware, Google's Widevine CDM, Google's apps (GAPPS image). The Waydroid, GloDroid and GSI
  binaries are open source but are distributed by their projects, not by us.
- The tablet runs development images: SELinux off, userdebug Android, a root-capable ssh on port 2222 while
  Android runs, passwordless sudo in Ubuntu. Do not treat it as a trusted device.
- Licences: our own scripts and documents MIT (`LICENSE`); patches follow the licence of what they patch — see the
  table in `PUBLISHING.md`.
- No warranty. Unlocking and flashing can brick a tablet; the Secure Boot unlock is permanent.
