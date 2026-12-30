#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0
# Edits a Linux source tree; the inserted code is GPL-2.0.
"""host1x legacy submit: keep the command buffer (gather) mappings between jobs.

For every job pin_job() pinned each gather with no cache (tegra_bo_pin: SG table allocation +
dma_map_sgtable), allocated an IOVA and mapped it page by page into host1x's own IOMMU domain
(tegra_smmu_map, spinlock with interrupts off per page), and host1x_job_unpin() undid all of it
(iommu_unmap + TLB flush, free_iova, dma_unmap). libdrm-tegra recycles its command buffers through
a BO cache, so the same few gathers come back every frame. Profile of Settings' RenderThread on
the Surface 2 (build/android/grate/README.md): host1x_job_pin 13 % of the thread, ~9 % of it this.

Now the gather is pinned through host->cache (unused until now) and its IOVA mapping lives as long
as that cached mapping: it is torn down in __host1x_bo_unpin() when the BO is freed
(host1x_bo_clear_cached_mappings). Per job only the CPU cache clean of the gather remains
(dma_sync_sgtable_for_device; needed if user space ever maps it cached).
host1x_job_unpin() unmaps only what pin_job() mapped for this job (new field iova_size): before it
called iommu_unmap() on host1x's domain also for the relocation targets' addresses, which belong to
the clients' domains. Switch: host1x.gather_cache (bool, default Y, 0644; applies to gathers pinned
from then on). Changes struct host1x_bo_mapping: tegra-drm.ko must be rebuilt with the kernel.
Applies after host1x_bo_pin_lookup_per_bo.py. Idempotent. Usage: <script> <kernel tree>"""
import sys
t = sys.argv[1]
def rep(s, a, b):
    assert s.count(a) == 1, a
    return s.replace(a, b)

def part2(j):
    """clean only the words the job uses: the BO is 32 pages (grate_context.c: 32768 words)"""
    j = rep(j, """static int pin_job(struct host1x *host, struct host1x_job *job)
""", """/* CPU cache clean of the part of a gather this job executes (cached mapping, pin_job) */
static void host1x_sync_gather(struct host1x_bo_mapping *map, size_t offset, size_t len)
{
	size_t pos = 0, end = offset + len;
	struct scatterlist *sg;
	unsigned int i;

	for_each_sgtable_dma_sg(map->sgt, sg, i) {
		size_t l = sg_dma_len(sg);

		if (pos + l > offset && pos < end) {
			size_t s = max(offset, pos) - pos;
			size_t e = min(end, pos + l) - pos;

			dma_sync_single_range_for_device(map->dev, sg_dma_address(sg), s, e - s,
							 DMA_TO_DEVICE);
		}
		pos += l;
		if (pos >= end)
			break;
	}
}

static int pin_job(struct host1x *host, struct host1x_job *job)
""")
    j = rep(j, """				dma_sync_sgtable_for_device(map->dev, map->sgt, DMA_TO_DEVICE);
""", """				host1x_sync_gather(map, g->offset, (size_t)g->words * 4);
""")
    return j

h = open(t + "/include/linux/host1x.h").read()
j = open(t + "/drivers/gpu/host1x/job.c").read()
done1 = "iova_size" in h and "gather_cache" in j
assert done1 or ("iova_size" not in h and "gather_cache" not in j), "partly applied"
rep1 = (lambda s, a, b: s) if done1 else rep

h = rep1(h, """	struct host1x_bo_cache *cache;
	struct list_head entry;
};
""", """	struct host1x_bo_cache *cache;
	struct list_head entry;

	/* host1x's own IOMMU domain: a gather mapped there by pin_job(), phys is its IOVA */
	size_t iova_size;
};
""")
open(t + "/include/linux/host1x.h", "w").write(h)

