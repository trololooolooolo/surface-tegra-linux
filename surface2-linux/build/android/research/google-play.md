# Google Play Store on native Android 13 (Waydroid LOS 20 arm, 32-bit)

State: 2026-12-26. Research and offline preparation (no access to the tablet). Markers: **[VERIFIED]** = checked on the downloaded files / OTA JSONs; **[ASSUMPTION]** = conclusion without a test on the device.

## 1. Recommendation

**Primary route: Waydroid's ready-made `GAPPS` image for `waydroid_arm` as a `system.img` replacement.** It exists, it comes from the same tree as our VANILLA and needs no system overlay (which we do not have anyway).

**Fallback route: Aurora Store 4.8.6** (APK, `adb install`), without Google Mobile Services. A "manual GApps" variant (MindTheGapps 13 arm via a new `/system` overlay) is also described, but I advise against it: it requires changing `init.android` and copying ~50 files by hand.

Why:
- The GAPPS image is built by the same authors, on the same day as VANILLA, and contains the full set (GmsCore, Phonesky, GSF, permission files, sysconfig, default-permissions, overlays, fsverity certificates). Nobody has to guess the file list.
- `/system/framework`, `/system/apex`, `/system/lib`, `/system/bin`, `/system/etc/init` are **bit-for-bit identical** to our VANILLA (`diff -rq`, 0 differences) **[VERIFIED]**. Only the apps, the XML configuration files and `build.prop` change (4 release-name lines + date/fingerprint). Our `/vendor` overlay and `zz-surface2-native.rc` touch nothing that changes.
- SELinux is disabled: the Android kernel is built with `CONFIG_CMDLINE=… selinux=0` (`kernel/out/config`, `kernel/build-android-kernel.sh:56`). Context labels do not matter, `chcon` is not needed **[VERIFIED in the files; init behaviour with selinux=0 – ASSUMPTION, but it already works for VANILLA]**.

## 2. Question 1: does Waydroid publish GAPPS for `arm`? — YES

Source: `https://ota.waydro.id/system/lineage/waydroid_arm/GAPPS.json` (downloaded and parsed; 139 entries, 12 for lineage-20.0).

| | GAPPS (new) | VANILLA (ours) |
|---|---|---|
| File | `lineage-20.0-20260926-GAPPS-waydroid_arm-system.zip` | `lineage-20.0-20260927-VANILLA-waydroid_arm-system.zip` |
| Zip size | 1 105 133 861 B (1.03 GiB) | 688 923 306 B |
| Date (UTC) | 2026-09-26 17:55 | 2026-09-26 23:00 |
| SHA-256 (zip) | `97df844650a19089c33936b1e2d1c79a9443118d75c7cc22dce1d6ef160d788c` (checked after download, matches OTA) | `c36f1298…4152` |
| `system.img` inside | **2 262 921 216 B** (552 471 blocks of 4 KiB, 3 blocks free), ext4 without journal, same FS features as ours | 1 398 947 840 B |
| URL | `https://sourceforge.net/projects/waydroid/files/images/system/lineage/waydroid_arm/lineage-20.0-20260926-GAPPS-waydroid_arm-system.zip/download` | |

- `ro.build.version.incremental`: GAPPS `eng.aleast.20260926.195644`, VANILLA `eng.aleast.20260927.010157` – about 5 h apart; same commit line **[VERIFIED in build.prop]**. Our vendor (`20261022-MAINLINE`) is newer than system anyway; since framework/lib/apex are identical to VANILLA, nothing changes for vendor.
- Older lineage-20.0 GAPPS (also arm): 20260402, 20260312, 20260301, 20250809 … 20250705 (1.10–1.11 GB). No point in using them.
- Vendor OTA: `https://ota.waydro.id/vendor/waydroid_arm/MAINLINE.json`; we do not need a new one.

