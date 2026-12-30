#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0
# Edits a Linux source tree; the inserted code is GPL-2.0.
"""tegra-drm: module parameter cached_mmap (default 0, /sys/module/tegra_drm/parameters/cached_mmap).

Android here renders everything on the CPU (llvmpipe). SurfaceFlinger samples every app buffer through
a writable, write-combined mapping, and reading such a mapping runs at ~60 MB/s (build/android/tests/
dumbread.c): 130 ms per full-screen layer, 0.5 s per composed frame.

With cached_mmap=1 writable user mappings are cached too. Nothing but the CPU writes these buffers, so
the only consumer that needs the data in RAM is the display controller: the frame buffer is flushed in
tegra_plane_prepare_fb(). begin_cpu_access must then not invalidate (it would throw away dirty lines).
Applies after build/kernel-mainline/patches/tegra_gem_ro_cached_mmap.py. Idempotent.
Usage: <script> <kernel tree>"""
import sys
d = sys.argv[1] + "/drivers/gpu/drm/tegra/"
g = open(d + "gem.c").read()
if "tegra_cached_mmap" in g:
    print("tegra cached_mmap param: already applied"); sys.exit(0)

def rep(s, a, b):
    assert s.count(a) == 1, a
    return s.replace(a, b)

g = rep(g, "int __tegra_gem_mmap(struct drm_gem_object *gem, struct vm_area_struct *vma)\n",
"""bool tegra_cached_mmap;
module_param_named(cached_mmap, tegra_cached_mmap, bool, 0644);
MODULE_PARM_DESC(cached_mmap, "map buffers cached for user space (CPU-only rendering)");

int __tegra_gem_mmap(struct drm_gem_object *gem, struct vm_area_struct *vma)
""")
g = rep(g, "\t\tif (!(vma->vm_flags & VM_WRITE)) {\n\t\t\t/* read-only: cached, see DMA_BUF_IOCTL_SYNC */",
"\t\tif (tegra_cached_mmap) {\n\t\t\tvma->vm_page_prot = prot;\n\t\t} else if (!(vma->vm_flags & VM_WRITE)) {\n\t\t\t/* read-only: cached, see DMA_BUF_IOCTL_SYNC */")
g = rep(g, "\tif (bo->pages)\n\t\tdma_sync_sgtable_for_cpu(drm->dev, bo->sgt, DMA_FROM_DEVICE);",
"\tif (bo->pages && !tegra_cached_mmap)\n\t\tdma_sync_sgtable_for_cpu(drm->dev, bo->sgt, DMA_FROM_DEVICE);")
g = rep(g, "\tif (bo->pages)\n\t\tdma_sync_sgtable_for_device(drm->dev, bo->sgt, DMA_TO_DEVICE);",
"\tif (bo->pages && !tegra_cached_mmap)\n\t\tdma_sync_sgtable_for_device(drm->dev, bo->sgt, DMA_TO_DEVICE);")
if "linux/module.h" not in g:
    g = rep(g, "#include <linux/dma-buf.h>\n", "#include <linux/dma-buf.h>\n#include <linux/module.h>\n")
open(d + "gem.c", "w").write(g)

p = open(d + "plane.c").read()
a = "\terr = drm_gem_plane_helper_prepare_fb(plane, state);\n"
b = a + """
\tif (tegra_cached_mmap && state->fb) {
\t\tunsigned int n = state->fb->format->num_planes, k;

\t\t/* CPU-rendered frame: write the cache back before the display controller reads it */
\t\tfor (k = 0; k < n; k++) {
\t\t\tstruct tegra_bo *bo = tegra_fb_get_plane(state->fb, k);

\t\t\tif (bo && bo->pages && bo->sgt)
\t\t\t\tdma_sync_sgtable_for_device(plane->dev->dev, bo->sgt, DMA_TO_DEVICE);
\t\t}
\t}
"""
p = rep(p, a, b)
if "linux/dma-mapping.h" not in p:
    p = rep(p, "#include <linux/iommu.h>\n", "#include <linux/dma-mapping.h>\n#include <linux/iommu.h>\n")
open(d + "plane.c", "w").write(p)
h = open(d + "gem.h").read()
h = rep(h, "int __tegra_gem_mmap(", "extern bool tegra_cached_mmap;\nint __tegra_gem_mmap(")
open(d + "gem.h", "w").write(h)
print("tegra cached_mmap param applied")
