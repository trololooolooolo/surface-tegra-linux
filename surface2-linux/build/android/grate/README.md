# grate Mesa for Android 13 (LOS 20, armv7, API 33) — offline build

The first step towards hardware GLES 2.0 under natively booted Android on the Surface 2: our
patched "grate" Mesa (gallium driver for the Tegra 4 gr3d, the same one as in `/opt/grate` under Ubuntu)
built with the NDK against bionic + the test program `eglt`. The first version was only checked statically
(section "Audit"); since 2026-12-26 `eglt` runs on the tablet under Android (section "Results on the tablet"),
and the driver handles **RGBA_8888 / RGBX_8888** buffers (DRM ABGR8888 / XBGR8888) as texture and render
target — the precondition for Android windows and SurfaceFlinger to use the GPU. Broken icons under Android
on the GPU (gralloc buffers with rows aligned to 256 B) are fixed by patch 0008 — section "Rendering
bugs under Android".

## What was produced (`out/`)

| File | Size | SONAME | Role |
|---|---|---|---|
| `vendor/lib/egl/libEGL_grate.so` | 160 672 | `libEGL_grate.so` | EGL (platforms: android, surfaceless, device) |
| `vendor/lib/egl/libGLESv2_grate.so` | 35 500 | `libGLESv2_grate.so` | GLES 2/3 entry points (358 `gl*`) |
| `vendor/lib/egl/libGLESv1_CM_grate.so` | 14 668 | `libGLESv1_CM_grate.so` | GLES 1 (required by the Android loader) |
| `vendor/lib/libglapi_grate.so` | 183 852 | `libglapi_grate.so` | shared dispatch (shared-glapi) |
| `vendor/lib/grate/tegra_dri.so` | 7 994 376 | `libgallium_grate_dri.so` | gallium megadriver, `grate` only; exports only `__driDriverGetExtensions_tegra` |
| `test/eglt` | 93 680 | — | PIE, bionic, armv7, `/system/bin/linker` |

No file name or SONAME collides with Mesa 26.0.8 from vendor.img (`libgallium_dri.so`,
`libglapi.so`, `libEGL_mesa.so`, `libGLESv*_mesa.so`, `libdrm.so`) — both can sit side by side.

## Building

```
./build.sh            # full build: rsync of sources, patches, libdrm, Mesa, eglt, collection into out/ (~1.5 min)
STEP=mesa ./build.sh  # incremental Mesa + eglt only
STEP=test ./build.sh  # eglt only
./audit.sh            # ELF audit (rc=0 = everything resolved)
```

- NDK **r26d** (`ndk/android-ndk-r26d`, from `dl.google.com/android/repository/android-ndk-r26d-linux.zip`),
  clang 17, `armv7a-linux-androideabi33-clang`, `-march=armv7-a -mfloat-abi=softfp -mfpu=neon -mthumb -fPIC`.
- Sources: `downloads/grate/mesa` (22.2.4, grate branch) and `downloads/grate/libdrm` (2.4.109) are only
  read; `build.sh` copies them with rsync into `src/` and applies `patches/*.patch`. Build directories:
  `work/build-libdrm`, `work/build-mesa`, cross file `work/android-armv7.ini`.
- **libdrm** static (`-Ddefault_library=static`, all libdrm drivers disabled — grate has its
  own `drm/` with the tegra UAPI and takes only the `drm*` core from libdrm). In Mesa `-Wl,--exclude-libs,libdrm.a`,
  so no `drm*` symbol is exported and none can clash with `/vendor/lib/libdrm.so`
  (which e.g. `gralloc.gbm.so` loads into the same process).
- **libc++ static** (`-static-libstdc++`), no library has `NEEDED libc++*.so`.
- Mesa options (meson 0.61.2, Mako 1.1.3 from the system):
  `-Dplatforms=android -Dandroid-stub=true -Dplatform-sdk-version=33 -Dgallium-drivers=grate
  -Dvulkan-drivers= -Ddri-drivers= -Dllvm=disabled -Ddraw-use-llvm=false -Dshared-llvm=disabled
  -Degl=enabled -Dgles1=enabled -Dgles2=enabled -Dopengl=true -Dshared-glapi=enabled -Dglx=disabled
  -Dgbm=disabled -Dglvnd=false -Degl-lib-suffix=_grate -Dgles-lib-suffix=_grate
  -Ddri-drivers-path=/vendor/lib/grate -Ddri-search-path=/vendor/lib/grate -Dshader-cache=disabled
  -Dzlib=disabled -Dzstd=disabled -Dvalgrind=disabled -Dlibunwind=disabled -Dlmsensors=disabled
  -Dselinux=false -Dperfetto=false -Dosmesa=false -Dbuild-tests=false -Dtools= (+ va/vdpau/xa/omx/nine/opencl off)
  --buildtype release -Db_ndebug=true --wrap-mode=nofallback`.
  Linux build on the tablet: `-Dgallium-drivers=grate -Dllvm=disabled -Dplatforms=x11` (STATUS.md).
- Linking: `-Wl,--no-undefined -Wl,-z,defs -Wl,--undefined-version -Wl,--build-id=sha1`.

### Deviations from the plan and why

1. **`system = 'linux'` in the cross file, not `'android'`.** Mesa 22.2 enables DRI only for systems on the
   `system_has_kms_drm` list (without `android`), so with `'android'` meson ends with "EGL requires dri".
   `docs/android.rst` of this version does the same. The Android platform is enabled anyway by
   `-Dplatforms=android` (`-DANDROID`, `-DANDROID_API_LEVEL=33`, `-fno-emulated-tls`).
