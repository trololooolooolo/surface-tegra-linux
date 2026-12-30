# Tegra 4 (T114) fragment processor — findings from measurements on the Surface 2

Everything below was measured 2026-12-23 on the tablet with the `tools/assembler` / `tools/glsltest` tools
from the grate set (`exp/run.sh`, `exp/dump.sh`, the `exp/*.txt` files), `alu_buffer_size = 1`,
old UAPI (`GRATE_FORCE_OLD_UAPI=1`). ISA documentation: `downloads/grate/grate/docs/`.

## Registers

- **There are 12 registers per pixel**: the `r0..r3` row and the "global" `g0..g7` (indices 16..23).
  Each is one fp20 value or two fx10 (`.l`/`.h`) — the halves work in `g` too.
  Values survive any number of EXEC instructions (tests e2b, g2, t6).
- **`r4..r15` are NOT per pixel** at `alu_buffer_size = 1` — they hold other pixels' data
  (tests w2, t4). Do not use them. `r4` = the fragment's w, only for `sfu: rcp r4`.
- `alu_buffer_size > 1` (NVIDIA's compiler sets 2..4 and uses `r4..r15` with row rotation):
  on the T114 with the open stack nothing correct gets drawn, including NVIDIA's own code (test c2.frag).
  Unresolved — there are no traces of an NVIDIA driver for the T114.
- MFU (`sfu`, `ipl`) and TEX work only on `r0..r3`. `sfu` on `r5` gives garbage (z2).

## ALU packets (4 slots)

- A write to a register (row and global) is **visible only to the packet 2 further on** in the
  same EXEC or from the next EXEC (t1, t2, t3, t8, g3). The immediately following packet and the slots
  of the same packet read the old value (t7).
- **The `alu0..alu3` latches**: slot *i* of packet *k+1* can read `alu_i` = the result of slot *i* of packet
  *k* (h2, l2). Reading `alu_j` of another slot works only when slot *j* in the current packet is
  a NOP (l3). Reading another slot's latch **within the same packet is unreliable** (l1, l4).
- The `lp` target = a result to the latch only (no register).
- Accumulation: `(other)` on ALU1 and ALU2 adds their results to ALU0 → a 3-component dot product
  in one packet (w4, h5). ALU3 `(other)` goes only to ALU2 — it does not chain (v5).
  `(this)` adds the previous slot's result, without accumulation (x6).
- At most 3 packets per EXEC (the assembler does not accept more; the T114's wider format was not investigated).
- A condition code `(gt)` etc. yields 0/1; `-#1`, `* 2`, `.l/.h` work as in the documentation.

## MFU / interpolation

- The barycentric weights have to be set in **every** EXEC that fetches a varying
  (`sfu: rcp r4`, `mul0: bar, sfu, bar0`, `mul1: bar, sfu, bar1`) — re-fetching in a second
  EXEC works (e1); `ipl` alone without setting the weights gives wrong `r0`, `r1` (x5).
- `ipl` writes component *k* of the TRAM row into `r_k`; up to 3 MFU instructions per EXEC.
- `sfu` (frc, rcp, rsq…) works in place on `r0..r3`, the result available to the ALU of the same EXEC (z1).

## Order in the result

`store rt1, r2, r3`: `r2.l`=R, `r2.h`=G, `r3.l`=B, `r3.h`=A (fx10).

## NVIDIA's compiler as a reference

`downloads/l4t-r17/` (the public L4T R17.1 package for the Tegra 4) → `libcgdrv.so` + `libnvos.so`
on the tablet in `~/src/l4t-libs`. `LD_LIBRARY_PATH=~/src/l4t-libs ~/src/grate-tests/build/tools/cgc -F file.frag`
shows the code NVIDIA generates (Tegra 2/3 format; `unknown0` = alu_buffer_size,
`unknown1` = EXEC count). Used purely as a black box for inspecting results.

## Additions from stage 3 (2026-12-23)

- **Reading the render target:** the PSEQ word `1<<23 | rt<<16 | set<<1` (rt 1 = the first color buffer; set 0 → r0,r1; 1 → r2,r3) reads the current pixel as 4× fx10 in the same layout as `store` (for BGRA: r0.l=B, r0.h=G, r1.l=R, r1.h=A). The value is already visible in packet 0 of that EXEC. Test: `exp/p1.txt`, `exp/p2.txt` (background 0.3 + constants → 0xCB987F66).
- **Textures:** the TEX result is true RGBA (r.l=R, r.h=G, r+1.l=B, r+1.h=A) if the BGRA memory is described with format 0xe (BGRA8888). Rows: POT → alignment to 16 B, NPOT → to 64 B (2×2 RGBA works with pitch 16, not with 8/32/64; 3×3…200×200 work only with 64).
- **Depth:** a Z16 buffer with a pitch aligned to 256 B is addressed by the hardware differently than linearly — a 2D clear of the window rectangle alone leaves unscrubbed 8 px blocks every 24 px (a 300×300 window). Clearing the full pitch width and a height aligned to 16 removes the problem.
- **Perspective:** `sfu: rcp r4` + `mul0/mul1` in every EXEC that fetches varyings gives perspective-correct interpolation (test `t4` "perspective uv/texture", w=1…2).
- **Drawing:** `DRAW_PRIMITIVES` accepts at most 4096 indices; longer meshes = several `DRAW_PARAMS`/`DRAW_PRIMITIVES` pairs in one job (strips with an overlap of 2, an even step).
- **Vertex translator:** 32 temporary registers, an instruction addresses one constant and one attribute; the position must be in export 0.

## Additions from stage 4 (2026-12-23, browser)

- **Constants in an ALU packet:** the ALU3 slot can be turned into three fp20 constants (`imm0..imm2`, source registers 28..30; bits 4..23, 24..43, 44..63 of the slot's two words, words without swapping order). It works on the T114, including `imm × imm` and across several packets of one EXEC (`exp/i1.txt` → 0xFFBF407F, `exp/i2.txt` → 0xDF6040FF).
- **There are exactly 32 uniform registers** (0x820..0x83f, sources 32..63). Shifting the numbering beyond 32 breaks results (t4: 41/43 with base 28, 24/43 with 32), without hangs.
- **Program length:** the T114 ALU schedule word has 8-bit fields for packet count (bits 8..15) and address (16..23) alongside the old 2+6-bit fields. A program with 74 packets works (t4 "blur loop, 16 lookups"). **Per EXEC up to 7 packets work**; 8 gives a wrong image (t4 with a limit of 8: 1 error in the single program with 8 packets).
- **Stencil:** a separate S8 buffer as render target 2. `STENCIL_FRONT1/BACK1` (0x400/0x401: value mask bits 0..7, function 8..10), `STENCIL_PARAMS` 0x402 (TEST bit 5, WRITE_EARLY bit 6, |0x8), `FRONT2/BACK2` 0xe28/0xe29 (reference value from bit 17, fail/zfail/zpass operations, write mask bits 9..16). The "late" mode from libgrate (0x40f=0x60, `DW store stencil`) writes nothing on the T114 — only the early one is used, so `discard` does not undo the stencil write.
- **Fragment position:** source registers 72/73 = 8192 + x, 8192 + y (integers); y counted **from the top row** of the target, the same in a window and in an FBO.
- **Queuing:** the 3D unit must not be programmed while it is drawing. Several draws in one job without waiting halts the channel in the middle of the next draw's state (`cdma_timeout`, register 0x753 or 0xe44) and the unit stays blocked until the tablet is restarted. Correctly: after each `DRAW_PRIMITIVES` a syncpoint increment with an OP_DONE condition, and before the next draw a host1x `WAIT_SYNCPT_BASE` command (class 1, register 9: syncpoint, base from `DRM_TEGRA_GET_SYNCPT_BASE`, offset = the number of the job's increments so far). The kernel loads the base with the syncpoint value at the start of every job.
- GATHER in host1x: a 14-bit length field (≤ 16383 words) — the job is closed at 16000 words.
- dma-buf: `lseek(fd, 0, SEEK_CUR)` returns EINVAL; size only via `SEEK_END`.
- **Latch after a write to a half:** when a slot writes a result only to a register half (`g0.l*` / `g0.*h`), the `aluN` latch must be read in the next packet as fx10 with **the same** half (`alu0.l`, `alu1.h`); reading it as fp20 or the other half gives 0 (`exp/L1.txt` → 0xFFBF0000, `exp/L2.txt` → 0xFFBF407F, `exp/L3.txt` → 0xFFBF0000). Two slots of one packet can write two halves of the same register, including 0/1 condition results (`exp/c1..c4.txt`).

## Additions from stage 5 (2026-12-23, fragment compiler for the browser)

- **A register write vs an empty packet:** a value written to a register in packet `p` is readable from `p+2`. Leaving one empty packet (all NOPs) is much cheaper than a new EXEC — so the compiler also tries the packet "one past the end." Clipping WebKit's rounded corners: 25 → 13 EXEC.
- **Output color in halves:** a color component that is only waiting for the others can go straight into a register half (fx10, with saturation) — four components take 2 registers instead of 4, without changing the result (it is clamped and shortened anyway when written to r2/r3). This lets 4-color Skia gradients with blending fit.
- **`1/sqrt(x)`:** `RCP(SQRT(x))` is a single `RSQ` function (one EXEC instead of two).
- **The hardware has no loops or jumps**, so: (1) loops with a constant iteration count are unrolled by NIR (`max_unroll_iterations = 1000`, because the traversal cost limit is `iterations × body ≤ limit × 26`); (2) loops and conditions dependent on a uniform (`u_roundedRectNumber`) are compiled **separately for each uniform value** (`finalize_nir` + `set_inlinable_constants`, at most 12 variants per shader). Mesa's `nir_find_inlinable_uniforms` analysis did not know `load_ubo_vec4` (the NIR→TGSI path) — added in `src/compiler/nir/nir_inline_uniforms.c` (the only patch file outside the driver directory; `sync.sh` copies it together with the driver).
- **Expressions of only uniforms are computed by the CPU:** everything that depends only on constants and uniforms (sums, products, `1/radius`, comparisons) the compiler lifts out of the pixel program into the `info.exprs` array; the driver computes it when loading uniforms (`grate_fp_eval_exprs`) and writes the results into uniform registers or into packet constants. This frees registers (without it, rounded clipping did not fit in 12) and packets. Diagnostic off switch: `GRATE_NO_FOLD=1`.
- **Diagnostics:** `GRATE_MAX_EXECS=n` skips draws with programs longer than `n` EXEC (a check of whether a page is fill-limited); `GRATE_NO_FX10_OUT=1` disables color halves.
- **A race in Mesa:** the `u_index_init()`/`u_unfilled_init()` tables fill on first use without a lock; two WebKit drawing threads hit an empty table (SIGSEGV at address 0 in `primconvert_init_draw`). The driver fills them at screen creation.
- **Unresolved:** memory controller errors `idxsrd: read @0x0284… EMEM address decode error` (reading indices/vertices from an address below RAM) appear in bursts while scrolling in WebKit and in glmark `jellyfish`; without visible effects and without hangs.
- **Buffers (CMA):** `CmaFree` in `/proc/meminfo` does not say how much the GPU uses — the kernel fills the CMA area with movable memory and frees it on demand; look at `cma_alloc_fail` in `/proc/vmstat`. The free-buffer cache in `drm/tegra_bo_cache.c`: at most 24 MB, size classes by 1/8 from 256 KiB, large buffers do not linger 60 s, after a `GEM_CREATE` error a flush and a second try.
- **Video in WebKit (GPU mode):** the green stripe on the right (64 px of row padding from the decoder) is not the driver but `libgstgl` on GLES 2 — a fixed copy in `/opt/grate/lib`, see `build/gst-gl/`. The driver must keep reporting `GL_EXT_unpack_subimage`.

## Addendum 2026-12-26 (Android, `build/android/grate/`, patch `mesa-0003`)

- **R,G,B,A byte order in memory:** a texture in format 0xd (RGBA8888) over R,G,B,A memory gives true RGBA in TEX (just as 0xe does over B,G,R,A). Render target 0xd stores and loads `r2.l, r2.h, r3.l, r3.h` (read: `r0.l…r1.h`) exactly in memory byte order, so for an R,G,B,A target a program variant without the R/B swap is enough (`grate_fp_key.dst_rgba`). Measured with the `eglt` dma-buf tests (ABGR/XBGR/ARGB/XRGB8888, copy and src-over, difference ≤ 2).
