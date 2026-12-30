# Surface 2 cameras in native Android 13 (kernel 7.4-rc5)

State: 2026-12-29 (boots 38–43). Result: §7.

## 1. Facts (correction of the 2026-12-27 entry in STATUS.md) [VERIFIED]

The entry "no VI/CSI driver for Tegra114 and no sensors in the DTS" was **out of date**: since 2026-12-21 the tree
`downloads/linux/linux-7.4-rc5` has a port of the cameras from the UniSphere Systems kit (GPL-2.0) done in the
`resources/surface-2-arch-linux` project (patches `kernel/patches/tegra114_vi.py`, `ov5693_24mhz.py`,
`ar0330_driver.py`, description in `kernel/UNISPHERE-PORT.md`):

- `drivers/staging/media/tegra-video/`: compatible `nvidia,tegra114-vi` (Tegra20 registers, `tegra20_vi_soc`) and
  `nvidia,tegra114-csi` (`tegra114_csi_soc`: port B takes its lanes from the CIL-C block, pad calibration through a separate
  `mipi@700e3000`, clocks csi + cilab/cilcd/cile). `CONFIG_VIDEO_TEGRA=y` in both kernels.
- DTS (`tegra114-microsoft-surface-2.dts`, inherited by `-accel.dts`): on I2C3 (`i2c@7000c500`)
  **rear OV5693** `camera@36` (`ovti,ov5693`, CSI-A, 2 lanes, 419.2 MHz, reset BB7, powerdown EE1) and **front
  AR0330** `camera@10` (`onnn,ar0330`, CSI-B, 2 lanes, 320 MHz, reset BB3, vaa supply via GPIO S1); MCLK
  24 MHz = `vi_sensor` (pll_p/17) through the `csus` gate on pin `cam_mclk_pcc0`.
- Sensor drivers: `ov5693` is in mainline (+ 24 MHz patch), `ar0330.c` is a port of the Rockchip 4.4 driver
  from the UniSphere kit (one mode from the Windows tables, RAW10). In the Android kernel both are **modules**
  (`CONFIG_VIDEO_OV5693=m`, `CONFIG_VIDEO_AR0330=m`, + `v4l2-cci`), and Android has no module loader → until
  now nobody loaded them (hence only "Fixed dependency cycle" and "Failed to create device link" in dmesg
  — both harmless).
- After `insmod` (sidecar): `ar0330 2-0010: Detected AR0330 sensor, id 0x2604`; `media-ctl -p` on `/dev/media1`
  (`tegra-video`, `platform:54080000.vi`): `ov5693 2-0036` → `channel@0` → `54080000.vi-output-0` = `/dev/video1`,
  `ar0330 2-0010` → `channel@1` → `vi-output-1` = `/dev/video2`. Formats: rear `BG10` 2592x1944 and 1296x972,
  front `BA10` 2320x1544 and 1160x772 (30 fps). Controls: exposure, analogue_gain, (rear) digital_gain,
  test_pattern, vertical_blanking. `v4l-utils` (media-ctl, v4l2-ctl) were already installed in Ubuntu.
- Every capture ends with `tegra-csi 54080800.csi: MIPI calibration failed: -110` in dmesg, but frames
  arrive (AR0330: `stream stop: frame_count … (28.6 fps)`).