2. **`-Dopengl=true`** — Mesa 22.2 refuses to build GLES without GL ("building OpenGL ES without OpenGL is not
   supported"). Desktop GL is therefore inside `tegra_dri.so`, but there is no `libGL` library.
3. **`-Wl,--undefined-version`** — lld 17 treats symbols from the megadriver version script that do not exist
   (`nouveau_drm_screen_create`, `radeon_drm_winsys_create` …) as an error.
4. **`--wrap-mode=nofallback`** — without it meson downloaded and built the expat subproject as a fallback
   dependency. Without expat driconf does not read XML files (on Android there are none anyway).
5. Platform SDK 33 went through without problems; the headers from `include/android_stub` were enough —
   **nothing was downloaded from android.googlesource.com** (there is no `android-headers/` directory).
6. Shader cache and zlib disabled (fewer dependencies; the grate compiler is fast).

## Patches (`patches/`, applied to the copy in `src/mesa`)

- **`mesa-0001-android-unique-library-names.patch`** (meson.build in `src/egl`, `src/mapi/{es1api,es2api,shared-glapi}`,
  `src/gallium/targets/dri`): with `with_platform_android`
  - libraries without a version in the SONAME (`libEGL_grate.so`, not `libEGL_grate.so.1`) — the Android EGL loader
    opens `lib<API>_<suffix>.so` by file name, and `DT_NEEDED` must point to an existing file;
    done with a `kwargs` dictionary, because meson does not accept an empty `version`, and `soversion: ''` gives `lib.so.`;
  - `libglapi` → `libglapi<gles-lib-suffix>` = `libglapi_grate.so` (vendor has its own `libglapi.so`);
  - megadriver `libgallium_dri.so` → `libgallium_grate_dri.so` (vendor has `libgallium_dri.so` from Mesa 26;
    the Android linker deduplicates by SONAME, so the same name would replace one library with the other).
  The patch does not affect non-Android builds.
- **`mesa-0002-android-gralloc0-optional.patch`** (`platform_android.c`): a missing gralloc0 module
  (`hw_get_module(GRALLOC_HARDWARE_MODULE_ID)`) no longer aborts `eglInitialize`, the pointer stays NULL,
  and the three places that use it (`lock_ycbcr` for YUV, two CrOS `perform()` queries) check for NULL.
  In this image the module exists (`ro.hardware.gralloc=gbm` → `gralloc.gbm.so`), so usually nothing
  changes; the patch protects a pure gralloc4 system. With `HAVE_DRM_GRALLOC` the behaviour is as before.
- **`mesa-0003-grate-rgba8888-abgr-xbgr.patch`** (grate driver: `grate_resource.[ch]`, `grate_state.c`,
  `grate_program.c`, `grate_compiler.h`, `fp/tgsi.c`) — `PIPE_FORMAT_R8G8B8A8_UNORM` and `R8G8B8X8_UNORM`
  (memory R,G,B,A/X):
  - `grate_pixel_format` returns `TGR3D_PIXEL_FORMAT_RGBA8888` (0xd) for them, as for BGRA — the render target
    format is the same for both orders, the order is set by the fragment program. Hence
    `is_format_supported` reports them for `SAMPLER_VIEW`, `RENDER_TARGET`, `DISPLAY_TARGET`, `SCANOUT`,
    and the dma-buf import (`resource_from_handle`) accepts them.
  - **Texture:** `emit_textures` picks the format by the memory order of the view format: B,G,R,A → 0xe
    (as before), R,G,B,A → 0xd. Measured: 0xd on R,G,B,A memory gives true RGBA (tests below).
    X is sampled as alpha = 1 through the existing `tex_no_alpha` key.
  - **Render target:** a new variant key field `grate_fp_key.dst_rgba` (in place of the former `pad`,
    key size unchanged), set in `grate_fs_key` from the format of `cbufs[0]`. `load_fb` (reading the target for
    blending in the program) and `emit_output` (write) each have two register tables: for BGRA `r?.l=B,
    r?.h=G, r?+1.l=R, r?+1.h=A` (unchanged), for RGBA `R,G,B,A`. The same shader switched between a BGRA
    and an RGBA target gets separate, cached variants. For a BGRA target the code is by construction the same as
    before the patch (same tables, `dst_rgba = 0`, `memset` of the key as before) — I did not compare program
    dumps on Linux (the tablet was in Android).
  - **`pipe->blit`** (2D-copy in gr2d moves bytes): between R,G,B and B,G,R order and from X to A
    in R,G,B order, conversion on the CPU (`util_format_translate`, also with the vertical flip of a
    window `glReadPixels`; other scaling → old path with a message). st uses this for
    `glReadPixels`(GL_RGBA) from a BGRA target and for `glCopyTexImage2D` between orders — it is not a
    per-frame path. BGRA→BGRA and BGRX→BGRA remain a plain gr2d copy as before.
  - `glClear` (full, 2D fill) takes `util_pack_color(target format)` — it worked unchanged; clearing
    with scissors / colour mask is done by st with a draw, so it goes through the new key.
- **`mesa-0004-grate-dmabuf-reimport-crash.patch`** (`drm/tegra.c`): `drm_tegra_bo_from_dmabuf` and
  `_from_name` did not initialise the `bo_list`/`push_list` lists → **a second import of the same dma-buf in a process
  ended in SIGSEGV** in `list_del()` from `lookup_bo()` (found by a test: the same buffer as ABGR and XBGR).
  Also affects Linux (two EGLImages from one dma-buf).
- **`mesa-0005-grate-evict-cpu-cache-workaround.patch`** (`grate_stream.[ch]`, `grate_resource.c`):
  `GRATE_EVICT_CPU_CACHE_MB=n` (off by default) — a workaround for `tegra_drm cached_mmap=Y` (see
  "Gaps" item 1): before a GPU job following CPU writes to a buffer, and before a CPU read of a buffer, the driver
  reads n MiB of its own memory, which pushes out cache lines (dirty ones go to RAM). On exit it prints
  `grate: CPU cache evicted N times`. This is a testing tool, not a solution (13 ms per call
  at 32 MiB).

- **`mesa-0006-android-ignore-libgl-always-software.patch`** (`eglapi.c`): EGL reads `GRATE_ALWAYS_SOFTWARE`
  instead of `LIBGL_ALWAYS_SOFTWARE` (that variable is exported by `zz-surface2-native.rc` for gralloc's Mesa).
- **`mesa-0007-grate-rgba5551-component-order.patch`** (`grate_resource.c`): the hardware `RGBA5551` is
  `PIPE_FORMAT_A1B5G5R5_UNORM` (R in bits 15..11, A in bit 0 — the GL `UNSIGNED_SHORT_5_5_5_1` layout),
  not `B5G5R5A1`. Measured with the texture matrix: every `GL_RGBA/UNSIGNED_SHORT_5_5_5_1` texture had
  mixed-up components (178 of 108 cases + 341 partial updates wrong). st now picks
  A1B5G5R5 (its second candidate for `GL_RGB5_A1`). `RGBA4444` really is B4G4R4A4 (tests pass).
- **`mesa-0008-grate-foreign-pitch-texture-copy.patch`** (`grate_resource.[ch]`, `grate_draw.c`,
  `grate_state.c`, `grate_context.c`) — **the cause of the broken icons under Android**, see section
  "Rendering bugs under Android". The texture unit has no pitch register: a row is
  `width × bpp` aligned to 16 B (both dimensions a power of 2) or 64 B (`grate_texture_pitch`).
  A resource from `resource_from_handle` with a different pitch gets `needs_shadow` and a shadow copy with the correct
  pitch; before a draw that samples it (`grate_update_shadows` in `grate_draw_vbo`), the 2D unit
  copies the buffer into the shadow if it may have changed. "May have changed" = a global epoch
  (`grate_shadow_epoch`) bumped on every `pipe->flush` (frame boundary: other processes and contexts
  write these buffers between flushes), CPU write (`transfer_map` with WRITE), draw, clear or
  blit into such a buffer. The texture points to the shadow buffer (`grate_texture_bo`); the render target
  stays on the original (`RT_PARAMS` has a pitch — checked by a test). The 2D copy was split out of `grate_blit`
  as `gr2d_copy`. The shadow is installed atomically (an EGLImage may be shared by the contexts of one process).
- **`mesa-0009-grate-pot-mipmaps-generate-mipmap.patch`** (`grate_resource.[ch]`, `grate_state.c`):
  - power-of-2 textures with mipmaps have the libgrate layout (levels one after another, the rows
    of each aligned to 16 B: `grate_level_offset`, also in `transfer_map`) and are sampled with
    `TEXTURE_DESC2.MAX_LOD` (+ `MINFILTER_LINEAR_BETWEEN` for `*_MIPMAP_LINEAR`, the view's `first_level` as
    the relocation offset). Before, always level 0 only (minification = aliasing).
    **NPOT stays without mipmaps** — in the NPOT descriptor format the `MAX_LOD` field (bits 12–15) lies inside the
    height field (bits 8–19), so the hardware cannot describe it; level 0 is sampled (like `GL_LINEAR`);
  - `pipe->generate_mipmap`: 2×2 filter on the CPU, level by level (`glGenerateMipmap` previously went
    through `pipe->blit`, which made a gr2d copy of an unscaled rectangle into level 0);
  - `pipe->blit`: scaling and levels ≠ 0 take the CPU path (nearest / bilinear via float RGBA)
    instead of a wrong 2D copy. 1:1 copies of the same format at level 0 (also BGRA on Linux) unchanged.

- **`mesa-0010-grate-vertex-uniforms-gles2-minimum.patch`** (`grate_screen.c`): `MAX_CONST_BUFFER0_SIZE`
  for vertex shaders 2048 B (128 vec4, the GLES2 minimum; Chromium WebView refused a context).
- **`mesa-0011-grate-queue-2d-ops-ahead-of-draws.patch`** (`grate_context.[ch]`, `grate_resource.c`) —
  section "App drawer": 2D unit operations (`glClear` clears = fill, shadow copies from
  patch 0008, blits) no longer submit the collected 3D draws ahead of themselves, as long as those draws use
  none of the operation's buffers (`grate_stream_uses_bo`). They collect in their own 2D job (up to 64
  operations, after each one `grate_stream_mark` = waiting for the operation to finish, as between draws), which
  `grate_flush_batch` submits **before** the 3D job. The order is correct by construction: a 2D operation
  enters the queue only if it does not depend on the pending draws and does not change what they read,
  and later draws come after it anyway. `transfer_map` also submits the 2D queue when the mapped buffer is
  in it. `GRATE_2D_QUEUE=0` (on Android also the property `mesa.grate.2d.queue=off`) = as before.
- **`mesa-0012-grate-async-job-submission.patch`** (`grate_stream.[ch]`, `grate_context.[ch]`,
  `grate_resource.c`, `grate_draw.c`, `drm/uapi_v1/fence.c`, `drm/opentegra_lib.h`): a job is
  submitted without waiting for it to finish. Rules: each stream (2D, 3D) has at most one job in flight —
  the next one is submitted after it finishes (the CPU builds the next one while the GPU computes the previous one); a job
  of one unit starts with a host1x `WAIT_SYNCPT` command for the end of the in-flight job of the other unit
  (two words reserved at the start of every job, NOPs when there is nothing to wait for — the CPU does not wait);
  an in-flight job holds references to its buffers and its command buffer (the libdrm BO cache will not hand them
  out earlier); `transfer_map` without `UNSYNCHRONIZED` waits when the buffer is in an in-flight job; **every
  `pipe->flush` (glFlush, glFinish, eglSwapBuffers, fence) waits for everything** — outside the frame nothing
  changes (other processes and contexts get finished buffers, fences are signalled immediately, as before).
  In addition, an idle 3D unit gets the collected draws earlier: after at least `GRATE_BATCH_MIN`
  (default 8) draws, if the previous 3D job has already finished (checked with `SYNCPT_READ`,
  non-blocking — `SYNCPT_WAIT` with a timeout of 0 would spin in `drmIoctl` on `EAGAIN`). New in libdrm:
  `drm_tegra_fence_get`, `drm_tegra_fence_is_signaled`. `GRATE_ASYNC=0` / `mesa.grate.async=off` = as before.
  Note on properties: Mesa (`os_get_option`) ignores single-character property values, hence `off`.
- **`mesa-0013-android-egl-buffer-age-without-native-fences.patch`** (`src/egl/drivers/dri2/platform_android.c`):
  `EGL_EXT_buffer_age` also without `EGL_ANDROID_native_fence_sync` (grate has no native fences, so
  until now the extension was absent). Without it hwui switches to "Discard" mode and **draws the whole window every frame**,
  even if only a single progress bar changed. Upstream disables it here for fear of a deadlock:
  `eglQuerySurface(EGL_BUFFER_AGE)` holds the display mutex and does `dequeueBuffer`, which, with a
  consumer in the same process releasing buffers with an EGL fence, calls `eglClientWaitSyncKHR` (the same
  mutex). The patch releases the mutex for the duration of `dequeue` in `droid_query_buffer_age()` — as Mesa already does for
  `queueBuffer`. Off switch: `GRATE_BUFFER_AGE=off` / `setprop mesa.grate.buffer.age off` (for processes
  started afterwards). The hwui message "Unable to match the desired swap behavior." remains and is
  harmless (A13 logs it in buffer age mode as well: `setPreserveBuffer` then returns false).
- **`mesa-0014-grate-skip-repeated-pointer-relocations.patch`** (`grate_stream.[ch]`, `grate_state.c`):
  within one job the render target pointer (`RT_PTR`) and the attribute pointers
  (`ATTRIB_PTR` + mode) are not sent again if they have the same value as in the job's previous
  draw. Every relocation is, in the kernel, a `host1x_bo_pin` with a linear search of the gr3d client's mapping list
  (`drivers/gpu/host1x/bus.c`, `cache->mappings`) — the most expensive kernel function in the RenderThread profile.
  Safe, because a job holds references to all of its buffers (an address cannot end up in another
  buffer), the draws of one job run in order and nobody else programs the unit between them,
  and `grate_init_state` does not touch these registers. The pointer memory is cleared in `grate_stream_begin`.
  Off switch: `GRATE_RELOC_CACHE=off` / `mesa.grate.reloc.cache=off`.
- **`mesa-0015-yuv-image-sampling-via-rgb-shadow.patch`** (`platform_android.c`, `frontends/dri/dri2.c`,
  `st_cb_eglimage.c`, `grate_resource.[ch]`, `grate_screen.c`): EGL images from YUV buffers (camera preview
  YV12; also I420/NV12) can be sampled. grate reports IYUV/NV12 as sample-only formats;
  the planes (with offsets) go through the shadow mechanism from 0008, the shadow is B8G8R8X8 computed on the CPU (BT.601
  full range — the camera HAL decodes JPEG) from a read-only mapping, before a draw, when the
  epoch has changed. EGL: at most 3 fds from the handle (minigbm has an fd for each plane, unused ones -1); for YV12 without
  a layout from `lock_ycbcr` it assumes the Android definition (Y, Cr, Cb, chroma stride `ALIGN(ystride/2, 16)`),
  and a YUV buffer that still cannot be imported becomes a black XBGR8888 image (instead of an
  abort of RenderEngine). Details and measurements: section "Camera (2026-12-29)". Debug:
  `GRATE_YUV_DUMP=<file>` / `mesa.grate.yuv.dump` writes the first converted buffer once.

Buffer path (verified in the code and in the binary): `HAVE_DRM_GRALLOC` is not defined, there is no
mapper 4 (stub), so importing a window buffer goes: `mapper_metadata_get_buffer_info` (stub, always fails) →
`cros_get_buffer_info` (only if the module is named "CrOS Gralloc"; `gralloc.gbm` is not) →
**`native_window_buffer_get_buffer_info`: the first fd from `native_handle` as a dma-buf, offset 0,
pitch = `stride × bpp`, no modifier (LINEAR)**. DRM device: `drmGetDevices2` → the first
**render** node (`renderD128`) that passes `droid_probe_device` (or the one named in
`drm.gpu.vendor_name`, e.g. `tegra`). Formats from `get_fourcc`: RGBA_8888, RGBX_8888, BGRA_8888, RGB_565,
RGBA_FP16, RGBA_1010102, IMPLEMENTATION_DEFINED (→ XBGR8888); YUV only via gralloc0 `lock_ycbcr`.
Of these grate handles RGBA_8888, RGBX_8888, IMPLEMENTATION_DEFINED (XBGR), BGRA_8888 and RGB_565 (since patch 0003;
before only BGRA and 565). EGL configs of the Android platform (`eglt -m pbuffer`, measured):
**native visual 0x1 RGBA_8888 (8888), 0x2 RGBX_8888 (8880), 0x4 RGB_565** — all with
`EGL_WINDOW_BIT`; 0x5 BGRA_8888 is deliberately skipped by `droid_add_configs_for_visuals` when RGBA_8888 is present.
The old version gave only 0x5 (and 565).

## Audit (`./audit.sh`, result rc=0)

Libraries compared against the Waydroid LOS 20 images: LLNDK from
`system/apex/com.android.vndk.current/etc/llndk.libraries.33.txt` (files in `system/lib`, libc/libm/libdl
via a symlink to `apex/com.android.runtime/lib/bionic`), VNDK-SP from `vndksp.libraries.33.txt`
(files in `apex/com.android.vndk.current/lib`).

| Library | DT_NEEDED | Source |
|---|---|---|
| libEGL_grate.so | libglapi_grate, libcutils, libhardware, liblog, libnativewindow, libsync, libm, libdl, libc | ours / VNDK-SP (cutils, hardware) / LLNDK (rest) |
| libGLESv2_grate.so, libGLESv1_CM_grate.so | libglapi_grate, libc | ours / LLNDK |
| libglapi_grate.so | libc | LLNDK |
| tegra_dri.so | libcutils, liblog, libsync, libglapi_grate, libm, libdl, libc | VNDK-SP / LLNDK / ours |
| eglt | libdl, libc | LLNDK |

- Every undefined dynamic symbol resolves in a library from `DT_NEEDED` (`llvm-nm -D` on the
  libraries from the image): EGL 110/110, GLESv2 5/5, GLESv1 5/5, glapi 15/15, eglt 42/42 (with the dma-buf tests), dri 228/229 —
  the only miss is the **weak** `_ZTH18_glapi_tls_Context` (C++ `thread_local` initialisation wrapper,
  legitimately NULL for a variable without dynamic initialisation). The C11 functions `mtx_*`, `cnd_*`, `thrd_*`,
  `call_once` are in bionic (API ≥ 30) — resolved in `libc.so` from the image.
- No `libc++`, `libdrm`, `libz`, `libexpat`, `libbacktrace`, LLVM. (The Mesa from vendor.img additionally needs
  `libdrm.so`, `libc++.so`, `libz.so`, `libLLVM22.so`, mapper 4, `libhidlbase`, `libutils` …)
- ELF: `ARM`, `Flags 0x5000200` (EABI5, soft-float = softfp), no TEXTREL, no RUNPATH (meson install
  removes them; build.sh aborts if any remained), no executable stack, `BIND_NOW`; EGL with `-Bsymbolic`.
  `eglt`: `DYN` (PIE), interpreter `/system/bin/linker`.
- TLS: general-dynamic model only (`R_ARM_TLS_DTPMOD32/DTPOFF32`, `__tls_get_addr`), no
  initial-exec — bionic supports ELF TLS in dlopen-ed libraries since API 29.
- Exports: `eglGetDisplay`, `eglGetPlatformDisplay`, `eglInitialize`, `eglGetProcAddress`,
  `eglCreateWindowSurface`; libGLESv2: `glDrawArrays`, `glTexImage2D`, `glReadPixels`, … (extensions such as
  `glEGLImageTargetTexture2DOES` only via `eglGetProcAddress` — the Android loader does this fallback).
  EGL contains the extensions `EGL_MESA_platform_surfaceless`, `EGL_EXT_platform_device`,
  `EGL_KHR_surfaceless_context`, `EGL_ANDROID_image_native_buffer`, `EGL_ANDROID_framebuffer_target`,
  `EGL_ANDROID_recordable`, `EGL_ANDROID_blob_cache` (strings in the binary; which ones are actually reported
  depends on the driver at runtime).

## Test program `eglt` (`test/eglt.c` + `test/dmabuf_tests.h`)

```
eglt [-m surfaceless|pbuffer] [-e libEGL.so] [-g libGLESv2.so] [-n 200] [-c /dev/dri/card1] [-D] [-t] [-T] [-B] [-k] [-q]
```
- `-t` skips the texture/geometry matrix, `-T` runs only the scene and the matrix (without measurements and
  dma-buf tests apart from the pitch test); `EGLT_TEX_ONLY=full,sub,race,small,mip,atlas,copy,geo,pitch`
  selects groups, `EGLT_VERBOSE=1` prints every case (by default only errors and summaries).
- Loads EGL/GLES via `dlopen()` by path (`-e`/`-g` or `EGLT_EGL`/`EGLT_GLES`; default
  `/vendor/lib/egl/lib{EGL,GLESv2}_grate.so`) — the system `libEGL.so` and `ro.hardware.egl` play no part.
- `-m surfaceless` (default): `eglGetPlatformDisplayEXT(EGL_PLATFORM_SURFACELESS_MESA)`, a context without
  a surface. `-m pbuffer`: `eglGetDisplay(EGL_DEFAULT_DISPLAY)` = this Mesa's Android platform
  (loads the gralloc0 module, opens the render node) + a 16×16 pbuffer.
- Removes `LIBGL_ALWAYS_SOFTWARE`, `GBM_ALWAYS_SOFTWARE`, `MESA_ANDROID_NO_KMS_SWRAST`,
  `GALLIUM_DRIVER` from the environment (our `zz-surface2-native.rc` exports them for llvmpipe; this Mesa has no swrast,
  so with `LIBGL_ALWAYS_SOFTWARE=1` it will not start). `-k` keeps them.
- Reads `/sys/module/tegra_drm/parameters/cached_mmap`; with `Y` it enables CPU cache eviction
  (32 MiB, `EGLT_EVICT_MB=n` changes it, `0` disables it) in itself and in the driver (`GRATE_EVICT_CPU_CACHE_MB`,
  patch 0005) and pins itself to CPU 0 — without this the results are random (see "Gaps" item 1).
- Prints EGL vendor/version/extensions, **the list of native visuals of all configs**, the chosen
  config, `GL_VENDOR`, `GL_RENDERER`, `GL_VERSION`, GLSL, extensions, `GL_MAX_TEXTURE_SIZE`.
- 256×256 scene in an FBO (as before): background, triangle, square with a 2×2 texture with blending, `glReadPixels`,
  8 points + the whole image against a CPU reference (tolerance 6), FNV-1a checksum. Since
  patch 0003 `GL_RGBA` textures/FBOs are R8G8B8A8 resources (st now picks this format), so the scene also checks the new path.
- **1280×720 GL texture blit measurement** (fixed): vertices in a VBO, two triangles (not a strip —
  see "Gaps" item 6); "finish" mode = `glFinish` after every frame, "batch" mode = n frames, then
  `glFinish` and a 1-pixel `glReadPixels`, all within the measured time; at the end a comparison of the **whole**
  target with the source texture. The old version measured 0.04 ms/blit and read 0 0 0 0 — nothing had been
  drawn (incoherent CPU cache, item 1), while `glFinish` was otherwise fine.
- **dma-buf tests** (`-D` skips them; `dmabuf_tests.h`): dumb buffers from `/dev/dri/card1`
  (`DRM_IOCTL_MODE_CREATE_DUMB`, without DRM master — right after `open()` a `DROP_MASTER` in case the
  node had no master), PRIME export, dma-buf mmap (with `DMA_BUF_IOCTL_SYNC` around every access),
  `EGL_EXT_image_dma_buf_import` import with fourcc ABGR8888, XBGR8888, ARGB8888, XRGB8888; textures via
  `glEGLImageTargetTexture2DOES`, targets as an FBO with a texture or `glEGLImageTargetRenderbufferStorageOES`.
  Every result is checked byte by byte through a CPU mapping against a CPU reference (X not compared):
  - (a)/(b) sources ABGR8888, XBGR8888 (the same bytes, alpha must come out as 1) and ARGB8888 → targets ABGR (FBO),
    ARGB (FBO), XBGR (renderbuffer), ABGR (renderbuffer), XRGB (FBO); copy and premultiplied src-over
    (`GL_ONE, GL_ONE_MINUS_SRC_ALPHA`); one GL program, the target changes with every draw;
    tolerance 1 (copy) / 3 (blending); (a2) the same via `GL_TEXTURE_EXTERNAL_OES`/`samplerExternalOES`;
  - (c) `glClear(0.2,0.4,0.8,1.0)`, `glClear` with scissors (37,21 100×50) and with `glColorMask(R+B)`;
  - (d) `glReadPixels` of the whole and of a 50×30 fragment from every target, `glCopyTexImage2D` from every target into a
    `GL_RGBA`/`GL_RGB` texture then drawn into an ABGR buffer;
  - (e) 1920×1080 and 1280×720 measurements: blit ABGR8888 → target ABGR8888 / ARGB8888, copy and src-over, both modes
    as above (n frames, `-n`), check of the whole target after the copies; **4-layer composition** as in
    SurfaceFlinger (opaque full-screen + blended full-screen, a bar of 37 rows at the top
    and 64 at the bottom) with a check of the whole result (tolerance 6).
- **Texture and geometry matrix** (`test/tex_tests.h`, since 2026-12-26), every result against a CPU reference
  (1:1 draw with `GL_NEAREST` into a 2048×2048 `GL_RGBA` FBO + `glReadPixels`; on error it prints the
  first pixels, the number of bad rows and which expected row the first bad one corresponds to
  — this makes row layout bugs visible):
  - full `glTexImage2D` uploads: `RGBA`, `RGB`, `ALPHA`, `LUMINANCE`, `LUMINANCE_ALPHA` (UNSIGNED_BYTE),
    `RGB565`, `RGBA4444`, `RGBA5551`, `BGRA_EXT` × 39 sizes from 1×1 to 2048×2048 (1, 2, 3, 5, 7, 13, 16,
    17, 31, 33, 48, 63, 64, 65, 80, 81, 100, 127, 128, 129, 141, 255, 257, 300×7, 7×300, 512, 1000, 29×31,
    126, 80×64, 64×80, 1×64, 64×1, 2048×1, 1×2048, 4, 8×2, 2×8, 2048) × `GL_UNPACK_ALIGNMENT` 1/2/4/8 (where
    it changes the source layout), for ≤ 300×300 also `GL_LINEAR` magnified ×1.5 and minified ×2/3 — 981 cases.
    `GL_LINEAR` is checked with a precision tolerance: the result must lie within the range of the exact filter for
    sample points shifted by ±0.2 texel (±size/4096 above 820 texels) plus 8 (14 above
    1024 texels) — the measured filter weights are coarse (up to 6 on noise), and the coordinate error grows with size;
  - `glTexSubImage2D` updates (6 rectangles with odd positions/sizes, including 1×1 in a corner,
    a full row, a full column) × 9 formats × 11 sizes × alignment 1/2/4/8, checked after each one
    and only after all of them, and with `GL_UNPACK_ROW_LENGTH/SKIP_PIXELS/SKIP_ROWS` (`GL_EXT_unpack_subimage`) — 594;
  - texture update between draws that sample it (3 draws, then a full/partial
    update or `glTexImage2D` from scratch, a draw next to it; without a flush and with `glFlush`) — 60;
  - 441 small textures (4 formats, 1…23 px) created, drawn and deleted within one frame;
  - `glGenerateMipmap` + `GL_LINEAR_MIPMAP_LINEAR` (1 px checkerboard minified 3×, expected grey)
    and application-supplied levels with separate colours (`NEAREST_MIPMAP_NEAREST`/`LINEAR_MIPMAP_LINEAR`,
    64², 256×32, 16×128, 512², 8², RGBA and LUMINANCE);
  - a Skia-style atlas: `ALPHA` 1024² (811 uploads), `RGBA` 2048² (3000) and 512², each upload interleaved
    with a draw of the new and a random older rectangle;
  - `glCopyTexSubImage2D` from an FBO into a texture with offsets;
  - geometry (256² FBO with `DEPTH24_STENCIL8`): 200 draws/clears with different scissors, stencil
    (REPLACE, INCR, write mask 0x80, test mask), 12 blend functions (`glBlendFuncSeparate`, including
    dst-over, dst-in, src-atop, screen, preserving destination alpha) and `glColorMask`, normalised
    `GL_UNSIGNED_BYTE` vertex colours (client array and VBO), strips/fans/triangles with
    ubyte/ushort/uint indices (client and VBO with an odd offset), `glDrawArrays` with `first ≠ 0`,
    `glBufferSubData` of the same vertices between 64 draws, at a new offset,
    `glBufferData` (orphaning) before each one;
  - **dma-buf buffers with a "foreign" pitch** (as from gralloc): ABGR8888 80×80/pitch 512, 29×31/256,
    1222×100/5120, 126×126/512, 32×32/256, 64×64/512, 7×9/256 plus control cases 80×80/320, 100×50/448 —
    1:1 sampling, `glTexSubImage2D` into an EGLImage texture (like hwui's `HardwareBitmapUploader`, with a
    byte check in the buffer), sampling after the buffer was rewritten by the CPU and `glFlush` (producer in
    another process), `GL_LINEAR` ×1.5, drawing into such a buffer; at the end the cost of the copy (see below).
- **`-B`** (`test/drawer_bench.h`): only the scene and **an "app drawer-like" frame** built
  from decoded command streams of the real launcher (section "App drawer"): a 128×128
  layer (clear + 3 draws, one of them from an icon with pitch 512), a 1920×1080 window as a dma-buf (clear, 3
  full-screen textures with blending), 5 80×80 icons from buffers with pitch 512 (2D copies), each with
  a draw of the layer, 4 small draws without a texture, `glFlush`. Prints ms/frame with and without the
  full-screen layers, the time to clear the window via 2D and via a 3D quad, and the FNV-1a hash
  of the window after a fixed frame (must be the same for every driver version and every switch).
  `EGLT_CPU_US=n` adds n µs of CPU work before every draw (hwui/Skia; 200 µs makes the frame time of the
  old driver equal to the one measured in the launcher).
- Every EGL and GL error is logged. Exit codes: 0 OK, 1 EGL/GL error, 2 bad arguments,
  3 pixels mismatch. `EGLT_TRACE=1` traces the steps of the dma-buf tests on stderr.

## Results on the tablet (2026-12-26, Android LOS 20, kernel 7.4-rc5-surface2-android, `cached_mmap=Y`)

Run: `cd /data/local/tmp/grate && LD_LIBRARY_PATH=$PWD LIBGL_DRIVERS_PATH=$PWD ./eglt -q -e
$PWD/libEGL_grate.so -g $PWD/libGLESv2_grate.so` (via `sudo /android/sidecar/bin/a "…"`). The previous
version is in `/data/local/tmp/grate/old/`.

**Correctness: `RESULT: OK`, 76 "ok" checks, 0 MISMATCH**, no GL errors, `dmesg` without host1x/cdma
timeouts (no GPU hangs during the whole work). Selected lines:
```
  ABGR8888 -> ABGR8888 texture FBO copy                          ok (max diff 0, 0 of 64000 px off by >1)
  ABGR8888 -> ARGB8888 texture FBO src-over                      ok (max diff 2, 0 of 64000 px off by >3)
  XBGR8888 (same bytes, alpha must read 1) -> ABGR8888 renderbuffer src-over ok (max diff 0, ...)
  ARGB8888 -> XBGR8888 renderbuffer src-over                     ok (max diff 2, 0 of 64000 px off by >3)
  external XBGR8888 -> ARGB8888 texture FBO src-over             ok (max diff 0, 0 of 64000 px off by >3)
  ABGR8888 texture FBO clear (0.2,0.4,0.8,1.0)                   ok (max diff 0, 0 of 64000 px off by >1)
  XBGR8888 renderbuffer scissored clear (0.9,0.1,0.3,0.6) at 37,21 100x50 ok (max diff 1, ...)
  glReadPixels 50x30 at 10,7 from RGBA/RGBX target               ok (max diff 0, 0 px differ)
  glCopyTexImage2D(GL_RGBA) from ARGB8888 texture FBO, drawn into ABGR8888 (copy check) ok (max diff 0, ...)
      composition result in ABGR8888                             ok (max diff 2, 0 of 2073600 px off by >6)
blit result vs source: 0 of 3686400 bytes differ
```
**After patches 0007–0009 (2026-12-26, `cached_mmap=N`, Android running on the GPU in the background):** full `eglt -q`
(old tests + texture/geometry matrix + pitch tests) in `surfaceless` mode and `-m pbuffer`:
`RESULT: OK`, no host1x/cdma timeouts in `dmesg`. The only MISMATCH line is `glGenerateMipmap
100x100` (NPOT, marked as a hardware limitation and not counted). The matrix takes ~54 s (`-T`).

With the new version but `EGLT_EVICT_MB=0` (no workaround): 65 MISMATCH out of 76 — this is the "CPU cache
incoherent with the GPU" state, not a format bug. With the old version: ABGR8888 import → `EGL_BAD_ALLOC`.

**Measurements** (`-n 200`; ms per frame; "batch" includes a final 1-pixel readback, which with the workaround
costs one cache flush ≈ 13 ms, i.e. +0.07 ms/frame):

| case | finish (glFinish every frame) | batch |
|---|---|---|
| 1920×1080 ABGR → ABGR, copy | 3.79 ms (547 Mpix/s) | 3.56 ms (582 Mpix/s) |
| 1920×1080 ABGR → ABGR, src-over | 6.14 ms (338 Mpix/s) | 5.94 ms |
| 1920×1080 ABGR → ARGB, copy | 3.86 ms | 3.61 ms |
| 1920×1080 ABGR → ARGB, src-over | 6.17 ms | 5.94 ms |
| 1920×1080 composition of 4 layers → ABGR | 10.30 ms | 10.14 ms |
| 1920×1080 composition of 4 layers → ARGB | 10.41 ms | 10.10 ms |
| 1280×720 ABGR → ABGR, copy | 1.87 ms (492 Mpix/s) | 1.64 ms |
| 1280×720 ABGR → ABGR, src-over | 2.93 ms | 2.67 ms |
| 1280×720 ABGR → ARGB, copy / src-over | 1.93 / 3.00 ms | 1.69 / 2.71 ms |
| 1280×720 composition of 4 layers → ABGR / ARGB | 5.01 / 4.99 ms | 4.77 / 4.73 ms |
| 1280×720 GL texture `GL_RGBA` → FBO `GL_RGBA`, copy / src-over | 1.86 / 2.89 ms | 1.63 / 2.63 ms |

RGBA and BGRA targets cost the same (difference within noise). 1080p composition ≈ 10 ms → the GPU
is enough for ~95 fps of SurfaceFlinger composition alone (without SF's CPU-side cost and without the
cache workaround — in the real system with `cached_mmap=N` it will not be there).

## Rendering bugs under Android (2026-12-26, `cached_mmap=N`, Android on the GPU)

Symptom (screenshot via SurfaceFlinger): text correct, the six icons in the launcher hotseat are horizontal
stripes of rows in the right colours but scattered, the three navigation bar icons (triangle, circle,
square) drawn halfway.

**Cause (measured):** icon bitmaps in Android 13 are "hardware" bitmaps — gralloc buffers
(minigbm `gralloc.gbm`), imported through EGLImage. logcat from the current boot (`/android/logs/0018`):
`[minigbm:gbm_mesa_internals.cpp(380)]: Allocated: 80x80, stride: 512` (six times, when the
launcher starts), `Allocated: 29x31, stride: 256` (navigation bar), also `1222x1080, stride: 5120`,
`698x1080, stride: 2816` — gralloc aligns rows to 256 B. The Tegra texture unit has no pitch
register and reads rows of length `width × 4` aligned to 64 B (NPOT) / 16 B (POT): 320 B instead of
512 for an 80 px icon, 128 instead of 256 for 29 px. So every row starts at the wrong place — stripes;
for 29×31 the hardware fits its 31 rows into ~15 real ones, hence "half an icon". Window buffers
of 1920 px (pitch 7680) were compatible from the start, which is why the whole screen and the text (the `A8` atlas created by
the driver) were fine. Patch 0003 (RGBA) was not the cause.

Evidence from `eglt` before the fix (driver with 0001–0006, `-T`):
```
  ABGR8888 80x80 pitch 512: sampled 1:1                        MISMATCH (max diff 255, 6320 of 6400 px off by >0)
  ABGR8888 29x31 pitch 256: sampled 1:1                        MISMATCH (max diff 249, 870 of 899 px off by >0)
  ABGR8888 1222x100 pitch 5120: sampled 1:1                    MISMATCH (max diff 255, 120978 of 122200 px off by >0)
  ABGR8888 32x32 pitch 256 / 64x64 pitch 512 / 7x9 pitch 256   MISMATCH
  ABGR8888 126x126 pitch 512, 80x80 pitch 320, 100x50 pitch 448  ok   (pitch = align(w*4, 64))
  ABGR8888 80x80 pitch 512: glTexSubImage2D bytes in buffer    ok   (upload was fine, only sampling was wrong)
  ABGR8888 80x80 pitch 512: rendered to                        ok   (the render target has a pitch register)
  full uploads RGBA5551         108 cases, 178 wrong
  glGenerateMipmap 64x64 / 256x256, trilinear                  MISMATCH (only level 0 sampled)
```
After the fixes (0007–0009) the same: everything `ok`; the whole matrix: full uploads 981/0 wrong, partial
updates 594/0, update between draws 60/0, 441 small textures ok, POT mipmaps 20/0 +
`glGenerateMipmap` 64², 256² ok, atlases ok (difference 0), `glCopyTexSubImage2D` ok, all
geometry tests ok, all pitch tests ok.

Everything else on the suspect list passed **already before the fixes**: widths that are not
multiples of 16/32/64, `GL_UNPACK_ALIGNMENT` 1/2/4/8, `UNPACK_ROW_LENGTH`/skip, `glTexSubImage2D` on
odd rectangles, `ALPHA`/`LUMINANCE`/`LUMINANCE_ALPHA`/565/4444, NPOT with `GL_LINEAR` and
`CLAMP_TO_EDGE`, small textures, updating a texture used by a queued draw (on `transfer_map` the driver
submits the job that uses the buffer and waits — there is no "stale data" race),
atlases, scissors, stencil, blending, indices, `glBufferSubData` between draws.

**Cost of the copy** (`eglt -T`, `glFlush` after every frame, so a copy every frame):
```
  1222x1080 pitch 5120, 1 draw(s) + glFlush per frame: 6.46 ms/frame (copied every frame)
  1222x1080 pitch 4928, 1 draw(s) + glFlush per frame: 2.97 ms/frame (no copy needed)
  80x80 pitch 512, 6 draw(s) + glFlush per frame: 1.11 ms/frame (copied every frame)
  80x80 pitch 320, 6 draw(s) + glFlush per frame: 0.88 ms/frame (no copy needed)
```
An icon ≈ 0.04 ms per frame, a 1222×1080 window ≈ 3.5 ms per frame. The copy is made in every frame
in which such a buffer is sampled, because the driver does not know whether the producer (another process) changed it.
A cheaper path would need to know when the buffer changes (e.g. gralloc with rows aligned to 64 B —
`gralloc.gbm` allocates through the Mesa from vendor.img, outside this driver; not changed).

**What I did not reproduce / what remains:**
- I do not know whether there are other bugs on the live system — a screenshot after installing this version
  will decide. Assumption (not checked in the AOSP sources): the navigation bar icons are hwui vectors
  drawn into hardware bitmaps (hence the 29×31 gralloc buffers), not Skia geometry; geometry and atlases
  pass in the test.
- NPOT mipmaps: level 0 only (descriptor limitation, above). `GL_LINEAR` loses precision on very
  large textures (≥ 1024 texels: up to ~0.5 texel offset, differences up to 12 on noise) — that is the hardware.
- The 1:1 test with `GL_LINEAR` was not checked separately on 1920 px window buffers; the composition tests
  (`GL_NEAREST`) are exact.

## Launcher app drawer (2026-12-27): what a frame costs, patches 0011–0012

Symptom: the drawer animation (swipe up on the home screen) `a-bench-drawer`: launcher p50
**57 ms**, p90 69–73 ms (driver with 0001–0010 in the system); list scrolling in Settings 50 fps.
Tools and raw traces: `drawer/` (`trace-drawer.sh`, `trace-cmdbuf.sh` — run in the sidecar;
`jobs.py`, `perframe.py`, `framestats.py`, `decode.py`, `simulate.py` — on the VM, `python3 -I`).

**How it was measured** (without replacing the system driver): ftrace from debugfs (`/sys/kernel/debug/tracing`):
`host1x:host1x_channel_submit` (every job: unit, syncpoint increments = number of draws,
relocations), `raw_syscalls` with filter `id == 54` (every ioctl: `SUBMIT` = 0x48, `SYNCPT_WAIT` = 0x44,
entry→exit time), `sched_switch` of the launcher threads; in parallel `dumpsys gfxinfo … framestats`
(frame stage markers, same `mono` clock). Job contents: `debugfs tegra-host1x/trace_cmdbuf=1` +
`host1x_cdma_push_gather` (stream words after relocation) → `decode.py` (target, scissors, index
count, textures, number of fragment program passes per draw). uprobes are in the kernel, but
the whole driver is Thumb (ARM uprobes do not support it) — not used. `ro.debuggable=0`, so
`wrap.<package>` is out; app environment variables cannot be set.

**Where the time goes (37 frames, per-frame medians):**
- `framestats`: interval between frames **34.6 ms** (~29 fps); RenderThread "issue draw commands"
  **31.1 ms**, swap 2.0 ms, the UI thread waits for RenderThread 31 ms. The 57 ms from gfxinfo is pipeline
  latency (UI + RenderThread); throughput is set by RenderThread.
- RenderThread in those 31 ms: **19.1 ms waiting in `SYNCPT_WAIT`** (after every job the driver waited
  for it to finish), **12.3 ms working on the CPU**, of which **4.6 ms in the `SUBMIT` ioctl** (kernel: ~0.1 ms
  per job + ~10 µs per relocation; ~8 relocations per draw) and ~7 ms hwui/Skia + stream building.
- Jobs per frame: **~21.5** = 8.7 2D copies (icon shadows from patch 0008) + 2 2D clears + 5.8
  3D jobs with a single draw + 3.8 3D jobs with several; ~23 draws in total. Waiting for the GPU:
  multi-draw jobs 15.9 ms, clears 2.6 ms, copies 0.34 ms, single draws 0.29 ms.
  Small jobs (icon copy → one icon draw → copy → …) cost the GPU almost nothing, but each
  is a full submit + wait round trip (~0.35 ms CPU): a 2D copy submitted the collected 3D draws ahead of itself.
- Icon copies are **not** repeated within a frame: each icon is copied once per frame (the shadow epoch
  increments on `pipe->flush` at the end of the frame), 5 icons = 5 copies of 80×80 (+ a few in the 128×128 layer).
- **Full-screen passes per frame** (from `decode.py`, 1920×1080 window, all draws without
  scissors): window clear by 2D fill 1920×1080 (**2.5–3.6 ms**), a job with 3 quad draws
  (6 indices) with a texture over the whole viewport, programs of 5/3/4 passes (**7–9.5 ms** together; the textures are not
  drawn into in this frame, so these are cached hwui layers composited with blending), a job with 5–6
  draws (a 288-index path without texture — rounded panel/scrim, icons, text; **4–4.8 ms**).
  On top of that a 128×128 layer redrawn every frame (fill + 4 draws, ~0.6 ms) and 5 icons with copies.
  SurfaceFlinger composites the drawer in hardware: `clientCompositionFrames` 9–14 out of 155, so RenderEngine
  (fill + 1 draw per client composition) is not the bottleneck.
- Clocks (read from `debugfs clk`, during the animation): **EMC is stuck at 408 MHz** (`min = max = 408 MHz`,
  no EMC timing table → no scaling, although actmon/devfreq knows steps up to 900 MHz), **gr3d and gr2d
  300 MHz** (pll_c2 / 2). The GPU is memory-bandwidth bound, so this directly determines
  the ~550/340 Mpix/s. This is kernel/DT, not the driver — not changed.

**Conclusion:** ~19 ms per frame is real GPU work (fill rate: ~2 full-screen passes
with blending + clear + panel), ~12 ms is CPU, which so far ran **serially** with the GPU, of which ~5 ms
is the overhead of ~13 unnecessary submit/wait round trips. Both parts can be fixed in the driver: patch 0011
removes the round trips (2D copies and clears in one job before the draws), patch 0012 lets the CPU
build further draws while the GPU computes the previous ones.

**Offscreen result** (`eglt -B -n 60`, the same frame; ms/frame; window hash `7b9d2ad1` in all):

| driver | drawer frame | without full-screen layers | with `EGLT_CPU_US=200` | same without layers |
|---|---|---|---|---|
| 0010 (system now) | 27.1–27.7 | 8.4–9.0 | 30.9–31.4 | 12.0–12.4 |
| 0012, `GRATE_ASYNC=off GRATE_2D_QUEUE=off` | 26.9 | 8.7 | 31.0 | 12.1 |
| 0012, `GRATE_ASYNC=off` (= 0011 alone) | 23.6–23.8 | 5.7 | 28.0–28.4 | 9.1–10.0 |
| **0012 (default)** | **22.7–23.1** | **4.6** | **24.3–24.6** | **6.5** |

Job trace (`drawer/trace-bench.sh`): with 0010 ~29 jobs per frame (copies, fill, 2-draw 3D
jobs), with 0011 alone **2 jobs** (one 2D with 2 fills + 6 copies, one 3D with 20 draws), with 0012
~4 (2D, then 3D with 8 draws submitted early and the rest of the 3D once the CPU finishes the frame; trace
`drawer/bench-0012.trace` — the `SYNCPT_WAIT` times in `jobs.py` are attributed to the wrong job there, because
the wait happens later than the submit). Clearing the
1920×1080 window by 2D fill: 2.82 ms, by an opaque 3D quad: 2.12 ms (measured in `-B`) —
a possible further patch (clear through 3D, ~0.7 ms/frame), not done.

**Correctness:** full `eglt -q` in `surfaceless` mode and `-m pbuffer` with 0012: `RESULT: OK`, 156
"ok" lines, the same list of checks as with 0010, the only MISMATCH is the known `glGenerateMipmap 100x100` (NPOT);
`dmesg` without host1x/cdma/timeout. `-B` gives the same window hash with 0010, 0011 and 0012 in every configuration.

**What I expect on screen (unmeasured — needs installation and a reboot):** RenderThread from ~31 ms
to ~20–24 ms per frame (≈ 40–50 fps instead of 29), p50 from `a-bench-drawer` (pipeline latency) lower
in a similar proportion. The GPU remains the bottleneck (~19 ms, passes above). Scrolling in Settings
should not slow down (fewer jobs, CPU in parallel with the GPU); the only cost is the extra job on early
submit (~0.1–0.2 ms), hence the threshold of 8 draws — `a-bench` after installation will decide.

**Risks of 0012:** (1) host1x waiting on the other unit's syncpoint has a 24-bit threshold (like
`serialize` in the kernel itself, which does this on every v1 job); (2) a buffer written by the CPU
in **another** context of the same process while a job of that context that reads it is
still in flight — until now this window existed only for the unsubmitted batch, now also until the in-flight job ends
(until the next flush). GL requires synchronization here anyway (fence/flush), hwui does it with
`glFinish`/fence after a bitmap upload; (3) off switches without a rebuild: `setprop mesa.grate.async off` /
`setprop mesa.grate.2d.queue off` (not persistent; they apply to processes started afterwards — the launcher after
`am force-stop`, SurfaceFlinger only after a restart).

