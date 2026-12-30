# Prebuilt 32-bit ARM Android for Surface 2 (Tegra 4, mainline 7.4 armv7 kernel): research

Date: 2026-12-25. Web research plus reading of upstream sources. Nothing was downloaded except small text files (makefiles, rc files, C++ sources) read through `gh api` or googlesource `?format=TEXT`.
Each claim is labelled **[verified]** (read in the source or page, link given) or **[inference]** (my reasoning, not read anywhere).

---

## 0. TL;DR

* **Usable 32-bit prebuilts exist**, and the best one is still maintained: **Waydroid LineageOS 20 (Android 13) `waydroid_arm`**. The system zip is from 2026-09-27 and the vendor zip ("MAINLINE") from 2026-10-22. It is armv7, uses 64-bit binder, ships raw ext4 images, and its vendor has Mesa (llvmpipe, lavapipe, even a `tegra` gallium driver), ANGLE plus SwiftShader-Vulkan ("pastel"), and minigbm/gbm_mesa gralloc.
* Its weak point for a **native** boot: the composer HAL is `hwcomposer.waydroid`, which renders to a Wayland host. There is **no prebuilt armv7 drm_hwcomposer for Android 13** anywhere I found. GloDroid's last armv7 builds (Android 12, v0.7.0) have one, but for vendor API 31.
* **Your kernel is the bigger constraint, not userspace:**
  1. Linux 7.4-rc5 (the local tree `downloads/linux/linux-7.4-rc5`) **no longer has the C binder driver**. Only `CONFIG_ANDROID_BINDER_IPC_RUST` exists, and it `depends on RUST`. That needs rustc ≥ 1.85 and bindgen ≥ 0.71.1; neither is on the VM. ARM32 gets `HAVE_RUST` only for `CPU_LITTLE_ENDIAN && CPU_32v7 && !KASAN`. [verified locally]
  2. Android's network eBPF loader **refuses 32-bit kernels on new Android versions**. Android 14 QPR2+ rejects "32-bit userspace on kernel ≥ 6.2". Android 15 rejects "32-bit kernel ≥ 5.16" and "≥ 6.7". 25Q2/Android 16 rejects any 32-bit kernel. The failure triggers `reboot_on_failure reboot,bpfloader-failed`, i.e. a boot loop. **Android 13 and Android 14 pre-QPR2 have no such check.** [verified in AOSP source, §2b]
* So the practical ceiling with an unpatched loader is **Android 13** (Waydroid LOS20, AndyYan LOS20 a64, TrebleDroid A13) or **Android 14 r17** (TrebleDroid `android_14.0.0_r17` arm32_binder64; AndyYan `lineage-21-pre-qpr2`, still to be confirmed).
* Lowest-risk route to "Android on the tablet": **run the Waydroid arm image under Waydroid on the existing Ubuntu**. It needs only the kernel's Rust binder and no new HALs. Then go native by replacing the composer, audio and health HALs.
* Partial AOSP build in 60–75 GB: **borderline, not recommended for whole images**. It is realistic only for building a handful of vendor modules (drm_hwcomposer, minigbm), and even that needs a trimmed shallow tree and swap for Soong (§4.3).

---

## 1. Candidates

### 1.1 Waydroid LineageOS 20 `waydroid_arm` (Android 13): **best fit**

