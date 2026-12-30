#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0
# Edits a Linux source tree; the inserted code is GPL-2.0.
"""host1x: find a cached mapping through the BO's own mapping list, not by walking the whole cache.

host1x_bo_pin() with a cache walked cache->mappings linearly. With the reloc pin cache
(build/kernel-mainline/patches/host1x_cache_reloc_pins.py) the gr3d client's cache holds a mapping
for every live buffer any process ever drew with (hundreds to thousands under Android), and the
legacy submit pins once per relocation: host1x_bo_pin was 7.6-11 % of an app's RenderThread
(build/android/grate/README.md, YouTube Music). A BO has only a few mappings (one per client cache
and direction), all on bo->mappings, so look there.

Locking: entries leave bo->mappings only in __host1x_bo_unpin(), which for a cached mapping runs
under cache->lock (held here) and takes bo->lock (taken here for the walk), so a mapping found with
mapping->cache == cache cannot go away before kref_get(). Same result as the old walk: the cache
key is (bo, direction). Idempotent. Usage: <script> <kernel tree>"""
import sys
p = sys.argv[1] + "/drivers/gpu/host1x/bus.c"
s = open(p).read()
if "host1x_bo_find_cached" in s:
    print("host1x bo pin per-bo lookup: already applied"); sys.exit(0)

old = """	if (cache) {
		mutex_lock(&cache->lock);

		list_for_each_entry(mapping, &cache->mappings, entry) {
			if (mapping->bo == bo && mapping->direction == dir) {
				kref_get(&mapping->ref);
				host1x_bo_get(bo);
				goto unlock;
			}
		}
	}
"""
new = """	if (cache) {
		mutex_lock(&cache->lock);

		mapping = host1x_bo_find_cached(bo, dir, cache);
		if (mapping) {
			host1x_bo_get(bo);
			goto unlock;
		}
	}
"""
assert s.count(old) == 1, "host1x_bo_pin cache walk"
s = s.replace(old, new)

anchor = "struct host1x_bo_mapping *host1x_bo_pin(struct device *dev, struct host1x_bo *bo,\n"
helper = """/*
 * A cached mapping of @bo for @dir in @cache, with a reference taken, or NULL. Called with
 * cache->lock held. Looks only at the few mappings of this BO instead of the whole cache.
 */
static struct host1x_bo_mapping *host1x_bo_find_cached(struct host1x_bo *bo,
						      enum dma_data_direction dir,
						      struct host1x_bo_cache *cache)
{
	struct host1x_bo_mapping *mapping, *found = NULL;

	spin_lock(&bo->lock);
	list_for_each_entry(mapping, &bo->mappings, list) {
		if (mapping->cache == cache && mapping->direction == dir) {
			kref_get(&mapping->ref);
			found = mapping;
			break;
		}
	}
	spin_unlock(&bo->lock);

	return found;
}

"""
assert s.count(anchor) == 1, "host1x_bo_pin definition"
s = s.replace(anchor, helper + anchor)
open(p, "w").write(s)
print("host1x bo pin per-bo lookup applied")