**Android settings that would remove passes** (not changed, for decision):
- `LOGICAL=1280x720` in `/android/config` (already supported, `tegra_logical_mode.py`): every pass
  costs 2.25× less — the largest possible GPU saving (19 ms → ~8.5 ms), at the cost of sharpness.
- Background blur: `ro.surface_flinger.supports_background_blur` — **will not help**, SF composites in
  hardware anyway and there are no blur passes in the trace (checked: during ~1 s of opening the drawer RenderEngine
  submitted 2 client compositions, each = 2D fill 1920×1080 + one full-screen textured draw).
- The full-screen layers composited with blending and the rounded panel are Launcher3's own drawing —
  with `ro.debuggable=0` there are no launcher flags or `debug.hwui.*` that would remove them without changing
  the look; I found no setting I could justify by a measurement.
- `settings put global animator_duration_scale 0.5` shortens the animation (fewer frames), it does not speed up a frame.

**What I did not measure:** the GPU time of a single draw (host1x has no event per syncpoint
increment — I know only the times of whole jobs), draw areas (vertex coordinates are in buffers, not
in the stream — "full-screen" = a quad over the whole viewport without scissors, consistent with full screen by its time),
the split of the `SUBMIT` ioctl cost between relocations and mapping the command buffer, the effect on screen.

