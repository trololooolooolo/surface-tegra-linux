# libs2fastm — fast rounding for llvmpipe (Android, 32-bit ARM)

llvmpipe on ARMv7 has no vector `round`/`floor`, so the generated shaders call `libm` for
every number (`nearbyintf`, `floorf`…). Bionic's `nearbyintf` saves and restores the FP environment on
every call. `libs2fastm.so` (constructor in `patchm.c`) redirects these 6 `libm` functions to the
versions in `fastm.c` — only in processes that load Mesa, because it is added as `DT_NEEDED` to
`overlay/vendor/lib/libgallium_dri.so` (`patchelf --add-needed`, original in `images/waydroid/vendor-tree`).

A system-wide `LD_PRELOAD` does NOT work: binaries in APEX namespaces cannot find the library
and the linker kills them (Android does not come up, boot #13).

Build: `arm-linux-gnueabihf-gcc` commands as in the shell history (`-mfloat-abi=softfp -marm -nostdlib`, bionic
stubs in `stubs/`). Off in one process: `S2FASTM=0`; entirely: remove both files from `overlay/vendor/lib/`.

Processes in a seccomp sandbox (e.g. `media.swcodec`) are killed for `mprotect(PROT_EXEC)`, so the constructor
first reads `Seccomp:` from `/proc/self/status` and changes nothing when a filter is active (2026-12-26:
without this the Codec2 decoder died on its first use of gralloc).