j = rep1(j, "#define HOST1X_WAIT_SYNCPT_OFFSET 0x8\n", """#define HOST1X_WAIT_SYNCPT_OFFSET 0x8

static bool gather_cache = true;
module_param(gather_cache, bool, 0644);
MODULE_PARM_DESC(gather_cache, "keep command buffer IOMMU mappings between jobs");
""")
j = rep1(j, """		map = host1x_bo_pin(host->dev, g->bo, DMA_TO_DEVICE, NULL);
		if (IS_ERR(map)) {
			err = PTR_ERR(map);
			goto unpin;
		}

		if (host->domain) {
			ssize_t map_err;
""", """		map = host1x_bo_pin(host->dev, g->bo, DMA_TO_DEVICE,
				    READ_ONCE(gather_cache) ? &host->cache : NULL);
		if (IS_ERR(map)) {
			err = PTR_ERR(map);
			goto unpin;
		}

		if (map->cache) {
			/* cached: mapped once, only the CPU cache needs cleaning */
			if (!map->attach)
				dma_sync_sgtable_for_device(map->dev, map->sgt, DMA_TO_DEVICE);
			mutex_lock(&map->cache->lock);
		}

		if (host->domain && map->iova_size) {
			/* IOVA mapping kept from an earlier job (cached mapping) */
			if (map->cache)
				mutex_unlock(&map->cache->lock);
		} else if (host->domain) {
			ssize_t map_err;
""")
j = rep1(j, """			map_err = iommu_map_sgtable(host->domain, iova_dma_addr(&host->iova, alloc),
						    map->sgt, IOMMU_READ);
			if (map_err < 0) {
				__free_iova(&host->iova, alloc);
				err = map_err;
				goto put;
			}

			map->phys = iova_dma_addr(&host->iova, alloc);
			map->size = gather_size;
""", """			map_err = iommu_map_sgtable(host->domain, iova_dma_addr(&host->iova, alloc),
						    map->sgt, IOMMU_READ);
			if (map_err < 0) {
				__free_iova(&host->iova, alloc);
				err = map_err;
				goto put;
			}

			map->phys = iova_dma_addr(&host->iova, alloc);
			map->size = gather_size;
			map->iova_size = gather_size;
			if (map->cache)
				mutex_unlock(&map->cache->lock);
		} else if (map->cache) {
			mutex_unlock(&map->cache->lock);
""")
# error paths inside the mapping branch must drop the cache lock too
j = rep1(j, """			if (!alloc) {
				err = -ENOMEM;
				goto put;
			}
""", """			if (!alloc) {
				if (map->cache)
					mutex_unlock(&map->cache->lock);
				err = -ENOMEM;
				goto put;
			}
""")
j = rep1(j, """			if (map_err < 0) {
				__free_iova(&host->iova, alloc);
				err = map_err;
				goto put;
			}
""", """			if (map_err < 0) {
				__free_iova(&host->iova, alloc);
				if (map->cache)
					mutex_unlock(&map->cache->lock);
				err = map_err;
				goto put;
			}
""")
j = rep1(j, """		if (!job->enable_firewall && map->size && host->domain) {
			iommu_unmap(host->domain, job->addr_phys[i], map->size);
			free_iova(&host->iova, iova_pfn(&host->iova, job->addr_phys[i]));
		}
""", """		/* only gathers mapped for this job; cached ones go with the BO (__host1x_bo_unpin) */
		if (!job->enable_firewall && map->iova_size && !map->cache && host->domain) {
			iommu_unmap(host->domain, job->addr_phys[i], map->iova_size);
			free_iova(&host->iova, iova_pfn(&host->iova, job->addr_phys[i]));
			map->iova_size = 0;
		}
""")
open(t + "/drivers/gpu/host1x/job.c", "w").write(j)

b = open(t + "/drivers/gpu/host1x/bus.c").read()
b = rep1(b, """	if (mapping->cache)
		list_del(&mapping->entry);

	spin_lock(&mapping->bo->lock);
	list_del(&mapping->list);
	spin_unlock(&mapping->bo->lock);
""", """	if (mapping->cache)
		list_del(&mapping->entry);

	spin_lock(&mapping->bo->lock);
	list_del(&mapping->list);
	spin_unlock(&mapping->bo->lock);

	/* a cached gather keeps its IOVA in host1x's domain until here (pin_job) */
	if (mapping->iova_size) {
		struct host1x *host = dev_get_drvdata(mapping->dev);

		if (host && host->domain) {
			iommu_unmap(host->domain, mapping->phys, mapping->iova_size);
			free_iova(&host->iova, iova_pfn(&host->iova, mapping->phys));
		}
		mapping->iova_size = 0;
	}
""")
if '#include "dev.h"' not in b:
    b = rep1(b, '#include "bus.h"\n', '#include "bus.h"\n#include "dev.h"\n')
open(t + "/drivers/gpu/host1x/bus.c", "w").write(b)


j = open(t + "/drivers/gpu/host1x/job.c").read()
if "host1x_sync_gather" not in j:
    j = part2(j)
    open(t + "/drivers/gpu/host1x/job.c", "w").write(j)
    print("host1x gather cache applied")
else:
    print("host1x gather cache: already applied")