## YouTube Music (2026-12-27): what a frame costs, patches 0013–0014

Tools (in `drawer/`, run all Python scripts with `python3 -I`): `trace-app.sh <out> <package> "<action>"`
(ftrace: host1x, ioctl, `sched_switch` of the app threads + `gfxinfo framestats` + thread CPU),
`framedetail.py` (IssueDrawCommands→SwapBuffers window of every frame: work / preemption / `SYNCPT_WAIT`
/ `SUBMIT` / jobs / draws), `trace-cmdbuf-app.sh` + `decode.py` (command streams),
`ytm-ab.sh <tag> <buffer.age> <reloc.cache>` (app restart with properties, then the home page, the player, the queue; uses `ytm-measure.sh`), `sysab3.sh`/`base.sh` (Settings and drawer), `relocstat.py` (relocations per draw and how many of them repeat a value already set in the job),
`psample.c` (thread IP sampling via `perf_event_open`, without ptrace — uprobes do not work, the driver
is Thumb) + `symb.py` (symbols: unstripped `work/build-mesa/.../tegra_dri.so`, `.gnu_debugdata`
from `libhwui.so`, `/proc/kallsyms`), `cpu.py`. Traces: `ytm-*` (before), `b12-*` (0012 after reverting),
`off-*`/`rel-*`/`n-*` (A/B on the new installation).