| Item | Value |
|---|---|
| Android | 13 (LineageOS 20.0). Branches `lineage-17.1`, `lineage-18.1`, `lineage-20`, plus `dev/lineage-23.2` (Android 16, not released for arm) [verified: `gh api repos/waydroid/android_device_waydroid_waydroid/branches`] |
| Arch | `TARGET_ARCH := arm`, `armv7-a-neon`, `TARGET_CPU_VARIANT := generic`, `MALLOC_SVELTE := true` [verified: `waydroid_arm/BoardConfig.mk` on `lineage-20`] |
| Binder | `TARGET_USES_64_BIT_BINDER := true` [verified: common `BoardConfig.mk`] → matches a 32-bit mainline kernel |
| Images | `BOARD_SYSTEMIMAGE_FILE_SYSTEM_TYPE := ext4`, `BOARD_VENDORIMAGE_FILE_SYSTEM_TYPE := ext4`, `TARGET_USERIMAGES_SPARSE_EXT_DISABLED := true` (raw, non-sparse), `BOARD_BUILD_SYSTEM_ROOT_IMAGE := true` (system-as-root), no super.img, no kernel (`TARGET_NO_KERNEL`) [verified]. That is exactly the loop-mount-from-files layout you want. |
| System download | `lineage-20.0-20260927-VANILLA-waydroid_arm-system.zip`, **688,923,306 B**, HTTP 200 [verified by HEAD]: https://downloads.sourceforge.net/project/waydroid/images/system/lineage/waydroid_arm/lineage-20.0-20260927-VANILLA-waydroid_arm-system.zip (a GAPPS variant of about 1.1 GB also exists). Folder: https://sourceforge.net/projects/waydroid/files/images/system/lineage/waydroid_arm/ |
| Vendor download | `lineage-20.0-20261022-MAINLINE-waydroid_arm-vendor.zip`, **72,763,290 B**, HTTP 200 [verified by HEAD]: https://downloads.sourceforge.net/project/waydroid/images/vendor/waydroid_arm/lineage-20.0-20261022-MAINLINE-waydroid_arm-vendor.zip. "MAINLINE" means the vendor for mainline-Linux hosts; "HALIUM_13" (23.5 MB) is for libhybris phones and is irrelevant. Folder: https://sourceforge.net/projects/waydroid/files/images/vendor/waydroid_arm/ |
| Graphics (vendor) | Mesa gallium `r300 r600 nouveau llvmpipe svga virgl radeonsi zink` plus, for arm, `freedreno v3d vc4 etnaviv tegra panfrost lima`. Vulkan `swrast` (lavapipe) `virtio amd broadcom freedreno panfrost`. `libgbm` built. Gralloc: `android.hardware.graphics.allocator@4.0-service.minigbm_gbm_mesa` + `mapper@4.0-impl.minigbm_gbm_mesa`, also `gralloc.gbm` (gralloc0) and gralloc1/2.0 default. Composer: `android.hardware.graphics.composer@2.1-service` + **`hwcomposer.waydroid`**. Software GL: `libEGL_angle`, `libGLESv2_angle`, `vulkan.pastel` (SwiftShader Vulkan) [verified: `device.mk`] |
| Software-rendering switch | Waydroid's host tool sets `ro.hardware.gralloc=gbm` + `ro.hardware.egl=mesa` + `gralloc.gbm.device=/dev/dri/renderD*` when a render node exists. Otherwise it sets `ro.hardware.gralloc=default` + `ro.hardware.egl=swiftshader` [verified: `waydroid/tools/helpers/lxc.py`]. A Waydroid init patch rewrites `egl=swiftshader` to `ro.hardware.egl=angle` + `ro.hardware.vulkan=pastel` when vendor SDK ≥ 33, because "Vendor 33 does not include a swiftshader OpenGL driver anymore" [verified: `android_vendor_waydroid/waydroid-patches/base-patches-33/system/core/0013-init-Substitute-swiftshader-with-angle-pastel-on-ven.patch`]. |
| Board-specific bits to replace for a native boot | `hwcomposer.waydroid` (Wayland client, **must be replaced by drm_hwcomposer**); `audio.primary.waydroid` (PulseAudio via ALSA plugins → replace with tinyalsa/`audio.primary.default` or a USB/ALSA HAL); `android.hardware.health@2.0-service.waydroid`, `light@2.0-service.waydroid`, `gatekeeper.waydroid`, `memtrack.waydroid`, `vendor.waydroid.task@1.0-service`; `init.waydroid.vendor.rc`; the props that the Waydroid host normally injects (`waydroid_base.prop`: `ro.hardware.*`, `ro.opengles.version`, DPI…) must be put in `vendor/build.prop` instead; `system.prop` has `persist.sys.disable_rescue=true` and `import /vendor_extra/build.prop` (harmless) [verified: `system.prop`]. Wi-Fi: Waydroid has no Wi-Fi HAL (the host provides the network), so a Wi-Fi HAL + wpa_supplicant config for nl80211 is needed natively [inference]. |
| Caveats | The `tegra` gallium driver in upstream Mesa is a wrapper around **nouveau** for Tegra K1+ (GK20A). It will not drive Tegra 4's GPU, and if the Mesa loader picks it for `tegra-drm` it will fail [inference from Mesa design]. Force llvmpipe/kms_swrast, e.g. `setenv MESA_LOADER_DRIVER_OVERRIDE kms_swrast` (or `GALLIUM_DRIVER=llvmpipe`) in the allocator/surfaceflinger service rc, or use the ANGLE+pastel path [inference]. |

### 1.2 TrebleDroid (phh) AOSP GSI `arm32_binder64`

[verified: `gh api repos/TrebleDroid/treble_experimentations/releases`]