Downloaded locally (nothing run, nothing mounted; only `unzip` and `debugfs rdump`, read-only):
- `/home/user/surface2-linux/build/android/images/dl/gapps/waydroid-gapps-system-20260926/lineage-20.0-20260926-GAPPS-waydroid_arm-system.zip` (1.1 GB)
- unpacked `…/images/gapps-extract/system.img` (2.26 GB) and a tree for inspection `…/images/gapps-extract/tree` (rdump: no owners and no SELinux labels, as in INVENTORY.md)
- `…/images/dl/gapps/aurora-store-4.8.6/com.aurora.store_78.apk` (10 000 518 B, sha256 `83ead2873f1615e4ac87eafcba80dfb3f8c3969849f05faf1bcebeb9c1be2267`, + `.asc`)
- In total about 1.12 GB downloaded (< 2 GB). `gapps-extract/` can be deleted after deployment (2.2 GB + tree ~2.2 GB).

### What exactly is in GAPPS vs VANILLA (file list diff) [VERIFIED]

Added (Google):
- `product/priv-app/`: **GmsCore** (124.7 MB, with `lib/armeabi-v7a`), **Phonesky** (70.2 MB, with `lib/armeabi-v7a`), GoogleOneTimeInitializer, GooglePartnerSetup, GoogleRestore, GoogleDialer, Velvet (Google app), Turbo (Device Health Services), ConfigUpdater, CarrierServicesGoogle, AndroidSystemIntelligence_Features, AndroidAutoStub, PrivateComputeServices, FamilyLinkParentalControls
- `system_ext/priv-app/`: **GoogleServicesFramework**, SetupWizard (`com.google.android.setupwizard`), GoogleFeedback
- `system/priv-app/GooglePackageInstaller`, `system/app/GoogleExtShared`, `GooglePrintRecommendationService`
- `product/app/`: GoogleContacts, GoogleCalendarSyncAdapter, GoogleLocationHistory, Messages, SpeechServicesByGoogle, **WebViewGoogle + TrichromeLibrary**
- `product/overlay/`: GmsConfigOverlay{ASI,Common,Comms,Geotz,GSA}, GmsSettingsProviderOverlay
- Configuration: `etc/permissions/privapp-permissions-google-system.xml`, `system_ext/etc/permissions/privapp-permissions-google-system-ext.xml`, `product/etc/permissions/{privapp-permissions-google-product,privapp-permissions-google-comms-suite,split-permissions-google-apps,com.google.android.dialer.support}.xml`, `etc/sysconfig/google-hiddenapi-package-allowlist.xml`, `product/etc/sysconfig/{google,asi_features,d2d_cable_migration_feature,turbo,wellbeing}.xml`, `product/etc/default-permissions/default-permissions-google.xml`, `product/etc/preferred-apps/google.xml`, `product/etc/security/fsverity/{gms_fsverity_cert,play_store_fsi_cert}.der`, `product/framework/com.google.android.dialer.support.jar`, `product/usr/srec/en-US/*` (speech recognition data – the biggest ballast).

Removed/replaced relative to VANILLA: ExtShared, PrintRecommendationService, PackageInstaller, StatementService, webview (Lineage), Contacts, OneTimeInitializer, Provision (`com.android.provision.xml`), `com.android.contacts.xml`.

Notes:
- We get much more than the Store alone needs (Velvet, Dialer, Messages, speech, SetupWizard…). They can be disabled later with `pm disable-user` (see §6) – this frees RAM, not storage.
- **WebView is replaced** by `WebViewGoogle` (Chrome/Trichrome, 7.5 MB apk + Trichrome library) – the only change that could affect GLES 2.0 (see risks). **[ASSUMPTION that it works; not checked]**
- `system_ext/priv-app/SetupWizard` is present, so `ro.setupwizard.mode=DISABLED` (identical in both `build.prop`) must still keep it quiet. In Waydroid GAPPS images this works (same build.prop) **[ASSUMPTION]**; fallback plan in §5.

## 3. Question 2: ready-made images vs GApps packages (if done manually after all)

