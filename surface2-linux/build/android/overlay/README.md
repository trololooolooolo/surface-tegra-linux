# Vendor overlay for the native (non-LXC) boot of Waydroid LOS 20 on the Surface 2

`vendor/` here is copied by `../deploy.sh` to `/android/overlay/vendor/upper/` on the tablet
(root-owned, dirs 0755, files 0644). The initramfs mounts overlayfs **read-only** on Android's
`/vendor`: lower = `vendor.img` (loop, ro), upper = that directory, work = `/android/overlay/vendor/work`.
A file in upper replaces the file of the same path in `vendor.img`. Nothing is deleted, so there are no
whiteouts (if one is ever needed: a 0/0 character device, `mknod <path> c 0 0`, created on the tablet).
The system image is not overlaid; everything Waydroid-specific in `/system` is neutralised from
`/vendor/etc/init/zz-surface2-native.rc` with `override` service stanzas.

| File (in `/vendor`) | Status | Why |
|---|---|---|
| `lib/hw/hwcomposer.drm.so` | added | drm_hwcomposer from GloDroid v0.7.0 opi_pc (sha256 `d8bae43c…dc3c`), links cleanly against VNDK 33 (`../images/HWC-COMPAT.md`); selected by `ro.hardware.hwcomposer=drm` instead of `hwcomposer.waydroid` (which needs a Wayland host). |
| `waydroid.prop` | replaced (was `# Dummy prop files`) | Props the Waydroid host normally injects (`make_base_props`): `sys.use_memfd`, `persist.waydroid.uevent`, gralloc/EGL/HWC selection, DRM node (`gralloc.gbm.device`, `vendor.hwc.drm.device` = `/dev/dri/card1`, rewritten at boot by the initramfs if tegra-drm gets another number), density 213, `ro.opengles.version`, `debug.stagefright.ccodec=0`, `ro.adb.secure=1`/`ro.debuggable=0` (as Waydroid sets them), audio HAL `ro.hardware.audio.primary=waydroid` + `waydroid.pulse_runtime_path=/run/user/1000/pulse` (served by the sidecar, see below; the initramfs substitutes `default` = null HAL when `/android/no-audio` exists). |
| `waydroid.prop.angle` | added | Plan B: identical except `ro.hardware.egl=angle` + `ro.hardware.vulkan=pastel`. Switch with `PROPS=waydroid.prop.angle` in `/android/config` (initramfs binds it over `waydroid.prop`) or by copying it over `upper/waydroid.prop`. |
| `etc/init/zz-surface2-native.rc` | added | (1) `export GBM_ALWAYS_SOFTWARE 1`, `LIBGL_ALWAYS_SOFTWARE 1`, `MESA_ANDROID_NO_KMS_SWRAST 1` in early-init (init's environment is inherited by every service and by zygote's apps): Mesa's `tegra` gallium driver is a nouveau wrapper and cannot drive Tegra 4; GBM uses kms_swrast dumb buffers on the KMS node, EGL is pure llvmpipe and opens no DRM node (so no app can become DRM master before the composer). (2) `vendor.hwcomposer-2-1` override: `user system`, no `--desktop_file_hint` (init.waydroid.rc runs it as `user host`, a uid that only exists with a Waydroid host). (3) `vendor.graphics.allocator-4-0` enabled / `vendor.gralloc-2-0` disabled unconditionally (minigbm gralloc 4 is what drm_hwcomposer needs). (4) `vendor.audio-hal` back to stock `user audioserver` (init.waydroid.rc: `user host`; the process still ends up uid 1000, gid 1041). (5) `vendor.audio-hal-2-0`, `vendor.camera-provider-2-4` (from init.waydroid.rc, binaries absent) disabled. |
| `etc/vintf/manifest.xml` | replaced | Same as vendor.img minus `vendor.waydroid.{clipboard,display,window}`: nothing serves them without hwcomposer.waydroid, and SurfaceFlinger (Waydroid patch 0006) calls `IWaydroidDisplay::getService()`, which blocks forever for a declared-but-absent HIDL service (undeclared → returns null at once; the patch handles null). `vendor.waydroid.task` stays (served from /system). |
| `etc/vintf/manifest/gbm_mesa.allocator@4.0.xml`, `gbm_mesa.mapper@4.0.xml` | replaced (were empty stubs) | Static copies of `manifest.disabled/*`: allocator 4.0 (hwbinder) + mapper 4.0 (passthrough) declared, matching the services that run. The allocator rc's early-init bind-mounts become no-ops. |
| `etc/vintf/manifest/gralloc1.xml` | replaced by an empty manifest | allocator 2.0 / mapper 2.1 are not running, so they must not be declared (a declared absent HAL makes clients wait). |
| `etc/ueventd.rc` | added (vendor had none; imported by `/system/etc/ueventd.rc`) | `dma_heap/linux,cma`, `dma_heap/reserved`, `sw_sync` 0666 system:graphics. `/dev/dri/*` 0666 root:graphics, input, snd already come from the system rules. |
| `bin/hw/android.hardware.drm-service.widevine` (0755), `lib/libwvaidl.so` | added | Widevine **L3** DRM HAL (AIDL `android.hardware.drm.IDrmFactory/widevine`, CDM 17.0.0) from Rockchip's Android 13 SDK (`khadas/android_vendor_widevine` @ `7b85318c`, sha256 `3398e854…114d` / `8a9e06bf…d2cc`; sources and cross-checks in `../images/dl/widevine/README.md`). Built `armv7-a-neon cortex-a7` (the LineageOS/Qualcomm 32-bit blobs are `armv8-a` and SIGILL on the Cortex-A15). Needs only VNDK 33 libs already in the image (`android.hardware.drm-V1-ndk`, `libbinder_ndk`, `libcrypto`, `libprotobuf-cpp-lite-3.9.1` from `/vendor/lib`). No `liboemcrypto.so` → the CDM uses its built-in L3; provisioning and licences go to `/data/vendor/mediadrm/IDM1013/L3/`. Required by Netflix (without it: "not compatible with your device"). |
| `etc/init/android.hardware.drm-service.widevine.rc` | added | Starts it as `vendor.drm-widevine-hal` (class hal, user media, groups media mediadrm drmrpc system; always running, ~3.4 MB RSS) and creates `/data/vendor/mediadrm` once `mediadrm` runs. Own copy of Rockchip's rc with the AIDL `interface` line corrected (`android.hardware.drm.IDrmFactory/widevine`) and `task_profiles` instead of `writepid`. |
| `etc/vintf/manifest/manifest_android.hardware.drm-service.widevine.xml` | added | Declares AIDL `android.hardware.drm` v1 `IDrmFactory/widevine`. Required: servicemanager refuses to register an undeclared VINTF-stability service (`status=-3`, the HAL aborts), and the framework only enumerates declared instances. Rollback for all Widevine files: delete these four files, `deploy.sh`, reboot (`/data/vendor/mediadrm` can stay or be removed). |
| `usr/idc/Vendor_03eb_Product_843c.idc` | added | maXTouch 03EB:843C (hid-over-i2c; the kernel already sets INPUT_PROP_DIRECT): `touch.deviceType = touchScreen`, `device.internal = 1`, orientation-aware. |