| Release | Android | Asset | Size | Link status |
|---|---|---|---|---|
| `android_14.0.0_r17` (2023-12-08) | 14 **pre-QPR2** | `system-td-arm32_binder64-ab-vanilla.img.xz` | 546 MB | (same host as below; release exists) https://github.com/TrebleDroid/treble_experimentations/releases/download/android_14.0.0_r17/system-td-arm32_binder64-ab-vanilla.img.xz |
| `ci-20240129`…`ci-20240508` | 14 r17→r37 | same naming | ~550 MB | — |
| `ci-20241016`…`ci-20250415` | 15 r1→r26 | `system-td-arm32_binder64-ab-vanilla.img.xz` | — | blocked by bpfloader (§2b) |
| `ci-20250617` | **16.0.0_r1** | `system-td-arm32_binder64-vanilla.img.xz` | 581,313,652 B | HTTP 200 [verified]; blocked by bpfloader on any 32-bit kernel |
| phh `v416` (2022-11) | 13 ("squeak") | `system-squeak-arm32_binder64-ab-vanilla.img.xz` | 479,058,056 B | HTTP 200 [verified]: https://github.com/phhusson/treble_experimentations/releases/download/v416/system-squeak-arm32_binder64-ab-vanilla.img.xz |
| phh `v313` (2021-10) | 12 ("roar") | `system-roar-arm32_binder64-ab-vanilla.img.xz` | 347 MB | — |

* **System only.** A GSI needs a vendor partition with all HALs (gralloc, composer, audio, health, keymaster…). There is no Tegra vendor, so you would pair it with Waydroid's MAINLINE vendor (vendor API 33) plus a drm_hwcomposer [inference]. A newer system on an older vendor is the normal Treble case. phh GSIs carry many quirks for odd vendors and include old VNDK snapshots ("-old" variant = VNDK 28/29 only) [verified: ci-20250617 notes].
* Image: ext4, `.img.xz` of a raw image [inference: phh GSIs are flashed with `fastboot flash system` after `xz -d`; raw ext4 is what loop-mount needs].
* The Android 16 notes say `arm32_binder64-vanilla-old` "boots on Freebox Player Pop (original vendor)" [verified]. That shows 32-bit A16 userspace works on a real device, but that device runs an old 32-bit **4.x/5.x kernel**, below every bpf cutoff [inference].

### 1.3 AndyYan LineageOS GSI `a64` ("ARM 32-bit with 64-bit binder")

Project: https://sourceforge.net/projects/andyyan-gsi/files/ [verified listing; the naming rule "a64: ARM 32-bit with 64-bit binder" is on the page]

| Folder | Android | a64 file | Size | HEAD |
|---|---|---|---|---|
| `lineage-19.x` | 12L (19.1, 2025-06-06) | `lineage-19.1-20250606-UNOFFICIAL-a64_bvN.img.gz` | 722.7 MB | (listed) |
| `lineage-20-td` | **13** (20.0, 2025-10-21) | `lineage-20.0-20251021-UNOFFICIAL-a64_bvN.img.gz` | **769,291,722 B** | **200** [verified]: https://downloads.sourceforge.net/project/andyyan-gsi/lineage-20-td/lineage-20.0-20251021-UNOFFICIAL-a64_bvN.img.gz |
| `lineage-21-td` | 14 (2025-06-21) | `lineage-21.0-20250621-UNOFFICIAL-a64_bvN.img.gz` | 813.8 MB | (listed; QPR2+ → bpfloader block) |
| `lineage-21-pre-qpr2-td` | 14 pre-QPR2 (2026-12-20, **current**) | `lineage-21.0-20261220-UNOFFICIAL-a64_bvN.img.gz` | **859,782,184 B** | **200** [verified]: https://downloads.sourceforge.net/project/andyyan-gsi/lineage-21-pre-qpr2-td/lineage-21.0-20261220-UNOFFICIAL-a64_bvN.img.gz |
| `lineage-22-light` | 15 | only `gsi_arm64_*` | — | **no a64** [verified] |

`bvN` = vanilla, no root ("bgN" = with GApps). `-vndklite` variants exist (system writable, for vendors without VNDK). Same pairing problem as TrebleDroid: system only.
**To check before use [inference]:** whether `lineage-21-pre-qpr2` really ships the pre-QPR2 `system/bpf` bpfloader and not the QPR2+ `netbpfload`. Run `strings system/bin/netbpfload system/bin/bpfloader | grep -i "64-bit userspace"` after unpacking. LineageOS `lineage-21.0` *does* carry the check (see §2b).

### 1.4 GloDroid: the only prebuilt with armv7 + drm_hwcomposer, but old (Android 12)

