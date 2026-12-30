# Widevine L3 on native Android 13 (Waydroid LOS 20 arm, 32-bit) — Netflix

State: 2026-12-27. **Works**: Widevine L3 HAL registered, provisioning with Google successful, Netflix 9.96.1 instead of
"This app is not compatible with your device" shows the start screen for logged-out users ("Unlimited movies, TV
shows & more", "Get Started", "SIGN IN"). Playback untested (the user is not signed in to Netflix).

## 1. Where the blob comes from and why this one

Requirements: 32-bit ARM, vendor VNDK 33 (Android 13), no TEE (L3), **ARMv7 code** (Tegra 4 = Cortex-A15).

- **Used: Widevine from Rockchip's Android 13 SDK** (`vendor/widevine`), copy
  https://github.com/khadas/android_vendor_widevine branch `khadas-edge2-android13`, commit
  `7b85318c11a75b3b8ced02ad3085849fe1681395`. AIDL HAL (`android.hardware.drm-service.widevine` + `libwvaidl.so`),
  CDM 17.0.0, "OEMCrypto Level3 Code May 20 2022". The 32-bit `libwvaidl.so` is built as
  `android_vendor.33_arm_armv7-a-neon_cortex-a7` (ELF attributes: `Tag_CPU_arch: v7`, VFPv4, NEON with FMA) — Rockchip
  builds it that way because the same SDK supports Cortex-A7 chips. **[VERIFIED]**
- Integrity: the same git blob ids (`c778058b…` libwvaidl.so, `58b4c8cd…` service) in three independent
  copies of the Rockchip SDK (khadas, `namtso2207/android_vendor_widevine` `namtso-a10-android13`,
  `aosp-rockchip/android_vendor_widevine` `quartz64`). There are no official Google checksums (proprietary blob).
  sha256: `libwvaidl.so` `8a9e06bf2d9c2ed8d07dc9b9e643d6171ab991fdf6afc91954e26d7a1165d2cc`,
  `android.hardware.drm-service.widevine` `3398e854555e6f010f4dadf32d6be551e7b3ddb323b05c449034f9c10327114d`,
  VINTF manifest `adb34d3287da9c24e2d7cd60ffc2ea47ac7d5076beb5c5059f17ff8d95fccf86`. Full list:
  `build/android/images/dl/widevine/README.md`.
- **Rejected: Fairphone 3 from TheMuppets** (`lineage-20` HIDL drm@1.3 and `lineage-21` AIDL, both 32-bit, link
  with nothing missing) — built as `armv8-a`: the code contains ARMv8-only AArch32 instructions (`lda`, `ldab`, `ldaex`/`stlex`,
  among others in the static-initialisation guards of the service itself) → SIGILL on Cortex-A15. The same applies to almost all
  32-bit blobs from newer phones (Qualcomm/MediaTek build the 32-bit vendor for `armv8-a`). **[VERIFIED
  objdump + readelf -A]**. Script for checking candidates: `build/android/widevine/v8scan.sh`.
- Also rejected: `waydroid_script` (`supremegamers`/`WayDroid-ATV` prebuilt; only x86/x86_64/arm64, the armeabi-v7a entry
  commented out), Khadas VIM Android 11 branches (`armv8-a_cortex-a53`).

## 2. Dependencies [VERIFIED]

`libwvaidl.so` NEEDED: `android.hardware.drm-V1-ndk.so libbase.so libbinder_ndk.so libcrypto.so libcutils.so
liblog.so libprotobuf-cpp-lite-3.9.1.so libutils.so libc++.so libc/libm/libdl` — exactly what the image's existing
clearkey HAL already uses; all are in VNDK v33 (`/system/apex/com.android.vndk.current`) or in
`/vendor/lib` (protobuf 3.9.1). All undefined symbols resolved (nm vs. the image). No additional
libraries needed. `liboemcrypto.so` (L1) is loaded via `dlopen` and is absent → the CDM falls back to
the built-in L3 ("Could not load liboemcrypto.so. Falling back to L3" in logcat — this is expected).

## 3. Integration (overlay `/vendor`, `build/android/overlay/vendor/`)

| File | Source |
|---|---|
| `bin/hw/android.hardware.drm-service.widevine` (0755) | Rockchip blob, unchanged |
| `lib/libwvaidl.so` | Rockchip blob, unchanged |
| `etc/vintf/manifest/manifest_android.hardware.drm-service.widevine.xml` | Rockchip blob, unchanged (AIDL drm v1 `IDrmFactory/widevine`) |
| `etc/init/android.hardware.drm-service.widevine.rc` | own, based on Rockchip's: service `vendor.drm-widevine-hal`, class hal, user media, groups media mediadrm drmrpc system, corrected line `interface aidl android.hardware.drm.IDrmFactory/widevine`, `mkdir /data/vendor/mediadrm` |

The "lazy" version is not used (the service runs permanently, ~3.4 MB RSS). Without the VINTF manifest servicemanager rejects
the registration (`Could not find android.hardware.drm.IDrmFactory/widevine in the VINTF manifest`, the HAL ends with
an abort `status=-3`) — that is how the live test from `/data/local/tmp` looked before the restart, which also showed that the code
starts on the Tegra without SIGILL. SELinux is disabled, so labels (`hal_drm_widevine_exec`) are unnecessary.

Procedure: files into the overlay → `a-reboot` → `SKIP_IMAGES=1 ./deploy.sh` → `android-boot`.

**Rollback:** remove the four files above from `overlay/vendor/`, `deploy.sh`, restart Android. Optionally
`rm -rf /android/data/vendor/mediadrm` (L3 certificate and licences).

## 4. Evidence from the tablet (boot 0035)

- `ps`: `media … android.hardware.drm-service.widevine`, `init.svc.vendor.drm-widevine-hal=running`;
  `service list`: `android.hardware.drm.IDrmFactory/widevine`.
- `dumpsys android.hardware.drm.IDrmFactory/widevine`: `default_security_level: 'L3'`, `version_widevine_cdm:
  '17.0.0'`, `version_major_oemcrypto_api: '17'`, `hdcp_level_max: 'Unprotected'`, `provisioning_model:
  'OEMCertificate'`, `system_id: '22593'`.
- logcat (WVCdm) when Netflix starts: `GetProvisioningRequest cert_type = Widevine` →
  `HandleProvisioningResponse response_size = 4908, security_level = L3` → `OpenSession` → `GenerateKeyRequest
  license_type = Offline` → `AddKey key_set_id = ksid…`; `cert….bin` and `ksid….lic` were created in
  `/data/vendor/mediadrm/IDM1013/L3/`.
- Netflix: `uiautomator dump` shows the logged-out screen (texts as above). **Screenshots (`screencap`) are
  black**: Netflix's windows have `FLAG_SECURE` (`dumpsys window`: `fl=… SECURE …`), SurfaceFlinger cuts them out of the screenshot.
  On the screen itself the picture is normal. To check Netflix's state use `uiautomator dump`, not `a-shot`.
- On first start Netflix installed the `twilio` module (split APK) through the Store and restarted its process — this is
  normal.

## 5. Limitations and possible next steps

- L3 + `Unprotected` HDCP: Netflix on L3 usually gives at most 480p (SD); more cannot be had without L1 (TEE,
  impossible here).
- Playback was not tested (not signed in; the user does the sign-in). To check after signing in:
  decoding (Codec2 software H.264 manages ~7 fps at 1080p, but 480p should be feasible), `dumpsys SurfaceFlinger
  --timestats`, CPU load. Netflix may also require a secure video path only with L1 — with L3 it uses
  the ordinary decoder.
- The device still has no Play Protect certification; Netflix 9.96.1 starts anyway. If after signing in it
  refuses to play for that reason, the options are: registering the android_id at https://www.google.com/android/uncertified
  (`google-play.md` §4) or an older official APK version — both are the user's decisions. Impersonating
  another device's certified fingerprint — no.