| Package | arm 32-bit, Android 13 | Data |
|---|---|---|
| **MindTheGapps 13.0.0 arm** (s1204IT/MindTheGappsBuilder, SourceForge mirror `wsa-mtg`) | yes | `https://github.com/s1204IT/MindTheGappsBuilder/releases/download/20231028/MindTheGapps-13.0.0-arm-20231028.zip`, **227 684 837 B** (HEAD request), md5 `d525c980bac427844aa4cb01628f8a8f` (from `waydroid_script/stuff/gapps.py`). SourceForge `wsa-mtg/files/arm/` also has 20230323, 20230812, 20230918, 20230920, 20231028, 20240226, 20240619 (13.0.0 arm 20230920/20240619: 227.7 MB), 20241225, 20250330. The GitHub Releases page shows only 14.0.0 and 15.0.0 for 20250330 (arm 247/268 MB) – for A13 the newest known are 20240619 or 20231028. **I did not download it** (limit, and no need since the image exists). |
| **OpenGApps** | no A13; last is 11.0 (`open_gapps-arm-11.0-pico-20220215`). Dead. |
| NikGapps, LiteGapps | not verified (out of scope once a ready-made image was found). |

### How `waydroid_script` (casualsnek) does it [VERIFIED in `stuff/gapps.py`]
Source: https://github.com/casualsnek/waydroid_script (`stuff/gapps.py`), invoked as `sudo python3 main.py install gapps` (option `-a 13`).
1. Android 13 → downloads MindTheGapps 13.0.0 (version 20231028, arm/arm64/x86/x86_64 from GitHub s1204IT) into `gapps.zip`, unpacks to `/tmp/gapps/extract`.
2. `copy_13`: recursively copies the whole `extract/system/*` tree into `<overlay>/system/` via `shutil.copy2` (preserves modes), and for each `.apk` calls `extract_app_lib` (extracts `lib/<abi>` from the APK into a `lib/` directory next to it, because in priv-app Android 13 without `extractNativeLibs` loads from the APK – see below).
3. Does **not** do chmod/chown/SELinux, does **not** touch default-permissions.
4. After the first start: `main.py google` prints the android_id for certification registration.
Waydroid has an overlay on `/system` managed by `waydroid` (`/var/lib/waydroid/overlay`); we do not have one. That is why the ready-made image is simpler.

Smallest working set for the Store (from the MindTheGapps/GAPPS tree): `GmsCore` + `GoogleServicesFramework` + `Phonesky` + `privapp-permissions-google-*.xml` + `sysconfig/google.xml` (+ `google-hiddenapi-package-allowlist.xml`) + `default-permissions-google.xml` + `GmsConfigOverlay*` / `GmsSettingsProviderOverlay` + `fsverity/*.der` + `split-permissions-google-apps.xml`; `GooglePartnerSetup`/`GoogleOneTimeInitializer` also recommended. This is an **[ASSUMPTION from community experience, not tested here]**; it does not matter if we use the ready-made image.

## 4. Question 3: Play Protect certification

Source: https://docs.waydro.id/faq/google-play-certification
1. After the first start of the Store and signing in (GSF must create `gservices.db`), on the tablet, in the sidecar/adb as root:
   ```sh
   sqlite3 /data/data/com.google.android.gsf/databases/gservices.db "select value from main where name='android_id';"
   ```
   (Waydroid documentation: `waydroid shell -- sh -c "sqlite3 /data/data/*/*/gservices.db 'select value from main where name = \"android_id\";'"`; we have no `waydroid shell`, so directly, e.g. via ssh :2222 in the sidecar – adapt to how the sidecar enters Android.)
   **`/system/bin/sqlite3` exists in the GAPPS and VANILLA images** **[VERIFIED: `ls system/bin`]**, so nothing needs to be installed. Result: a long decimal number (e.g. 3xxxxxxxxxxxxxxxxxx).
2. Go to https://www.google.com/android/uncertified (signed in with a Google account; the page requires sign-in – 302 redirect to accounts.google.com checked), paste the ID, register.
3. Wait from a few to a dozen or so minutes, then clear the Store and GMS data (`pm clear com.android.vending`, `pm clear com.google.android.gms`) or just restart Android (`a-reboot`).
Without this the Store shows "Device is not Play Protect certified" and sign-in/installs may be blocked. Note: the ID changes after `pm clear` of GSF or a wipe of `/data` – registration must then be repeated.

## 5. Procedure (primary route)