| `bin/hw/android.hardware.bluetooth@1.1-service.btlinux` (0755), `lib/android.hardware.bluetooth@1.0.so`, `lib/android.hardware.bluetooth@1.1.so` | added | Bluetooth HCI HAL (HIDL 1.1) on the kernel's HCI user channel: AOSP 13 `btlinux` built here (`../bluetooth/build-hal.sh`, NDK clang + AOSP libc++ headers, links the image's VNDK libs; packet callbacks into a dead client are checked instead of aborting; sha256 `8700d9cd…1069`). The two interface libs are copies from `/system/lib` (not in VNDK). hci0 is attached by the sidecar. Details and hashes: `../research/bluetooth.md`. |
| `etc/init/android.hardware.bluetooth@1.1-service.btlinux.rc` | added | Service `btlinux-1.1` (class hal, user bluetooth, groups bluetooth net_admin net_bt_admin, NET_ADMIN SYS_NICE, as AOSP). |
| `etc/vintf/manifest/android.hardware.bluetooth@1.1-service.btlinux.xml` | added | Declares HIDL `android.hardware.bluetooth@1.1::IBluetoothHci/default`. |
| `etc/permissions/android.hardware.bluetooth_le.xml` | added | BLE feature (`android.hardware.bluetooth` comes from the image). |
| `etc/ueventd.rc` (two lines) | extended | `/dev/video*`, `/dev/media*` 0660 system:camera (the system rules have none; the external camera HAL runs as cameraserver). |
| `etc/external_camera_config.xml` | replaced | Vendor copy with `<ignore>` ids 0, 1, 2 (tegra-vde, raw VI outputs): the HAL uses only the MJPEG v4l2loopback nodes video10/11 fed by the sidecar's `s2cam` (`../research/camera.md`). |

Outside `vendor/`: `../overlay/btservices/app/Bluetooth@TQ3A.230901.001/Bluetooth.apk` (from the LineageOS 20 GSI
`a64_bvN` 20251021, same build ID TQ3A.230901.001; sha256 `9c19c7d4…dfbf`) is pushed by `deploy.sh` to
`/android/overlay/btservices` and overlaid read-only onto `/system/apex/com.android.btservices` by the initramfs.
Rollback of all Bluetooth files: delete them (and `/android/overlay/btservices`), `deploy.sh`, reboot; or
`touch /android/no-bt`.

Not touched (and why): `init.waydroid.vendor.rc` (its only action needs `/dev/host_hwbinder`, absent);
health/sensors/light/power/vibrator `.waydroid` HALs (stubs, no host needed as far as can be seen
offline); Waydroid's `/system/etc/init/init.waydroid.rc` `on post-fs-data mkdir ... host` lines only log
an error. No Wi-Fi HAL for Android (the sidecar owns Wi-Fi).
VINTF consistency: composer 2.1 (served by the composer service with hwcomposer.drm), allocator 4.0 +
mapper 4.0 (minigbm_gbm_mesa), audio 4.0 (audio.service + `audio.primary.waydroid.so`), drm AIDL `IDrmFactory/clearkey` (lazy, stock) + `IDrmFactory/widevine`
(overlay, always running), the rest unchanged.

## Sound

`audio.primary.waydroid.so` (in vendor.img, unchanged) is Waydroid's PulseAudio HAL: alsa-lib (`/vendor/lib/libasound.so`,
config `/vendor/usr/share/alsa`) opens its `pulse` PCM, i.e. `/vendor/lib/libpulse.so`, with `PULSE_RUNTIME_PATH` taken
from `waydroid.pulse_runtime_path`. Output: 48 kHz stereo S16 (`audio_policy_configuration.xml`, unchanged), input
16 kHz. The server is the sidecar's PipeWire (`../boot/sidecar/audio.sh`, `../boot/README.md`), socket
`/run/user/1000/pulse/native` in Android's `/run` tmpfs. libpulse insists on owning that directory (mode 0700, owner =
the HAL's uid:gid = 1000:1041 here), so the sidecar creates it with the owner of the running HAL. Without a server the
HAL retries ~2.3 s on every write (AudioFlinger's mixer thread stalls, nothing else does), hence the null HAL for
`/android/no-audio`. The HAL reports no presentation timestamps (AudioFlinger `Timestamp stats: err=…`).