**What was happening (0012, on screen, app signed in, playing):**
- **The idle player screen** refreshes once a second (progress bar), but **every frame draws
  the whole window**: 110 draws in 10 jobs, frame window 63 ms (RenderThread works 39 ms, including `SUBMIT`
  8.5 ms, waits for the GPU 24 ms). Cause: grate's EGL did not have `EGL_EXT_buffer_age` (Mesa exposes it on Android
  only with native fences), so hwui works in "Discard" mode and cannot refresh only the changed
  region. This affects **every** app, not only YouTube Music.
- **Relocations:** 7.0 per draw, of which 44 % repeat a value set earlier in the same job
  (render target: 3 pointers per draw, 92 % repeats; attributes 17 %). In the RenderThread profile
  (`psample`, task-clock 2 kHz) the kernel is 22–24 % of the time, and within it the largest is `host1x_bo_pin` (7.6 % while
  scrolling, 11 % on the player screen) — a linear search of the gr3d client's mapping list on every
  relocation. Rest of the profile: **hwui/Skia 37–39 %** (`prepareTreeImpl`, display list replay),
  libc 15–17 % (malloc, memcpy, mutexes), driver 18 % (`grate_stream_push`, Mesa state).
- **Home page scrolling:** app UI p50 30 ms (Java/Litho, threads `s.youtube.music` and
  `ComponentLayout`), RenderThread 30 ms per frame at 44 draws, of which only 3.7 ms waiting for the GPU.
  This is mostly app CPU and hwui, not the driver.
