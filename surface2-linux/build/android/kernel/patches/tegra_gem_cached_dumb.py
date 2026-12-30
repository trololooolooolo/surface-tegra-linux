#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0
# Edits a Linux source tree; the inserted code is GPL-2.0.
"""tegra-drm: module parameter cached_dumb (default 0): CPU-cached user mappings for all dumb buffers,
kept coherent with the GPU and the display by flushing while a buffer is mapped.

Follow-up to tegra_gem_cached_yuv.py, whose 8-bpp test never matches on Android: Mesa's gbm creates
every dumb buffer with 32 bpp, a YUV frame is a 32-bpp buffer of a quarter of the width. So the
decision cannot be made by format. Rule instead, for buffers made by DUMB_CREATE (= all of gralloc;
the GPU driver's own buffers come from TEGRA_GEM_CREATE and stay write-combined):
  - user mappings are cached;
  - first mapping (0 -> 1): invalidate the CPU cache, the GPU may have rendered into the buffer;
  - last unmap (1 -> 0): write the cache back;
  - while at least one mapping exists: write back before each consumer reads from RAM, i.e. in the
    legacy job submit (per relocation) and in tegra_plane_prepare_fb().
A window buffer that only the GPU renders is never mapped and costs nothing.
Applies after tegra_gem_cached_yuv.py. Idempotent. Usage: <script> <kernel tree>"""
import sys
d = sys.argv[1] + "/drivers/gpu/drm/tegra/"
g = open(d + "gem.c").read()
if "tegra_cached_dumb" in g:
    print("tegra cached_dumb: already applied"); sys.exit(0)

def rep(s, a, b):
    assert s.count(a) == 1, a
    return s.replace(a, b)

h = open(d + "gem.h").read()
h = rep(h, "\tbool cpu_cached; /* user mappings are CPU-cached, consumers flush */\n",
        "\tbool cpu_cached; /* user mappings are CPU-cached, consumers flush */\n\tatomic_t user_maps; /* live user mappings (cpu_cached only) */\n")
h = rep(h, "extern bool tegra_cached_yuv;\n", "extern bool tegra_cached_yuv;\nextern bool tegra_cached_dumb;\n")
open(d + "gem.h", "w").write(h)

g = rep(g, "\tbo->cpu_cached = tegra_cached_yuv && args->bpp == 8;\n",
        "\tbo->cpu_cached = tegra_cached_dumb || (tegra_cached_yuv && args->bpp == 8);\n")
g = rep(g, "bool tegra_cached_yuv;\n", "bool tegra_cached_dumb;\nmodule_param_named(cached_dumb, tegra_cached_dumb, bool, 0644);\nMODULE_PARM_DESC(cached_dumb, \"map dumb buffers cached for user space, flush for GPU/display while mapped\");\nbool tegra_cached_yuv;\n")
g = rep(g, """const struct vm_operations_struct tegra_bo_vm_ops = {
	.fault = tegra_bo_fault,
	.open = drm_gem_vm_open,
	.close = drm_gem_vm_close,
};
""", """static void tegra_bo_vm_open(struct vm_area_struct *vma)
{
	struct tegra_bo *bo = to_tegra_bo(vma->vm_private_data);

	if (bo->cpu_cached)
		atomic_inc(&bo->user_maps);
	drm_gem_vm_open(vma);
}

static void tegra_bo_vm_close(struct vm_area_struct *vma)
{
	struct tegra_bo *bo = to_tegra_bo(vma->vm_private_data);

	/* last cached mapping goes away: the data must be in RAM for the GPU and the display */
	if (bo->cpu_cached && atomic_dec_and_test(&bo->user_maps) && bo->pages && bo->sgt)
		dma_sync_sgtable_for_device(bo->gem.dev->dev, bo->sgt, DMA_TO_DEVICE);
	drm_gem_vm_close(vma);
}

const struct vm_operations_struct tegra_bo_vm_ops = {
	.fault = tegra_bo_fault,
	.open = tegra_bo_vm_open,
	.close = tegra_bo_vm_close,
};
""")
g = rep(g, "\t\tif (tegra_cached_mmap || bo->cpu_cached) {\n\t\t\tvma->vm_page_prot = prot;",
"""		if (bo->cpu_cached) {
			/* first mapping: drop stale cache lines, the GPU may have written the buffer */
			if (atomic_inc_return(&bo->user_maps) == 1 && bo->sgt)
				dma_sync_sgtable_for_cpu(gem->dev->dev, bo->sgt, DMA_FROM_DEVICE);
			vma->vm_page_prot = prot;
		} else if (tegra_cached_mmap) {
			vma->vm_page_prot = prot;""")
open(d + "gem.c", "w").write(g)

p = open(d + "plane.c").read()
p = rep(p, "\t\t\tif (bo && bo->pages && bo->sgt && (tegra_cached_mmap || bo->cpu_cached))",
        "\t\t\tif (bo && bo->pages && bo->sgt && (tegra_cached_mmap || (bo->cpu_cached && atomic_read(&bo->user_maps) > 0)))")
open(d + "plane.c", "w").write(p)
c = open(d + "drm.c").read()
c = rep(c, "\t\tif (obj->cpu_cached && obj->pages && obj->sgt)\n", "\t\tif (obj->cpu_cached && atomic_read(&obj->user_maps) > 0 && obj->pages && obj->sgt)\n")
open(d + "drm.c", "w").write(c)
print("tegra cached_dumb applied")
