#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0
# Generates a patch against Linux (drivers/gpu/drm/tegra); inserted code is GPL-2.0.
"""tegra-drm: map a buffer object cached when user space maps it read-only.

All GEM mappings are write-combined, which is right for writing but makes reading back very slow:
77 MB/s on the Surface 2, i.e. 80 ms for one 1600x950 frame. WebKitGTK on X11 reads every frame it
shows through such a mapping (gbm_bo_map), which caps scrolling at ~13 frames/s whatever the GPU does.

A mapping made with PROT_READ only (and kept read-only: VM_MAYWRITE is dropped) is now cached. The
reader has to drop stale cache lines before each read with DMA_BUF_IOCTL_SYNC (SYNC_START|SYNC_READ)
on a dma-buf of the object: tegra_gem_prime_begin_cpu_access() already invalidates the CPU caches for
the pages. Nothing is ever dirty through such a mapping, so nothing can be written back over what
the GPU rendered. Writable mappings are unchanged.
"""
import sys
p = sys.argv[1] + "/drivers/gpu/drm/tegra/gem.c"
s = open(p).read()
a = "\t\tvma->vm_page_prot = pgprot_writecombine(prot);\n"
b = """\t\tif (!(vma->vm_flags & VM_WRITE)) {
\t\t\t/* read-only: cached, see DMA_BUF_IOCTL_SYNC */
\t\t\tvm_flags_clear(vma, VM_MAYWRITE);
\t\t\tvma->vm_page_prot = prot;
\t\t} else {
\t\t\tvma->vm_page_prot = pgprot_writecombine(prot);
\t\t}
"""
if "read-only: cached" in s:
    print("tegra gem read-only cached mmap: already applied"); sys.exit(0)
assert s.count(a) == 1, "mmap pattern"
open(p, "w").write(s.replace(a, b))
print("tegra gem read-only cached mmap applied")