- Bitmap uploads and shader compilations: `memcpy` 1.8 % in the samples, the shader compiler does not appear.
  No software fallback paths are visible in the streams.

**On-screen results** (same session and procedure; A/B via switches after `am force-stop` of the app,
0012 = the real 0012 libraries after reverting; ms, p50 from `framestats`):

| configuration | home page: frame interval / issue | player: issue / draws | queue: interval / issue |
|---|---|---|---|
| 0012 | 39.7 / 27.3 | 67.8 / 110 | 105.2 / 73.8 |
| 0013+0014, both `off` | 41.7 / 25.5 | 65.4 / 109 | 111.4 and 96.1 / 70.2 and 63.9 |
| 0014 only (`buffer.age off`) | 36.4 / 22.3 | 61.1 / 109 | 91.1 / 67.7 |
| **0013+0014 (default)** | **37.3 / 23.1** | **5.4 / 8** | **67.6 / 32.2** |

Relocations per draw 7.0 → 4.1. Queue on the player screen: RenderThread works
19.6 ms per frame instead of 46, waits 5.6 ms instead of 21, 60 draws instead of 107. Idle player frame:
8 draws in a single job, 4.4 ms, RenderThread CPU from 13.6 % to 2.7 %.

**Settings and drawer** (`a-bench` after `am force-stop com.android.settings`, then without a restart;
`a-bench-drawer`): with 0013+0014 Settings **45.5–47.7 fps** over 10 runs, drawer 48 ms (4×; the first
after boot 53). With 0012 in the same procedure: Settings cold 15.7–30.8 fps, warm 45.3, drawer
48–53 ms. After the final installation the first run (~4 min after boot) gave 43.0 fps and 53 ms — like the
first runs after boot with 0012 (30.8 fps, 53 ms). The coordinator's values (50–53 fps, 44 ms) were not reproduced today with any version, so this is system
state, not the patches; the "≥ 49 fps" threshold is met by none of them. **Incidentally:** without buffer age
a freshly started Settings has frames of exactly **4.0 s** (IssueDrawCommands→SwapBuffers; Mesa then does
`dequeueBuffer` in the first draw) — in 7 of 10 runs with buffer age disabled (also
with the real 0012), in 0 of 10 with it enabled. Looks like a `dequeue` timeout on the hwui side; I did not look
for the cause.

**Correctness:** full `eglt -q` with 0013+0014 in surfaceless mode and `-m pbuffer`: `RESULT: OK`, 156
"ok" lines, the only MISMATCH is the known `glGenerateMipmap 100x100`. `eglt -B`: 25.4–26.4 ms (0012: 25.4–26.0),
window hash `7b9d2ad1` as before. On screen: screenshots of the home page, the player and Settings after scrolling
without garbage or unrefreshed areas, logcat without FATAL/ANR, `dmesg` without host1x/timeout.

**What is measured where:** buffer age (0013) can be checked **only on screen** (it needs an
`ANativeWindow`); offscreen 0013 changes nothing. 0014: correctness offscreen (`eglt`, window hash),
relocation count and timings on screen.