- In-memory format: one 16-bit word per pixel, 14-bit value split 7+7 bits (UniSphere's discovery):
  `v10 = ((((w >> 8) & 0x7f) << 7) | (w & 0x7f)) >> 4`. Confirmed with the test pattern (colour bars perfect
  with this unpacking and Bayer order BGGR rear / GRBG front).

## 2. First frames [VERIFIED, images in `build/android/camera/samples/`]

- `test_pattern=2` (both sensors): perfect vertical colour bars → the whole sensor → CSI → VI → memory path works
  (`front-ar0330-testpattern-1160x772.png`, `rear-ov5693-testpattern-1296x972.png`).
- A real image from the front camera (the tablet lay screen up): a room scene
  (`front-ar0330-s2cam-580x386.jpg`, through `s2cam` with AE/AWB). The rear camera faced the table → dark noise
  (`rear-ov5693-…-facing-table.jpg`). The light sensor read 0 lx (evening).
- Converting raw files: `build/android/camera/raw2png.py IN W H OUT.png BGGR|GRBG` (2x2 binning,
  black level, grey world, gamma).

## 3. CMA memory problem

VI has no IOMMU in this configuration (`CONFIG_ARM_DMA_USE_IOMMU` disabled), vb2-dma-contig buffers come from CMA
(256 MB). After a few minutes of an Android session CMA is clogged with movable pages that cannot be
migrated: `cma: __cma_alloc_frozen: reserved: alloc failed, req-size: 616 pages, ret: -16`, although the CMA bitmap
is almost empty (`range 0: +65439@97`) → `VIDIOC_REQBUFS: Cannot allocate memory`. Sometimes the allocation
succeeds (depends on the moment). Workaround without kernel changes: `s2cam` reserves the sensor buffers (3 × 2.5 MB rear,
3 × 1.8 MB front) right after start, while CMA is free, and holds them for as long as it runs. Permanent
fix (not done): a separate `reserved-memory` pool (`shared-dma-pool`, no-map, ~32 MB) for VI in the Android
DTS + `of_reserved_mem_device_init()` in `vi.c`; needs a separate DTB file on the ESP.

## 4. Android: the external camera HAL wants MJPEG

The image has `android.hardware.camera.provider@2.7-external-service` (service `vendor.camera-provider-2-7-ext`,
configuration `/vendor/etc/external_camera_config.xml`). AOSP 13 `ExternalCameraDevice.cpp`:
`kSupportedFourCCs{{V4L2_PIX_FMT_MJPEG, V4L2_PIX_FMT_Z16}}` — colour only from **MJPEG**; it will not accept raw
Bayer (there is no ISP). Bridge in the sidecar:

- **v4l2loopback** 0.15.4 (https://github.com/umlaeute/v4l2loopback, commit
  `10231486c47a264f850f148051bc23325034bcb7`), built out of tree for the Android kernel
  (`build/android/camera/build-v4l2loopback.sh` → `boot/sidecar/modules/v4l2loopback.ko`, sha256 in §8) with one
  change: MJPEG/JPEG `depth 32 → 16`, because v4l2loopback computes `sizeimage = w*h*depth/8` and ignores the
  producer's value, and the HAL rejects `sizeimage > w*h*2` ("V4L2 buffer size: 1228800 looks invalid. Expected maximum
  size: 614400"). Loaded with `devices=2 video_nr=10,11 exclusive_caps=1,1`.
- **s2cam** (`build/android/camera/s2cam.c`, ~250 lines of C, libturbojpeg from Ubuntu): 7+7 unpacking, black level,
  demosaicing by 2x2 binning, grey-world AWB, sRGB gamma, simple AE on the exposure/gain controls,
  centre crop, JPEG → `/dev/video10` (rear 1296x972 → 640x480) and `/dev/video11` (front 1160x772 → 576x384).
  The sensor runs only while someone has the loopback node open (v4l2loopback `CLIENT_USAGE` event).
  Test mode: `-o file.jpg` writes one frame. Performance (Cortex-A15): rear ~13–15 fps (~65 ms per
  frame, mostly reading uncached DMA memory), front ~23 fps.
- `ueventd.rc` in the overlay: `/dev/video*`, `/dev/media*` 0660 system:camera (previously 0600 root — the HAL runs
  as cameraserver).
- `external_camera_config.xml` in the overlay: ignores `video0` (tegra-vde), `video1`, `video2` (raw VI).
- Sidecar (`run.sh` → `android_camera`): insmod of the sensors, v4l2loopback, two `s2cam` (restart loop, logs
  `s2cam-{rear,front}.log`), then `setprop ctl.restart vendor.camera-provider-2-7-ext` (the provider skips nodes
  that have no format at the moment they appear). Bridge to Android: by default on the GPU variant (`PROPS=*.grate`),
  on llvmpipe only with `/android/camera-on` (§5). Off switch for everything (including the sensor modules): `/android/no-camera`;
  `/android/camera-test` additionally writes raw frames to the log directory.

Effect (boot #40, GPU variant): `dumpsys media.camera` → "Number of camera devices: 2", `device@3.4/external/110`
and `/111`, `Facing: Front` (the external HAL reports `LENS_FACING_EXTERNAL`), `supportedHardwareLevel EXTERNAL`;
Aperture opens camera 110, HAL: `start V4L2 streaming 640x480@15fps`, s2cam: `streaming (clients=1)`.

## 5. Preview in the app: fixed on the GPU variant (2026-12-29) [VERIFIED]

Before (boot #40 grate, #41 llvmpipe): the preview buffer from the HAL (YV12 from minigbm, 640x480, stride 1024)
killed SurfaceFlinger — `F libc: Fatal signal 6 … (RenderEngine)`, `Abort message: 'Unable to generate
SkImage. isTextureValid:0 dataspace:0'` → Android soft restart. Two causes:

1. EGL/grate could neither import nor sample YUV → grate patch **0015**
   (`grate/patches/mesa-0015-yuv-image-sampling-via-rgb-shadow.patch`): YUV planes through an RGB shadow
   computed on the CPU (BT.601 full range), YV12 layout per Android's definition, and a YUV buffer that still cannot
   be imported is drawn as black (instead of aborting).
2. minigbm gbm_mesa described YV12 as a single plane (Cr/Cb: offset, stride, size 0), so the camera HAL
   (Mapper 4 `lockYCbCr`) wrote all chroma into the first luma row → binary patch
   `grate/gralloc/patch-minigbm-yv12.py` → `overlay/vendor/lib/libminigbm_gralloc_gbm_mesa.so`
   (3 planes: Y stride 1024, Cr and Cb stride 512).

Now (boot #48, `PROPS=waydroid.prop.grate`): Aperture shows a live preview of rear and front (the switch in
the app works), 15 fps, CLIENT layer (RenderEngine through grate, ~4.8 ms of thread time per frame), a photo
(`DCIM/Camera`, 576x384 from the front) is saved. Preview and photo agree in brightness to within 0.1 % — the test was
at night in a dark room, so the image is uniform grey noise with hot pixels (nothing in the room is recognisable).
Details and measurements: `grate/README.md`, section "Camera (2026-12-29)". That is why the sidecar **exposes the cameras
to Android by default on the GPU variant** (`PROPS=*.grate`); on llvmpipe (Mesa 26 from vendor, untested after the
minigbm fix, aborted before) still only with `/android/camera-on`. Off switch: `/android/no-camera`.

## 6. USB camera (UVC)

Kernel: `CONFIG_USB_VIDEO_CLASS=y`; Android: the same external HAL (UVC with MJPEG is its typical
case), `ueventd.rc` already grants access to `/dev/video*`. Untested (no webcam). Note: the UVC node
will get the first free number (`video3`…, not on the `<ignore>` list) and the provider will notice it by itself (hotplug), and
the YUV preview goes the same way as in §5 (should work on the GPU variant; untested).

## 7. Result

- Works: both sensors in the Android kernel (drivers from the tree, loaded by the sidecar), a real frame from the
  front camera viewed (`samples/front-ar0330-s2cam-580x386.jpg`), test patterns of both cameras correct,
  Bayer → MJPEG → Android external HAL bridge: `dumpsys media.camera` sees 2 cameras (110, 111), Aperture
  opens the camera and the HAL receives frames.
- Works since 2026-12-29 (GPU variant): on-screen preview and photo (§5); cameras exposed by default with
  `PROPS=*.grate`. Does not work/untested: VIDEO mode in Aperture (does not switch on), llvmpipe variant.
  Also: no ISP (demosaicing/AE/AWB done by the CPU in s2cam, ~65 ms per rear frame), CMA (§3), MIPI calibration
  reports -110 (no visible effect), the HAL reports both cameras as external (no "front/rear" in apps).
- No effect on the rest when off: the sensor modules are loaded, but nobody streams; v4l2loopback
  and s2cam do not start (zero CMA).

## 8. Files, checksums, rollback

- `build/android/camera/s2cam.c`, `build.sh` (→ `boot/sidecar/bin/s2cam`, sha256
  `38b0b52cdc53aa40822b1af8aa546fb86064f5dac616c6baef0797ae71bbdc8a`; links `libturbojpeg.so.0` from Ubuntu,
  sysroot in `camera/sysroot/`).
- `build/android/camera/build-v4l2loopback.sh` (→ `boot/sidecar/modules/v4l2loopback.ko`, sha256
  `48888f9bcf9378e5e037a3cc6c456a65c6c785bbcbdd99618ada8a7e33366942`, vermagic `7.4.0-rc5-surface2-android`;
  source `downloads/v4l2loopback/src` @ `10231486…`). Must be rebuilt after every kernel configuration change.
- `build/android/camera/raw2png.py`, `samples/` (6 images).
- `overlay/vendor/etc/external_camera_config.xml`, two lines in `overlay/vendor/etc/ueventd.rc`.
- `boot/sidecar/run.sh`: `android_camera`, `cam_bridge`, `cam_test`.
- Display: `grate/patches/mesa-0015-…`, `grate/gralloc/patch-minigbm-yv12.py` (rollback: copy
  `grate/backup-0014/vendor/lib/*` to `overlay/vendor/lib/` and delete `overlay/vendor/lib/libminigbm_gralloc_gbm_mesa.so`,
  then `deploy.sh`).
- Kernel unchanged for the cameras (the drivers were already there; `CONFIG_VIDEO_OV5693=m`, `CONFIG_VIDEO_AR0330=m`).
- Rollback: `touch /android/no-camera` (nothing is loaded); completely: remove the camera block from `run.sh`,
  `external_camera_config.xml` from the overlay (the file from `vendor.img` comes back), the `video*/media*` lines from `ueventd.rc`,
  `deploy.sh`.
- Manually from the sidecar (without Android): `sudo /android/sidecar/bin/s2cam -i /dev/video2 -o /tmp/f.jpg -w 1160 -h 772
  -b GRBG -W 576 -H 384` (front; rear: `/dev/video1 … -w 1296 -h 972 -b BGGR -W 640 -H 480`). The sensors cannot
  run at the same time (the second CSI channel gets DQBUF errors).

## 9. Kernel memory leak and memory overwrite by VI (2026-12-29) [VERIFIED, FIXED]

**Symptom (boot #49):** a few minutes after a camera preview the OOM killer killed Android; `kmalloc-128` = 618 MB,
all OOM reports from the capture thread `54080000.vi-out`:
`host1x_fence_create ← host1x_syncpt_wait ← tegra20_chan_capture_kthread_start`.

**Cause 1 (leak):** `kthread_stop()` sets `TIF_NOTIFY_SIGNAL` on the thread being stopped, so from that
moment every interruptible wait returns immediately with `-ERESTARTSYS`. `tegra20_channel_capture_frame()`
(`drivers/staging/media/tegra-video/tegra20.c`) repeats `host1x_syncpt_wait()` as long as it returns
`-ERESTARTSYS`. When STREAMOFF arrives while the thread is waiting for a frame that does not come, the loop
spins forever (the process doing STREAMOFF hangs in `kthread_stop`), and `host1x_syncpt_wait()`
(`drivers/gpu/host1x/syncpt.c`) does not cancel the fence on an interrupted wait: it stays in the sync point's
interrupt list with a reference until a threshold that never comes → one 128-byte
`host1x_syncpt_fence` per iteration, tens of thousands per second. Patch
`kernel/patches/tegra_vi_stop_spin_fence_leak.py`: the loop ends on `kthread_should_stop()`, and
`host1x_syncpt_wait()` cancels the fence on every failed wait (interrupted ones too; also affects
`DRM_IOCTL_TEGRA_SYNCPT_WAIT`). The host1x patches from 2026-12-28 (gather cache, pin lookup) are unrelated.

**Cause 2 (memory overwrite, found while trying to reproduce, boot #51):** `tegra20.c` picks the
VI output by data type, not by channel — both sensors (Bayer) program the `TEGRA_VI_OUT_2` registers
(buffer address, frame size). Two streams at once overwrite each other's registers: "mw ack syncpt timeout",
DQBUF errors, and the rear frame (728 KB larger than the front buffer) lands outside the buffer. A few seconds later
SIGSEGV in systemui, Aperture and system_server (Android soft restart). Two streams happen in
normal use: when switching cameras in Aperture, the new camera's s2cam starts before the old one stops
(on boot #52: 7 rejected STREAMON in 16 switches). Patch `kernel/patches/tegra20_vi_one_raw_stream.py`:
`start_streaming` claims the VI output, the second channel gets `-EBUSY` (s2cam retries every second, log shows
`STREAMON: Device or resource busy`), released in `stop_streaming`.

**Result (kernel #22, boot-android.efi sha256 `2023f56b…`, boot #52)** — growth of `kmalloc-128` (objects/min) and
`SUnreclaim` (kB/min), `kernel/leak/slabrate.sh`:

| scenario | before (kernel #20, boot #50) | after (kernel #22, boot #52) |
|---|---|---|
| idle | +427 obj, +754 kB (right after boot) | — |
| scrolling Settings | 0 obj, +412 kB (3 min) | +246 obj, +182 kB (5 min) |
| 720p film | 0 obj, +265 kB (3 min) | — |
| rear preview | 0 obj (30 s) | 0 obj, +26 kB (5 min) |
| front preview | 0 obj (60 s) | 0 obj, −247 kB (5 min) |
| 16 camera switches/closes | — | +123 obj (1 slab page) |
| STREAMOFF on a frame that never comes | boot #49: ~40k obj/s until OOM | thread ends, 0 obj |
| two sensors at once | boot #51 (patch 1 only): timeouts, SIGSEGV, Android restart | second gets -EBUSY, 0 errors |

Normal preview did not leak before the fix either — the leak was only in the race when stopping a stream.
In daylight the front camera preview shows the room. Android stayed up 17 min after the camera test
(the same system_server since boot), 0 FATAL/ANR, a-bench 57 fps, drawer 48 ms, `eglt` OK, BT ON.
The sidecar writes `SUnreclaim` and `kmalloc-128` every minute to `/android/logs/<n>/slab.log` (`slab_watch` in
`run.sh`). Tools: `kernel/leak/` (`slabrate.sh` growth per minute, `kmtrace.sh` allocation sites of
128 B via kmem tracepoints, `guard.sh` stops the camera app above a threshold, `twosensors.sh`
reproduces two streams at once, `stopstall.sh`). Previous kernels: `/android/kernel.prev-20261229-preleak`
(+ `modules.…`) on the tablet, `kernel/out-prev-20261229-preleak/` (before both patches) and
`kernel/out-k21-leakfix-only/` (patch 1 only) on the VM.

- 2026-12-29: the rear sensor (OV5693) is mounted upside down — `s2cam -r` rotates the output by 180° (set in `android_camera` in `boot/sidecar/run.sh` only for the rear camera). Reported by the user; orientation after the fix awaits their confirmation.
- 2026-12-29: the front camera (AR0330) had left/right swapped (user report) — `s2cam -m` in `android_camera`; awaits confirmation. The user confirmed the rear rotation (`-r`).
- 2026-12-30: after `-r` the rear camera still had left/right swapped — now `-r -m` (i.e. just a vertical flip); awaits confirmation.