I assume we do not replace `/data`. Commands on the VM and the tablet are run by the user (I run nothing on the device).

**On the VM:**
1. Keep VANILLA: `cd build/android/images/waydroid && mv system.img system.img.vanilla` (it is not used by `deploy.sh`, which takes only `system.img` and `vendor.img`).
2. `cp ../gapps-extract/system.img system.img` (2 262 921 216 B).
   - Check the sum: `sha256sum system.img` and add it to `SHA256SUMS.extracted`.
   - Optionally `e2fsck -fn system.img` (read-only; expected clean).
3. **Space on the tablet**: the image grows by 0.86 GB (1.40 → 2.26 GB). Before deploying, check `df -h /android` on the tablet (`/android` is on the Ubuntu partition; free space must hold the image + the old image temporarily, if `deploy.sh` copies alongside). Whether `deploy.sh` has a size limit – I did not check; the tmpfs `/x` in the initramfs is only for mount points, not for images (`init.android` mounts the image from `$H$SYSIMG` via loop).
4. `build/android/deploy.sh` (compares sha256, copies only the files that differ); nothing else in the `/vendor` overlay needs changing. A `/system` overlay is **not needed** (init.android mounts system.img `ro` directly, `mount -t ext4 -o ro,noatime $H$SYSIMG $A`).
5. Our own files in the vendor overlay need no changes. There are no permissions or labels to set: everything is in the image, SELinux is disabled.