**Risks:** (1) 0013: an app that asks for `EGL_BUFFER_AGE` for a window whose consumer is in the same
process and releases buffers with an EGL fence (e.g. its own GL into a `TextureView`) could have deadlocked until now —
hence releasing the mutex; between the release and the re-acquisition another thread can change the display
state (e.g. `eglTerminate` during the query), which is an app bug anyway. (2) Buffer age
assumes that the window buffer's contents survive the round trip through SurfaceFlinger — with dma-buf from gralloc they do;
if unrefreshed rectangles remain somewhere, `setprop mesa.grate.buffer.age off` and restart the app.
(3) 0014: if writing the same pointer were ever needed as a "flush" of the unit, draws with the
same target in one job would not get it; `eglt` and the screen showed nothing like that.

**What remains and is not the driver:**
- Scrolling of the home page (~27 fps) and the queue (~15 fps) is limited by the **CPU**: the app's UI thread
  (p50 20–32 ms, p90 80–130 ms — list layout, Litho) and hwui on RenderThread (Skia, ~40 % of its samples).
  The GPU waits 4–6 ms per frame.
- The animated image (thread "FrameSequence", 20 fps for the coordinator) did not appear today (different cover art),
  so I did not measure it; with buffer age hwui refreshes only its rectangle instead of 110 draws over the whole window.
- Without changing app settings one could still (unmeasured, for decision): compile the app AOT
  (`cmd package compile -m speed -f com.google.android.apps.youtube.music`, less JIT work on the UI thread);
  `LOGICAL=1280x720` (fewer pixels for the GPU and SurfaceFlinger, will not help the CPU); in the kernel replace the linear
  search in `host1x_bo_pin` (`cache->mappings`) with a tree or hash, or do one pin per buffer per
  job — this needs a kernel rebuild and a restart, I did not do it (done 2026-12-28, section below).

## Frame CPU cost, round 2026-12-28: host1x kernel, `a-bench`, hwui properties

Driver unchanged (0001–0014). Changes: two host1x kernel patches (description and measurements in
`build/android/kernel/patches/host1x-submit-notes.md`) and a faster `a` wrapper.

- **Kernel** (`host1x_bo_pin_lookup_per_bo.py`, `host1x_cache_gather_mappings.py`, boot-android.efi
  sha256 `34de6d07…`): `host1x_job_pin` 13.4 % → 2.5 % of the Settings RenderThread, kernel share in that
  thread 23 % → 14 %. In the same session, switch `host1x.gather_cache` N/Y (N = patch 1 only),
  3 runs each: RenderThread time per frame (schedstat) Settings 9.26 → 8.65 ms, Jelly/Wikipedia
  10.34 → 9.74 ms; SUBMIT ioctl time per frame (ftrace) Settings 0.81 → 0.53 ms, Jelly 0.82 → 0.39 ms.
  Drawer unchanged (p50 46–48 ms, something else limits it). `eglt` OK, `eglt -B` OK, no FATAL/ANR and
  no host1x timeouts.
- **SUBMIT v2 (CHANNEL_MAP)**: not worth it. After the patches the whole `drm_ioctl` is 6.7 % of the thread (~0.6 ms/frame),
  of which v2 would remove at most pin/lookup/vmap (~3.8 %, ~0.35 ms), while adding a copy of the gather into the kernel
  and a rewrite of grate's `drm/uapi_v1` layer (mappings, syncobj). The next lever is fewer jobs per
  frame on the grate side, not a new UAPI.
- **The Settings drop 50–53 → 45–46 fps is a measurement artifact.** `a-bench` computes frames / time of the
  `a` call with 10 swipes, and `a` (`lib.sh: android_env`) looked for zygote by running `tr` for every
  process: 3.2–3.8 s per call with ~180 processes (more processes from GAPPS/Widevine/PipeWire = longer),
  entirely inside the measured window. The frame count did not change (641–690), SurfaceFlinger:
  9 late out of ~650. Now `android_env` uses only bash builtins: an `a` call takes 0.24 s, a-bench
  ~57 fps (11.4 s window). **a-bench numbers from before 2026-12-28 are not comparable with the new ones.** Settings
  is at vsync; for cost comparisons the thread time per frame is used now (`perf/rtcost.sh`, `perf/jellycost.sh`).
  In the background during a-bench: composer 8.5 %, surfaceflinger 7.8 %, kswapd 1.6–3.6 %, nothing from GMS or PipeWire
  above 1 % (`perf/benchload.sh`).
