#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0
# Edits a Linux source tree; the inserted code is GPL-2.0.
"""tegra-drm: module parameter cached_yuv (default 0): CPU-cached user mappings for 8-bpp dumb buffers.

With the GPU driver (grate) the global cached_mmap must stay off: the GPU and the CPU share buffers
through coherent (write-combined) mappings. Reading such a mapping runs at ~60 MB/s, and Android's
video path reads every decoded frame from one: the software decoder writes into a gralloc buffer and
mediaserver/SurfaceFlinger read it back (1080p30 H.264: 8 fps).

minigbm allocates every YUV buffer as an 8-bpp dumb buffer and nothing else uses 8 bpp, the GPU never
renders into them, so they can be cached without touching the RGBA path. The two consumers that read
the data from RAM get an explicit flush: the display controller (tegra_plane_prepare_fb) and GPU jobs
that reference the buffer (legacy submit, per relocation).
Applies after tegra_gem_cached_mmap_param.py and tegra_gem_fault_around.py. Idempotent.
Usage: <script> <kernel tree>"""
import sys
d = sys.argv[1] + "/drivers/gpu/drm/tegra/"
g = open(d + "gem.c").read()
if "tegra_cached_yuv" in g:
    print("tegra cached_yuv: already applied"); sys.exit(0)

def rep(s, a, b):
    assert s.count(a) == 1, a
    return s.replace(a, b)

h = open(d + "gem.h").read()
h = rep(h, "\tstruct tegra_bo_tiling tiling;\n};", "\tstruct tegra_bo_tiling tiling;\n\tbool cpu_cached; /* user mappings are CPU-cached, consumers flush */\n};")
h = rep(h, "extern bool tegra_cached_mmap;\n", "extern bool tegra_cached_mmap;\nextern bool tegra_cached_yuv;\n")
open(d + "gem.h", "w").write(h)

g = rep(g, "\tif (IS_ERR(bo))\n\t\treturn PTR_ERR(bo);\n\n\treturn 0;\n}\n\nstatic vm_fault_t tegra_bo_fault(",
"\tif (IS_ERR(bo))\n\t\treturn PTR_ERR(bo);\n\n\tbo->cpu_cached = tegra_cached_yuv && args->bpp == 8;\n\n\treturn 0;\n}\n\nstatic vm_fault_t tegra_bo_fault(")
g = rep(g, "int tegra_bo_dumb_create(struct drm_file *file,", "bool tegra_cached_yuv;\nmodule_param_named(cached_yuv, tegra_cached_yuv, bool, 0644);\nMODULE_PARM_DESC(cached_yuv, \"map 8-bpp dumb buffers (YUV planes) cached for user space\");\n\nint tegra_bo_dumb_create(struct drm_file *file,")
g = rep(g, "\tif (tegra_cached_mmap) { /* fault-around */", "\tif (tegra_cached_mmap || bo->cpu_cached) { /* fault-around */")
g = rep(g, "\t\tif (tegra_cached_mmap) {\n\t\t\tvma->vm_page_prot = prot;", "\t\tif (tegra_cached_mmap || bo->cpu_cached) {\n\t\t\tvma->vm_page_prot = prot;")
g = rep(g, "\tif (bo->pages && !tegra_cached_mmap)\n\t\tdma_sync_sgtable_for_cpu(", "\tif (bo->pages && !tegra_cached_mmap && !bo->cpu_cached)\n\t\tdma_sync_sgtable_for_cpu(")
g = rep(g, "\tif (bo->pages && !tegra_cached_mmap)\n\t\tdma_sync_sgtable_for_device(", "\tif (bo->pages && !tegra_cached_mmap && !bo->cpu_cached)\n\t\tdma_sync_sgtable_for_device(")
open(d + "gem.c", "w").write(g)

p = open(d + "plane.c").read()
p = rep(p, "\tif (tegra_cached_mmap && state->fb) {", "\tif (state->fb) {")
p = rep(p, "\t\t\tif (bo && bo->pages && bo->sgt)\n\t\t\t\tdma_sync_sgtable_for_device(plane->dev->dev,",
"\t\t\tif (bo && bo->pages && bo->sgt && (tegra_cached_mmap || bo->cpu_cached))\n\t\t\t\tdma_sync_sgtable_for_device(plane->dev->dev,")
open(d + "plane.c", "w").write(p)

c = open(d + "drm.c").read()
c = rep(c, "\t\tobj = host1x_to_tegra_bo(reloc->target.bo);\n\t\trefs[num_refs++] = &obj->gem;\n",
"\t\tobj = host1x_to_tegra_bo(reloc->target.bo);\n\t\trefs[num_refs++] = &obj->gem;\n\n\t\t/* cached_yuv: the GPU reads this buffer from RAM */\n\t\tif (obj->cpu_cached && obj->pages && obj->sgt)\n\t\t\tdma_sync_sgtable_for_device(drm->dev, obj->sgt, DMA_TO_DEVICE);\n")
if "linux/dma-mapping.h" not in c:
    c = rep(c, "#include <linux/host1x.h>\n", "#include <linux/dma-mapping.h>\n#include <linux/host1x.h>\n")
open(d + "drm.c", "w").write(c)
print("tegra cached_yuv applied")
