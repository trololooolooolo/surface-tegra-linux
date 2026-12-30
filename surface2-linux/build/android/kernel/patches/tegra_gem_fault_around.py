#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0
# Edits a Linux source tree; the inserted code is GPL-2.0.
"""tegra-drm: with cached_mmap=1, a page fault on a buffer mapping maps up to 1024 pages at once.

llvmpipe maps and unmaps every buffer for each frame; mapping one page per fault cost ~900 faults per
1280x720 buffer per frame (about a quarter of the rasteriser threads' time was kernel time).
Applies after tegra_gem_cached_mmap_param.py. Idempotent. Usage: <script> <kernel tree>"""
import sys
p = sys.argv[1] + "/drivers/gpu/drm/tegra/gem.c"
s = open(p).read()
if "fault-around" in s:
    print("tegra gem fault-around: already applied"); sys.exit(0)
a = """	offset = linear_page_delta(vma, vmf->address);
	page = bo->pages[offset];

	return vmf_insert_page(vma, vmf->address, page);
"""
b = """	offset = linear_page_delta(vma, vmf->address);
	page = bo->pages[offset];

	if (tegra_cached_mmap) { /* fault-around */
		unsigned long addr = vmf->address & PAGE_MASK;
		pgoff_t first = offset & ~(pgoff_t)1023, i;
		pgoff_t last = min_t(pgoff_t, first + 1024, bo->num_pages);
		pgoff_t vma_pages_n = vma_pages(vma);
		vm_fault_t ret = VM_FAULT_NOPAGE;

		for (i = first; i < last && i < vma_pages_n; i++) {
			unsigned long a = addr + ((long)i - (long)offset) * PAGE_SIZE;
			vm_fault_t r = vmf_insert_page(vma, a, bo->pages[i]);

			if (i == offset)
				ret = r;
		}

		return ret;
	}

	return vmf_insert_page(vma, vmf->address, page);
"""
assert s.count(a) == 1, "pattern"
open(p, "w").write(s.replace(a, b)); print("tegra gem fault-around applied")