[verified: `gh api repos/GloDroid/glodroid_manifest/releases`]
* The last release with **32-bit** sunxi boards is **v0.7.0 (2021-11-24, Android 12)**: `gd-v0.7.0-opi_pc-userdebug.tar.gz` **539,453,578 B, HTTP 200** [verified]: https://github.com/GloDroid/glodroid_manifest/releases/download/v0.7.0/gd-v0.7.0-opi_pc-userdebug.tar.gz . Also `opi_pc_plus` (535 MB), `opi_plus2` / `opi_plus2e` (608 MB).
* v0.7.1 → v0.8.2 (Android 12L/13) dropped all armv7 boards (only opi3, rpi4, pinephone(pro), pinetab, all arm64). GloDroid 2.0 (2023-04) split into per-vendor repos with no armv7.
* `opi_pc` BoardConfig: `TARGET_ARCH := arm`, `armv7-a-neon`, 32-bit apps only. It includes `BoardConfigMainlineCommon.mk`, which sets `TARGET_USES_64_BIT_BINDER := true` [verified: `glodroid_device@v0.7.0/opi_pc/BoardConfig.mk`, AOSP `android-12.0.0_r34/target/board/BoardConfigMainlineCommon.mk`].
* Layout: **super.img with dynamic partitions** (`system system_ext vendor product`, 1.8 GB super), ext4 non-sparse, boot.img header v2 + DTB, A/B off, metadata partition [verified: `common/boardconfig-common.mk`]. To loop-mount you would `lpunpack` super.img into separate images [inference].
* Graphics: Mesa (meson) **only `lima`** gallium; `minigbm_gbm_mesa` allocator/mapper 4.0 + **`hwcomposer.drm` (drm_hwcomposer, GloDroid fork, HWC2 via composer@2.1 passthrough)**, `ro.hardware.hwcomposer=drm` [verified: `common/device-common.mk`]. No llvmpipe, no SwiftShader, no ANGLE. A software EGL would have to be added [inference].
* Board-specific: lima Mesa, sunxi kernel, DTBs, u-boot, Realtek Wi-Fi, tinyhal audio XML, `fstab`, `init.*.rc`, sepolicy, `androidboot.hardware=opi_pc`.

### 1.5 KonstaKANG (Raspberry Pi): **dead for us**