**On the tablet, first start (`sudo android-boot`):**
6. The first boot will take longer: PackageManager will scan ~40 new system packages (the fingerprint changed; it also differed from VANILLA), dexopt has `pm.dexopt.first-boot=verify`. `.odex/.vdex` are in the image (`oat/arm`), so it should not be terrible. With 2 GB RAM, watch `a-bench`/lmk and OOM in `logs/<n>/`.
7. Check: `pm list packages | grep -E "vending|gms|gsf"`, `settings get global device_provisioned`, `settings get secure user_setup_complete` (both should be 1). If not (Provision is gone from the image!): `settings put global device_provisioned 1; settings put secure user_setup_complete 1`; if Google SetupWizard pops up: `pm disable-user --user 0 com.google.android.setupwizard` (and there is no Lineage Setup). **[ASSUMPTION: to be checked at first start]**
8. Start Play Store, sign in with a Google account. If GMS hangs on the first sign-in – wait a few minutes (loading a 125 MB APK, network via Ubuntu's Wi-Fi).
9. Android_id → registration (§4).
10. Disable what is not needed (saves RAM): `pm disable-user --user 0 com.google.android.googlequicksearchbox` (Velvet), `com.google.android.dialer`, `com.google.android.apps.messaging`, `com.google.android.tts`/`com.google.android.as`/`com.google.android.apps.turbo` (careful with `as` and `gms`). Package names **[ASSUMPTION from known Google packages; verify with `pm list packages`]**.

### Interaction of the `system.img` swap with the existing `/data`
- `/data` is a separate bind-mounted path; the new system can stay on the old data. `packages.xml` will show the fingerprint change: PackageManager will treat it like an OTA – rescan, re-registration of permissions. VANILLA→GAPPS packages do not collide with the data: we add Google packages, and replace `com.android.packageinstaller` etc. with packages of different names (`com.google.android.packageinstaller`, `com.google.android.ext.shared`), so there is no signature conflict.
- A **signature conflict** would only arise if we had previously installed a package with the same name as a system one but a different key (e.g. our own WebView, Google apps from APKMirror). Then: `pm uninstall` that app before the switch, or wipe `/data` (for us this is an experiment, so a wipe is cheap – `rm -rf /android/data/*` from Ubuntu).
- Platform keys: both images are signed with the same Lineage test key (`test-keys`), so the `android` uid (shared) does not change signature **[ASSUMPTION; same builder/same date]**.
- If there is odd behaviour after the first start (e.g. no Launcher, hung dexopt): wipe `/data` and repeat.
- Going back: `mv system.img.vanilla system.img` + `deploy.sh`; the Google account data stays in `/data` (GMS will be unused).

## 6. Fallback route A: Aurora Store (without Google)

- Aurora Store 4.8.6 (versionCode 78), F-Droid: `https://f-droid.org/repo/com.aurora.store_78.apk` (10 000 518 B; a single APK with all ABIs, including `armeabi-v7a` – **checked with `unzip -l`**), signature `https://f-droid.org/repo/com.aurora.store_78.apk.asc`; minSdk Android 6.0. Page: https://f-droid.org/en/packages/com.aurora.store/ .
- Installation without GMS: `adb install com.aurora.store_78.apk` or copy to `/data/local/tmp` and `pm install`. Nothing in the overlay.
- "Anonymous" sign-in via Aurora's dispenser (public, sometimes overloaded / blocked) or your own Google account. Aurora spoofs a device (the device profile can be set to a 32-bit one, e.g. "Generic armeabi-v7a") **[ASSUMPTION from familiarity with the app]**.
- Limitations: no Play Billing purchases without GMS; apps that need GmsCore (maps, FCM notifications, Firebase, Google Sign-In, SafetyNet/Integrity) will not work or will work partially; no automatic background updates without extra configuration; paid apps – only when signed in with your own account that has the purchases (not anonymously).
- Complement: F-Droid (https://f-droid.org/F-Droid.apk) for open-source apps; about 30–50 MB.

### microG – not recommended [VERIFIED in the documentation]
Source: https://github.com/microg/GmsCore/wiki/Signature-Spoofing – microG requires a ROM with signature spoofing support (LineageOS only in the "for microG" builds; plain Lineage / Waydroid VANILLA does not have it). The alternative is patching `services.jar`/Xposed – not on this system. Files: https://github.com/microg/GmsCore/wiki/Downloads (I did not download them).

## 7. Fallback B (not recommended): MindTheGapps 13 arm via a new `/system` overlay

Only if for some reason the GAPPS image drops out.
1. In `init.android` add a second overlay (after `mount … $A` or instead of it): `mount -t overlay -o ro,lowerdir=$X/system-ro,upperdir=$H/android/overlay/system/upper,workdir=… overlay $A`. This requires remounting the system image at `$X/system-ro` and changing the mount order (currently `$A` is the root and everything else is mounted on it); risky, because the order of the `mount --bind` on `$A/data`, `$A/vendor` and `$A/dev` must be preserved.
2. Unpack `MindTheGapps-13.0.0-arm-20231028.zip` (227.7 MB; **I did not check the file list**) and copy `system/*` into `overlay/system/upper/system/` (the `product/` priv-apps have symlinks `/product → /system/product`).
3. Owner root:root, directories 0755, files 0644 (as in `overlay/README.md`; SELinux off).
4. First start and android_id as in §4–5.
Drawbacks: the `system.img` image is 100 % full (2 free blocks), so the overlay's upper is the only place; missing `extractNativeLibs` libraries in priv-app → `waydroid_script` does `extract_app_lib`; this would have to be repeated (APKs in priv-app are mapped from `lib/` in the APK, should work if `extractNativeLibs=false` and the APK is uncompressed; **uncertain**).

## 8. Question 4: how many Play apps still have armeabi-v7a? (honestly)

**I found no public percentage data** (I searched; the results were about ARCore and Google TV). What is known:
- Google's requirement (https://developer.android.com/google/play/requirements/64-bit): apps with native code must ship 64-bit libraries **alongside** 32-bit ("for each native 32-bit architecture you support you must include the corresponding 64-bit"), since 2019. Pure Java/Kotlin apps have no native libraries at all and run on any ABI. That is why **for years almost all** apps on Play had both versions.
- Nothing forces developers to remove 32-bit; Google TV (from 2026-08-01) requires 64-bit, but notes that Play still delivers apps to 32-bit devices (https://android-developers.googleblog.com/2025/08/64-bit-app-compatibility-for-google-tv-android-tv.html).
- Known arm64-only cases: games and apps with large engines (because of size), some banking apps / SDKs. With App Bundles delivery is often per device, so Play will simply not show apps without `armeabi-v7a` on our tablet **[ASSUMPTION]**.
- My estimate (weak): most popular Java/Kotlin apps (readers, messengers, video, tools) will install; **3D games, apps with heavy native code (newer Unity/Unreal versions), with Vulkan/GLES 3.x** – much lower. For a 32-bit-only device with GLES 2.0 I expect "probably the majority, but a sizeable share of native apps drops out". This is a guess, not a number.

## 9. Question 5: risks specific to us

1. **2 GB RAM.** GmsCore, GSF, Phonesky, Velvet, Turbo, Dialer etc. together take hundreds of MB of cold/hot RSS (typically 200–400 MB after sign-in, **[ASSUMPTION without measurement]**). `ro.lmk.*` is set (low=1001, medium=800 – from build.prop). Recommendation: disable unneeded packages (§5.10), add zram if the sidecar does not have it yet, measure `dumpsys meminfo` after the first sign-in. GmsCore alone has a ~125 MB APK + dex in `/data`: it will take ~0.5–1 GB in `/data` after dexopt and updates (the Store updates itself to newer versions in `/data/app`).
2. **GLES 2.0 / llvmpipe.** The Store and GMS are UI drawn by hwui (Skia) in CPU/llvmpipe mode; GLES 3.x is not required by the Store. We set Android 13 `ro.opengles.version` to 2.0 (overlay README). If Google apps require ES3 (Maps/Chrome), they will refuse. **[ASSUMPTION]**: the Store works (the Waydroid image suggests so, but on llvmpipe with ES 3.x). Uncertain for Chrome/WebView.
3. **WebView.** GAPPS replaces `webview` with WebViewGoogle (Trichrome). It needs GL/ES3 for acceleration but can render in software; it is a risk for WebView-based apps (including the Google sign-in in the Store, terms-of-service screens). If WebViewGoogle crashes, consider restoring Lineage `webview.apk` – only via a `/system` overlay or by building an image (not in our setup); the other way out is Aurora (it does not use WebView for anonymous sign-in).
4. **Signatures/signature spoofing**: does not apply to the GAPPS route (official Google APKs); applies to microG – absent.
5. **`ro.setupwizard.mode=DISABLED`** is in `system/build.prop` in both images **[VERIFIED]**. But GAPPS no longer has `Provision` – see §5.7 for how to set `device_provisioned`.
6. **Play Integrity / certification.** The image is `userdebug`, `test-keys`; even after registering the android_id, apps requiring Play Integrity (banks, some games) will refuse. We can do nothing about that.
7. **Storage**: `system.img` 2.26 GB instead of 1.40 GB; GmsCore and Phonesky will grow in `/data`.
8. **First boot**: longer (package scan) and very heavy on CPU/IO – plan a larger sidecar `MAX_MINUTES` than usual.
9. **Location/GPS, camera, microphone** – no HALs (null audio, no camera); apps that need them will work partially.
10. **Not checked**: whether `init.android`/sidecar assumes a size of system.img (loop, free space), whether `zz-surface2-native.rc` disables anything on the `vendor.google.*` side (there are no such services in vendor), whether the sidecar has `sqlite3` in PATH (it is in `/system/bin`).

## 10. Sources
- OTA index: https://ota.waydro.id/system/lineage/waydroid_arm/GAPPS.json , `VANILLA.json`, https://ota.waydro.id/vendor/waydroid_arm/MAINLINE.json
- Waydroid, certification: https://docs.waydro.id/faq/google-play-certification
- Registration: https://www.google.com/android/uncertified
- waydroid_script: https://github.com/casualsnek/waydroid_script , `stuff/gapps.py`
- MindTheGapps builder: https://github.com/s1204IT/MindTheGappsBuilder/releases ; mirror https://sourceforge.net/projects/wsa-mtg/files/arm/
- 64-bit requirement: https://developer.android.com/google/play/requirements/64-bit
- Google TV 64-bit: https://android-developers.googleblog.com/2025/08/64-bit-app-compatibility-for-google-tv-android-tv.html
- Aurora Store: https://f-droid.org/en/packages/com.aurora.store/
- microG signature spoofing: https://github.com/microg/GmsCore/wiki/Signature-Spoofing