- **hwui**: `renderthread.skia.reduceopstasksplitting=true` (the only sensible option for non-tiled GLES2
  in A13's libhwui; the `ro.hwui.*` cache sizes are no longer read by the Skia pipeline) — RenderThread
  8.63 → 8.91 ms/frame (/proc ticks, 2 runs each), i.e. no gain; I added nothing to `waydroid.prop*`.
- Netflix: after start it stays on the profile selection screen, swipes scroll nothing; I did
  not pick a profile (account screens are off-limits). VLC stays on its welcome screen. Neither is usable for the test.
- Tools: `perf/` (`rtcost.sh`, `jellycost.sh`, `benchload.sh`, `prof-settings.sh`, `s2bench.sh`,
  `sysload.sh`), `drawer/psample.c` with `PSAMPLE_KSTACK=1` (kernel call chain) + `drawer/kstack.py`.

## Camera (2026-12-29): YV12 preview on screen, patch 0015 + minigbm

Before, every camera preview killed SurfaceFlinger (`RenderEngine: Unable to generate SkImage.
isTextureValid:0`, Android soft restart). There were two causes, both on the buffer's way to the screen:

1. **grate could not sample YUV** (no R8 for "lowering" the planes, it did not report native YUV), and
   EGL did not find the plane layout (gralloc0 `lock_ycbcr` from `gralloc.gbm` gives
   y = cb = cr = 0 for a minigbm buffer). Fixed by patch 0015 (description in the patch list). Route (a) — import in the driver — because
   (b) HWC: the layer goes as CLIENT anyway (drm_hwcomposer does not take it), and RenderEngine must be able to
   draw it at least for a screenshot; (c) changing the format in the HAL would require rebuilding the AOSP HAL
   (the external HAL forces YV12 for the preview: `IMPLEMENTATION_DEFINED` → YV12).
2. **minigbm gbm_mesa (GloDroid, binary) described YV12 as a single R8 plane** of height
   1.5×h: Mapper 4 gave the camera HAL Cb = Cr = Y with stride 0, so the HAL wrote all the chroma into the first
   luma row (picture: green, and after fixing EGL alone — colourless). Binary patch
   `gralloc/patch-minigbm-yv12.py` (2 places in `gbm_mesa_bo_create`, description in the script; input md5
   `18de8399…`, output `cb5da6ab…`) → `overlay/vendor/lib/libminigbm_gralloc_gbm_mesa.so`: `num_planes`
   = 3 and `drv_bo_from_format(bo, stride, h, YVU420_ANDROID)` for YV12. `dumpsys SurfaceFlinger` now shows
   `Y stride 1024 size 491520, Cr stride 512 size 122880, Cb stride 512 size 122880` (before, Cr/Cb 0).
   Other formats unchanged (the same branch for non-YV12). Applies to both variants (allocator and mapper are
   shared).

Result (boot #48, `PROPS=waydroid.prop.grate`): Aperture shows a live preview (back 640x480, front
576x384 after switching), the preview layer is CLIENT (drawn by RenderEngine through grate), 153 frames in 10 s
(15 fps = the HAL's stream rate). A photo taken from the HAL (BLOB, independent of the GPU) has the same brightness
as the preview in the screenshot (mean 57.0 vs 56.9, the same hot pixels) — at night in a dark room the picture is
noise. CPU during preview: RenderEngine thread 0.73 s per 10 s (~4.8 ms per camera frame, including YUV conversion
and composition of 3 CLIENT layers), the whole surfaceflinger 14.6 % of a core, the app 3.3 %, HAL 5.4 % (+ s2cam in
the sidecar). `eglt` (a3): YUV420/YVU420/NV12 320x200 exact (deviation 0), draw with conversion
1.3–2.0 ms. 3 cycles of open/switch camera/HOME without a restart (system_server and surfaceflinger pids constant).
Regressions (same session before/after): a-bench 57.1/56.8 → 57.3/57.0 fps, drawer p50 48 → 48 ms,
`rtcost.sh` RT 9.12/8.78 → 8.40/8.58 ms, `eglt` RESULT OK, `eglt -B` 0014 vs 0015 alternating
22.4–23.1 vs 22.4–22.6 ms (noise), a 720p film in Gallery plays, Bluetooth ON, PipeWire works, 0 FATAL/ANR,
0 host1x timeouts. VIDEO mode in Aperture does not start (not investigated; the encoder stream is
YCBCR_420_888, which I did not fix in minigbm gbm_mesa). The llvmpipe variant (Mesa 26 from vendor) was not
tested after the minigbm fix. Copy of the previous driver: `backup-0014/`.

## Installing for a test

**Variant A — without the overlay (recommended the first time):** nothing in `/vendor` changes.
```
# on the tablet (Android, sidecar ssh on :2222 or adb), a directory such as /data/local/tmp/grate:
#   libEGL_grate.so libGLESv2_grate.so libGLESv1_CM_grate.so libglapi_grate.so tegra_dri.so eglt
cd /data/local/tmp/grate && chmod 755 eglt
LD_LIBRARY_PATH=$PWD LIBGL_DRIVERS_PATH=$PWD ./eglt -e $PWD/libEGL_grate.so -g $PWD/libGLESv2_grate.so
LD_LIBRARY_PATH=$PWD LIBGL_DRIVERS_PATH=$PWD ./eglt -m pbuffer -e $PWD/libEGL_grate.so -g $PWD/libGLESv2_grate.so
```
(`LIBGL_DRIVERS_PATH` replaces the compiled-in `/vendor/lib/grate`; `LD_LIBRARY_PATH` is needed for
`libglapi_grate.so`.) The process must be able to open `/dev/dri/renderD128` (0666 per ueventd).

**Variant B — through the overlay** (`build/android/overlay/vendor/` → `../deploy.sh`; **not copied there yet**):

| from `out/` | to overlay (= `/vendor/...`) |
|---|---|
| `vendor/lib/egl/libEGL_grate.so`, `libGLESv2_grate.so`, `libGLESv1_CM_grate.so` | `overlay/vendor/lib/egl/` |
| `vendor/lib/libglapi_grate.so` | `overlay/vendor/lib/` |
| `vendor/lib/grate/tegra_dri.so` | `overlay/vendor/lib/grate/` |

Then `eglt` works without variables. Only to make **Android use this Mesa** (that is no longer a "test"):
`ro.hardware.egl=grate` in `overlay/vendor/waydroid.prop` (instead of `mesa`), remove the three `export … 1` from
`etc/init/zz-surface2-native.rc` (at least `LIBGL_ALWAYS_SOFTWARE`), `ro.opengles.version=131072`
(GLES 2.0 instead of 196610 = 3.2). Not recommended before closing the gaps below — SurfaceFlinger without EGL
will not come up, and `libEGL_mesa.so` (llvmpipe) stays as the fallback (`ro.hardware.egl=mesa`).

## Gaps and risks

Verified on the tablet: the "Results" section. Verified offline: "Audit"; the buffer import path and
DRM node selection in the code; the names looked up by the system `libEGL.so`; that vendor has `gralloc.gbm.so`.
Everything marked "assumption" was not checked.

1. **`tegra_drm cached_mmap=Y` (current Android boot) rules out the GPU in its current form.** The kernel patch
   `build/android/kernel/patches/tegra_gem_cached_mmap_param.py` with `Y` maps *every* buffer with
   `bo->pages` (the tablet has an IOMMU, so all of them) as CPU-cached and disables
   synchronization in `begin/end_cpu_access` (`DMA_BUF_IOCTL_SYNC` does nothing). The GPU driver writes
   vertices, indices and textures through such mappings, and the GPU reads RAM — data stuck in the CPU cache
   is invisible to the GPU, and GPU results are stale for the CPU. Measured: without the workaround 65/76 checks wrong,
   the old "0.04 ms" blit measurement was drawing nothing. On ARMv7 user space cannot clean the cache itself
   to PoC (`cacheflush(2)` cleans only to PoU), which is why the test workaround from patch 0005 flushes the cache
   by reading 32 MiB (13 ms every time). **For real GPU use under Android: `cached_mmap=N`**
   (then writable mappings are write-combined, and read-only ones cached with a working
   `DMA_BUF_IOCTL_SYNC` — as under Ubuntu), or a kernel patch that with `Y` keeps synchronization
   for buffers used by the GPU. I did not change the parameter (the running SurfaceFlinger with llvmpipe uses it).
2. **RGBA_8888 / RGBX_8888 — done** (patch 0003, results above). Not tested: a real
   window surface (`eglCreateWindowSurface` on an `ANativeWindow`, the `droid_*` path with
   `EGL_ANDROID_image_native_buffer`) — the test goes through dma-buf/EGLImage, which at the gallium level is the
   same import (`resource_from_handle` with the same `pipe_format`), but `platform_android.c` (gralloc
   queries, `numFds`, stride) was not exercised. Also not tested: RGB_565 and XRGB8888 as a texture.
3. **The conversion in `pipe->blit` is on the CPU** (RGBA↔BGRA): correct but slow (the whole frame through the CPU,
   with the workaround from item 1 another 2 × 13 ms). Affects `glReadPixels(GL_RGBA)` from a BGRA target,
   `glCopyTexImage2D`/`glBlitFramebuffer` between orderings. A scaled blit with conversion is not
   handled (message `grate: blit … not converted`, result with R/B swapped). The fast path is
   drawing through gr3d (u_blitter) — not done.
4. **GLES 2.0 only** (`GL_VERSION OpenGL ES 2.0`, `-Dopengl` without GL 3). Reported extensions (fact,
   from `eglt`): among others `GL_OES_EGL_image`, `GL_OES_EGL_image_external` (works for RGBA, item (a2)),
   `GL_EXT_texture_format_BGRA8888`, `GL_EXT_read_format_bgra`, `GL_OES_rgb8_rgba8`,
   `GL_OES_vertex_array_object`, `GL_OES_element_index_uint`, `GL_OES_packed_depth_stencil`,
   `GL_OES_depth24`, `GL_OES_standard_derivatives`, `GL_EXT_discard_framebuffer`,
   `GL_EXT_map_buffer_range`, `GL_OES_mapbuffer`, `GL_EXT_unpack_subimage`, `GL_KHR_debug`,
   `GL_OES_EGL_sync`, `GL_OES_texture_npot`; **missing**: `GL_EXT_texture_rg` (no R8/RG88 format in
   `grate_pixel_format`), `GL_OES_texture_half_float`, `GL_EXT_texture_storage`,
   `GL_EXT_multisampled_render_to_texture`, `GL_KHR_blend_equation_advanced`, `GL_EXT_shader_framebuffer_fetch`
   (`PIPE_CAP_FBFETCH` = 0, although the hardware reads the target). EGL: `EGL_KHR_fence_sync`, `EGL_KHR_wait_sync`,
   `EGL_KHR_image_base`, `EGL_EXT_image_dma_buf_import(_modifiers)`, `EGL_ANDROID_image_native_buffer`,
   `EGL_ANDROID_framebuffer_target`, `EGL_ANDROID_recordable`, `EGL_ANDROID_blob_cache`,
   `EGL_KHR_surfaceless_context`; **no `EGL_ANDROID_native_fence_sync`** (`PIPE_CAP_NATIVE_FENCE_FD` = 0).
   Assumptions (not checked in the AOSP/Skia sources): RenderEngine and hwui in Android 13 try ES 3
   and fall back to ES 2; Skia on ES 2 without `GL_EXT_texture_rg` keeps glyph masks in `GL_ALPHA8` (grate has
   A8); without native fences SurfaceFlinger waits with `glFinish`/`eglClientWaitSync`. Video/camera (YUV) will not
   work: no YUV formats in grate.
5. **`GL_MAX_TEXTURE_SIZE` 2048**: a buffer wider/taller than 2048 (e.g. a wallpaper larger than the screen —
   assumption) cannot be imported as a texture.
6. **Strips/fans cost an index upload on every draw:** the driver reports
   `PIPE_CAP_SUPPORTED_PRIM_MODES` = `TRIANGLES` only, so u_vbuf + primconvert turn every
   `GL_TRIANGLE_STRIP`/`FAN` into indices uploaded to a stream buffer (measured: 12 B per
   quad draw). With `cached_mmap=Y` and the workaround that was one cache flush (13 ms) per
   draw — which is why the measurements use two triangles from a VBO. This also applies to Linux (CPU overhead).
   `tgr_3d.xml.h` knows `TGR3D_PRIMITIVE_TYPE_TRIANGLE_STRIP`/`_FAN`, and `grate_draw_vbo` already has
   splitting of strips into overlapping chunks — whether the hardware draws them correctly I did not check;
   enabling them in the cap was not part of this work.
7. **Linker namespaces** (assumption): the EGL loader loads the driver in the `sphal` namespace;
   I assume `/vendor/lib` is on the search path (for `libglapi_grate.so`), and `/vendor/lib/grate/`
   falls within the permitted paths. `eglt` from `/data/local/tmp` works (checked), but in a different namespace.
8. **SELinux:** `vendor_file_contexts` has no `same_process_hal_file` rule for `/vendor/lib/egl` or
   for our files; under enforcing, app processes will not map `vendor_file` (if the system is
   permissive — irrelevant).
9. **DRM node:** the Android/surfaceless platform takes the first render node that passes the driver
   probe — on the tablet `renderD128` (checked: both `eglt` modes run on the GPU, "GL_RENDERER Tegra").
10. **minigbm buffers** (assumption): `numFds == 1` for RGB formats (first fd = dma-buf, offset 0,
    linear); `grate_screen_resource_from_handle` rejects offset ≠ 0. **Pitch: checked and fixed** —
    gralloc aligns rows to 256 B, the texture unit reads 64/16 B; since patch 0008 such buffers are
    sampled through a copy (section "Rendering bugs under Android").
11. Release build with `NDEBUG`. `eglt -m pbuffer` loads `gralloc.gbm.so` into the process (+ the vendor
    `libdrm.so`, `libgbm_mesa.so`); our libdrm symbols are hidden — works (checked).

## Back to Linux (Ubuntu, `build/grate3d/20-grate-driver.patch`)

Patches 0003–0005 and 0007–0009 touch only the driver directory and apply to the same source as the
Linux build. 0007–0009 under Linux: (5) `RGB5_A1` textures now have correct components; (6) an imported
buffer (DRI3, dma-buf, EGLImage) with a pitch other than `align(w×bpp, 64/16)` is sampled through a
2D copy refreshed after every flush — until now it was sampled with wrong rows, so this is also a fix,
but it costs (check whether X pixmaps / `s2present` buffers have such a pitch: with a compatible pitch nothing
changes); (7) POT textures with mipmaps are sampled trilinearly (until now level 0), `glGenerateMipmap`
is computed on the CPU; scaled `glBlitFramebuffer` and blits of levels ≠ 0 go through the CPU instead of a wrong 2D copy.
1:1 BGRA→BGRA copies at level 0 and the whole BGRA window path are unchanged. Behaviour changes under Linux worth knowing: (1) BGRA/BGRX target — programs and
gr2d copies unchanged (by construction; not run on Linux, `run-t4.sh` to be done after
porting); (2) **`GL_RGBA` textures and FBOs become R8G8B8A8 resources** (st picks the first
supported format): `GL_RGBA/GL_UNSIGNED_BYTE` upload is now a memcpy instead of an R/B swap on the CPU,
and FBOs with a `GL_RGBA` texture (presumably WebKit's too) draw through the `dst_rgba` variant; `glReadPixels(GL_RGBA)` from a BGRA window goes through
the conversion in `pipe->blit` (CPU, like `_mesa_readpixels` before); `glCopyTexImage2D` from a BGRA window to a
`GL_RGBA` texture is now a CPU conversion instead of a gr2d copy — check that the browser does not
do this every frame; (3) patch 0004 fixes a crash on a double dma-buf import; (4) 0005 is
disabled unless the environment variable is set.