* RPi3 LineageOS 17.1 (Android 10, kernel 4.19, VC4 Mesa 20.x + drm_hwcomposer + minigbm, with a SwiftShader switch via Settings or `rpi3-graphics.sh swiftshader|mesa`): the page says the build is **"no longer available"** and asks people not to mirror it [verified: https://konstakang.com/devices/rpi3/LineageOS17.1]. The same goes for 16.0/15.1/14.1 (AndroidFileHost only).
* RPi4 LineageOS 18.1 and later is **64-bit** ("switch to 64-bit kernel & userspace"), SwiftShader support was dropped, and the build is discontinued [verified: https://konstakang.com/devices/rpi4/LineageOS18/]. LineageOS 23.2 (Android 16, kernel 6.12, Mesa 26.1.1, minigbm in APEX) is arm64 [verified: https://konstakang.com/devices/rpi4/LineageOS23].

### 1.6 Tegra 2/3 Android on a mainline kernel (grouper, Transformers, Ouya): **none found**

postmarketOS and grate-driver run mainline on asus-grouper, tf300t and others, **but no public Android/LineageOS build on a mainline kernel with tegra-drm turned up** in several searches [verified absence in results only; https://wiki.postmarketos.org/wiki/Nvidia_Tegra_2/3/4, https://tuxphones.com/nvidia-tegra-mainline-linux-grate-postmarketos/]. Treat this as non-existent.

### 1.7 Other "Android-x86 for ARM" efforts

* jqssun `android-lineage-qemu` (LineageOS 24 for QEMU/UTM): **arm64only / x86_64 only** [verified: releases v2026.12.17].
* An XDA LineageOS 24.0 port for Galaxy Tab A (Exynos 7870) runs on **mainline 7.3.x**, which proves modern Android runs on 7.x kernels, but it is arm64 [verified via search snippet; the XDA page returned 403].
* postmarketOS once packaged `waydroid-image` for armv7 (17.1, 2021) [verified: https://pkgs.postmarketos.org/package/v21.12/postmarketos/armv7/waydroid-image]. Obsolete; use 1.1.

---

## 2. 32-bit kernel viability by Android version

### 2a. Binder ABI
* The kernel removed the 32-bit binder ABI option in 2018: commit `1190b4e38f97` "ANDROID: binder: remove 32-bit binder interface". The commit text says devices launching with Android P need the 64-bit binder even on 32-bit SoCs [verified: https://lore.kernel.org/lkml/20180504195728.72932-1-maco@android.com/]. A 32-bit mainline kernel therefore speaks only the "64-bit" binder ABI.
* Userspace: up to Android 13, libbinder had a `binder32bit` variant (`-DBINDER_IPC_32BIT=1`), selected by `soong_config.mk` when `TARGET_USES_64_BIT_BINDER != true` and the target is 32-bit [verified: `frameworks/native/libs/binder/Android.bp` at `android-11.0.0_r48`, `-12.0.0_r34`, `-13.0.0_r84`; `build/make/core/soong_config.mk` at `android-12.0.0_r34`]. **At `android-14.0.0_r75` the `binder32bit` variant is gone** [verified], so every Android 14+ build uses the 64-bit ABI.
  → For A ≤ 13 you need builds with `TARGET_USES_64_BIT_BINDER := true` (`arm32_binder64`, `a64`, Waydroid arm, GloDroid). Plain `arm`/`a` GSIs **will not** work.
* **Kernel side (new and important):** in the local 7.4-rc5 tree, `drivers/android/Kconfig` contains only `ANDROID_BINDER_IPC_RUST` (`depends on MMU && NET && RUST`) and `ANDROID_BINDER_DEVICES`. The C `binder.c` is gone, and `drivers/android/binder/` holds only `*.rs` plus `rust_binderfs.c` [verified locally]. arm gets `select HAVE_RUST if CPU_LITTLE_ENDIAN && CPU_32v7 && !KASAN` [verified: `arch/arm/Kconfig:139`]. Minimum tools: rustc 1.85.0, bindgen 0.71.1 [verified: `scripts/min-tool-version.sh`]. The current tablet config has no `CONFIG_RUST`. Whether Rust binder has been exercised on 32-bit ARM is unknown; treat it as a risk [inference].
* binderfs: the Rust driver registers fs type `binder` and creates `binder,hwbinder,vndbinder` from `binder.devices` [verified locally]. Android 11 and 13 `init.rc` already do `mount binder binder /dev/binderfs stats=global` and symlink `/dev/binder*` [verified: `system/core/rootdir/init.rc` at both tags]. No userspace change is needed.

### 2b. eBPF loader: the hard version gate
In AOSP source (`packages/modules/Connectivity/.../NetBpfLoad.cpp`, `system/bpf/bpfloader/BpfLoader.cpp`):

| Android | Loader | Bitness rule | Status on 32-bit 7.4 |
|---|---|---|---|
| 13 (`android-13.0.0_r84`) | `system/bpf/bpfloader` | none; only "CRITICAL FAILURE LOADING BPF PROGRAMS" if programs fail the verifier | **OK** [verified] |
| 14 r1 / r17 (pre-QPR2) | `system/bpf/bpfloader` | none found | **OK** [verified at both tags] |
| 14 QPR2+ (`android-14.0.0_r75`, LineageOS `lineage-21.0`) | `netbpfload` | `if (isUserspace32bit() && isAtLeastKernelVersion(6, 2, 0)) { ALOGE("64-bit userspace required on 6.2+ kernels."); return 1; }` | **boot loop** [verified] |
| 15 (`android-15.0.0_r36`) | `netbpfload` (Tethering APEX) | `isAtLeastV && isKernel32Bit() && kernel ≥ 5.16` → fail (except TV); `isKernel32Bit() && kernel ≥ 6.7` → fail | **boot loop** [verified] |
| 16 / 25Q2+ (`android16-release`, `main`) | same plus `isKernel32Bit() && isAtLeast25Q2` → "Android 25Q2 requires 64 bit kernel." | **boot loop** [verified] |

Failure is fatal: the `bpfloader` service has `reboot_on_failure reboot,bpfloader-failed` in Android 13 and 14 [verified: `bpfloader.rc`, `netbpfload.rc`].
Workarounds for ≥ A14 QPR2 [inference]: binary-patch or rebuild netbpfload (it sits in the Tethering APEX; a preinstalled APEX can be re-signed with your own key since apexd trusts the key bundled in the preinstalled APEX, but verify that); or a kernel patch that makes `uname -r` report < 6.2 (hacky; also affects other version checks). Neither is worth it as a first step.

### 2c. Old userspace on a much newer kernel
* **ashmem**: no `drivers/staging/android` in 7.4 [verified locally; ashmem was removed from staging in 5.18 per my knowledge, inference]. Android 11–13 libcutils only uses memfd when **`sys.use_memfd=true`** (default false) and `ro.vndk.version` is valid [verified: `libcutils/ashmem-dev.cpp` at A11/12/13]. → Set `sys.use_memfd=true` in vendor build.prop. `CONFIG_MEMFD_CREATE=y` is already set.
* **ION** removed upstream (5.11) [knowledge]. Modern gralloc (minigbm, gbm_mesa) and codec2 use **dma-buf heaps**. `CONFIG_DMABUF_HEAPS{,_SYSTEM,_CMA}=y` are already in the tablet config [verified locally].
* **cgroups**: 7.4 has `MEMCG_V1` and `CPUSETS_V1` as separate options. The tablet config has `# CONFIG_MEMCG_V1 is not set` and `# CONFIG_CPUSETS is not set` [verified]. Android 13's `cgroups.json` expects memcg (v1 at `/dev/memcg`), cpuset, cpuctl, blkio, and lmkd wants **PSI** (`# CONFIG_PSI is not set`) [inference: standard Android requirements]. Enable `PSI`, `CPUSETS`+`CPUSETS_V1`, `MEMCG_V1`, `CGROUP_SCHED`/`FAIR_GROUP_SCHED`, `BLK_CGROUP`.
* **Other config the Android side needs but the current tablet kernel lacks** [verified missing in `build/kernel-mainline/accel/config`; requirement = inference/standard Android base config]: `BPF_JIT`, `SW_SYNC` (SurfaceFlinger fences are fine with SYNC_FILE; SW_SYNC is used by tests and some HALs), `UHID`, `FUSE_FS` (required for /sdcard since A11), `USERFAULTFD` (optional, ART GC), `SECURITY_SELINUX` (Android init loads policy even when permissive), `F2FS`/`EROFS` (only if the images use them; Waydroid uses ext4), `ZRAM` (module present).
* **incremental-fs** is only in Android Common Kernels. Android treats it as optional (adb incremental install, Play) [inference].
* Proof that 7.x works in general: the LineageOS 24 / mainline 7.3 Exynos port (§1.7, arm64), and Waydroid LOS20 running on current desktop kernels (64-bit) [inference from project activity].

---

## 3. Software rendering on a KMS-only device

### Recipes in current use
1. **ANGLE on SwiftShader-Vulkan ("pastel")**: Google's own path since vendor API 33 (no SwiftShader GLES anymore). Properties: `ro.hardware.egl=angle`, `ro.hardware.vulkan=pastel`; plus `ro.hardware.gralloc=…`, `ro.hardware.hwcomposer=…` [verified via the Waydroid patch above]. `debug.hwui.renderer` defaults to `skiagl`; `skiavk` is possible on pastel, but skiagl over ANGLE is the tested path [inference].
2. **Mesa llvmpipe (GLES) / lavapipe (Vulkan)** with `ro.hardware.egl=mesa`, gralloc `minigbm_gbm_mesa` (gralloc4, `ro.hardware.gralloc=minigbm_gbm_mesa`) or `gbm` (gralloc0, `gralloc.gbm.device=/dev/dri/card0|renderD128`) [verified: Waydroid `lxc.py`, GloDroid `device-common.mk` comments listing `ro.hardware.gralloc=minigbm|gbm`, `ro.hardware.hwcomposer=drm|drm_minigbm`]. Usually faster than SwiftShader on ARM; one (x86) report measured llvmpipe ~46 fps vs SwiftShader ~5 fps on the same demo [verified: https://groups.google.com/g/swiftshader/c/QKcxP0e-PTA/m/5mGeI7oJDAAJ; not ARM].
3. **Composer:** **drm_hwcomposer** (`hwcomposer.drm`, HWC2 passthrough or the newer AIDL composer service). With no GPU, SurfaceFlinger does client composition through RenderEngine (GLES on llvmpipe/ANGLE) into one gralloc buffer, and drm_hwcomposer flips it on a KMS plane. drm_hwcomposer needs **atomic KMS + PRIME import of gralloc dma-bufs + addFB2**. tegra-drm offers atomic and PRIME [inference]; scanout of non-contiguous buffers relies on the Tegra SMMU being enabled for display, otherwise gralloc must allocate from CMA (`CMA_SIZE_MBYTES 256` already set) [inference].
   * Allocation: minigbm `main` has **no Tegra backend any more**. Its dumb-buffer list is `evdi komeda marvell meson nouveau radeon sun4i-drm synaptics udl vkms (+rockchip/mediatek)` [verified: chromium minigbm `dumb_driver.c`]. A one-line `INIT_DUMB_DRIVER(tegra)` patch needs a rebuild [inference]. Alternatively, gbm_mesa with Mesa forced to `kms_swrast` (dumb buffers on `card0`) via `MESA_LOADER_DRIVER_OVERRIDE=kms_swrast` in the allocator/SF service rc, which needs no rebuild [inference, needs testing]. Waydroid's Mesa contains the `tegra` gallium driver, which would otherwise be auto-picked and fail (it wraps nouveau) [inference].
   * Dumb buffers only: works, as long as the buffers can be mmapped by the CPU renderer (they can) and imported by drm_hwcomposer (same device) [inference].
4. The project's grate Mesa (GLES 2.0) cannot be used: Android's HWUI/RenderEngine and the CDD expect GLES 3.x / Vulkan in practice, and grate would need an Android build [inference].

### Performance
No published 1080p software-rendered Android UI figures for Cortex-A15/A53 were found [verified absence]. KonstaKANG only notes that SwiftShader "hurts graphics performance" [verified]. Estimate [inference]: 4× A15 @ ~1.7–1.9 GHz with llvmpipe at 1920×1080 should give a usable but laggy launcher/settings (roughly 10–25 fps for simple scrolls, worse with blur/animations). Mitigations: lower density/resolution via `wm size 1280x720` or `ro.sf.lcd_density`, disable animations, `ro.config.low_ram`-style tweaks, keep `debug.sf.latch_unsignaled=1` (Waydroid already sets it).

---

## 4. Recommendation

### Ranking

**#1: Waydroid LOS20 arm (Android 13), system 689 MB + MAINLINE vendor 73 MB**
* Why: maintained (Oct 2026), armv7 + binder64, raw ext4 system/vendor (perfect for loop-mount), software GL (llvmpipe, lavapipe, ANGLE+pastel) and gbm/minigbm gralloc already inside, Android 13 passes the bpf gate, and it is designed to run on a generic mainline kernel.
* **Step A (fastest, highest probability of reaching the launcher):** Waydroid on the existing Ubuntu: `waydroid init -f -i <dir with system.img, vendor.img>`, using the existing X/XFCE session through a nested Wayland compositor (e.g. weston/cage) [inference]. Kernel: `CONFIG_RUST` + `ANDROID_BINDER_IPC_RUST` (rustc ≥ 1.85, bindgen ≥ 0.71.1 on the VM), `PSI`, `MEMCG_V1`, cgroups, `FUSE_FS`, `UHID`. No HAL work. Set `ro.hardware.egl=angle`/`vulkan=pastel` or mesa/llvmpipe through `waydroid prop` / `waydroid_base.prop`.
* **Step B (native, Android-x86 style):** keep system.img as is. In vendor.img replace or add: `hwcomposer.waydroid` → **drm_hwcomposer** (must be built, see 4.3); gralloc tuned for tegra-drm (minigbm dumb patch, or gbm_mesa + kms_swrast override); audio HAL (`audio.primary.default` tinyalsa or `audio.usb`); health HAL (`android.hardware.health-service.example`/default); Wi-Fi HAL + `wpa_supplicant` for nl80211 `mlan0` (+ firmware path `/vendor/firmware` or kernel firmware loading from the Linux rootfs); `init.<hw>.rc` with `sys.use_memfd=true`, `ro.hardware.*`, `ro.sf.lcd_density`, density/size props; `fstab` for the loop-mounted images; vendor SELinux policy (start permissive). Your initramfs: loop-mount system (system-as-root) + vendor, bind /data, `switch_root` to Android init.

**#2: GSI system (Android 13 or 14 pre-QPR2) + Waydroid MAINLINE vendor**
* Systems: AndyYan `lineage-20.0-20251021-UNOFFICIAL-a64_bvN.img.gz` (769 MB, live), AndyYan `lineage-21.0-20261220-UNOFFICIAL-a64_bvN.img.gz` (860 MB, live; **verify the bpfloader strings first**), TrebleDroid `android_14.0.0_r17` `system-td-arm32_binder64-ab-vanilla.img.xz` (546 MB), phh v416 A13 (479 MB, live).
* Same vendor work as #1-B. Benefits: Treble GSI quirk handling and a slightly newer system. Costs: one more compatibility layer (system 14 on vendor 33, VINTF matrix); generic GSI props (phh "Treble app" settings) instead of Waydroid's tuned ones.

**#3: GloDroid v0.7.0 `opi_pc` (Android 12, 539 MB, live)**
* The only armv7 prebuilt that already contains **drm_hwcomposer + minigbm_gbm_mesa** as a matched system+vendor. It is the fallback if building drm_hwcomposer proves impossible. Cost: Android 12 (2021), super.img → `lpunpack`; Mesa is lima-only, so a software EGL must be added (copying ANGLE/pastel or llvmpipe from the Waydroid A13 vendor into an A12 vendor risks LLNDK/VNDK symbol mismatches) [inference]; sunxi init/fstab/sepolicy/Wi-Fi/audio all to replace. Its `hwcomposer.drm.so` (vendor API 31) could also be tried inside the Waydroid vendor 33, though VNDK linkage may break [inference].

Not recommended or dead: KonstaKANG RPi3 (removed), RPi4 builds (64-bit), AndyYan LOS22 (no a64), TrebleDroid A15/A16 arm32 (blocked by bpfloader on 32-bit ≥ 6.7 kernels), Tegra mainline Android (doesn't exist), jqssun qemu (no arm32), postmarketOS waydroid-image (2021).

### 4.3 Partial build with 60 GB on /home + 22 GB on /, 15 GB RAM

Quoted data:
* Google: "400 GB … (250 GB to check out + 150 GB to build)", 64 GB RAM minimum [verified: https://source.android.com/docs/setup/start/requirements].
* `--depth=1`: Android 10 depth-1 sync ~18 GB of `.repo` vs ~46 GB full [verified: https://www.mail-archive.com/android-building@googlegroups.com/msg02628.html]. Android 12 depth=1 ~20 GB download vs 80 GB [verified via search snippet: malbolgee/handson README]. From android-14.0.0_r29 a default sync pulls ~900 GB because blob history is no longer depth-1; use `--depth=1` or `--partial-clone` [verified: https://www.mail-archive.com/android-building@googlegroups.com/msg03825.html].
* AOSP 13 "builds fine with 32 GB" RAM; Soong parsing uses ~40–50 GB on AOSP 15 [verified: https://aospandaaos.github.io/build-server.html].
* Community estimate: LineageOS 18.1–20 shallow checkout + out/ ≈ 300 GB [verified only as a search snippet, GitHub issue williamchenghu/android_device_360_QK1505#5; unconfirmed].

Assessment [inference, unmeasured]:
* Shallow LineageOS 20 / AOSP 13 checkout: `.repo` ~25–30 GB plus checked-out tree ~50–60 GB, so **~75–90 GB before any build**. A `out/` for one 32-bit userdebug target adds **~60–100 GB**. **Full images do not fit in 60–75 GB.**
* A **trimmed manifest** (remove `prebuilts/*` for other host/target arches, `prebuilts/clang` versions not used, `device/*`, `kernel/prebuilts`, `cts`, `external/chromium-webview` prebuilts, emulator, `developers/*`, docs; keep the build system, the clang/rust/go prebuilts actually used, `frameworks/native`, `hardware/interfaces`, `system/*`, `external/{drm_hwcomposer,minigbm,libdrm,mesa3d}`) can plausibly get the source to ~30–40 GB. But Soong still parses every `Android.bp` that remains. Missing dependencies need `ALLOW_MISSING_DEPENDENCIES=true`, and A13 Soong analysis will exceed 15 GB RAM, so add ≥ 16–24 GB of swap on `/` (which also eats the 22 GB there). Building **only modules** (`m hwcomposer.drm android.hardware.graphics.allocator@4.0-service.minigbm_gbm_mesa …`, then copying the .so files into the Waydroid vendor.img) would keep `out/` to maybe 15–30 GB. Total ~50–70 GB: **borderline but conceivable**; expect a day of trimming iterations.
* Cheaper alternative to look at before any AOSP checkout [inference]: GloDroid's **`aospext`** approach (builds meson/cmake projects such as Mesa, drm_hwcomposer and minigbm against an AOSP sysroot), or building drm_hwcomposer with the NDK plus headers/stub libs pulled from the Waydroid vendor/system images. drm_hwcomposer depends mainly on libdrm, libsync, libutils/libcutils/liblog, libhardware and the composer HIDL/AIDL libs, all of which exist as .so files in the prebuilt images.
* **Verdict:** stay with prebuilt images (Waydroid #1). Build only the drm_hwcomposer (+ optionally minigbm-with-tegra-dumb) modules, preferably out-of-tree. Do not attempt a vendorimage build in this disk budget.

### Disk needed on the tablet / VM for the prebuilt route
Waydroid system.img unpacked ≈ 2–2.5 GB, vendor.img ≈ 0.2–0.3 GB, data.img 4–8 GB [inference]. On the VM, < 4 GB is needed to download and unpack the candidate images.
