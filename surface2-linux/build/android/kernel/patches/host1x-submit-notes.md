# host1x: kernel-side cost of SUBMIT (2026-12-28)

Two patches for the old-UAPI path (DRM_TEGRA_SUBMIT v1, which grate uses). Both are applied only
by the Android kernel build (`build-android-kernel.sh`), but they live in the shared tree
`downloads/linux/linux-7.4-rc5`, so the next rebuild of the Ubuntu kernel will get them too.
host1x is built in (`CONFIG_TEGRA_HOST1X=y`) and patch 2 changes `struct host1x_bo_mapping`,
so the whole `boot-android.efi` image has to be replaced together with `tegra-drm.ko` (the usual `deploy.sh`).

1. `host1x_bo_pin_lookup_per_bo.py`: `host1x_bo_pin()` with a cache looked the mapping up linearly in
   `cache->mappings`, i.e. among all live BOs the gr3d client had ever pinned
   (shared by all processes). It now searches `bo->mappings` (1–2 entries) under `bo->lock`.
2. `host1x_cache_gather_mappings.py`: the command buffer (gather) was pinned for every job
   without the cache (SG table + `dma_map_sgtable` + CPU cache clean of the whole BO), mapped page by page into
   the host1x IOMMU domain (`tegra_smmu_map`) and unmapped after the job. grate reuses the same
   128 KiB BOs (32768 words) over and over, so the gather now goes through `host->cache` and its IOVA lives as long as the
   BO (released in `__host1x_bo_unpin`). Per job only the CPU cache clean of the words that
   job executes remains. Switch: `/sys/module/host1x/parameters/gather_cache` (Y by default,
   applies to gathers pinned from that moment on).

Measurement (Settings, RenderThread, sampling with the kernel call chain, `grate/perf/` and
`grate/drawer/kstack.py`): `host1x_job_pin` 13.4 % of the thread before, 8.6–9.0 % after patch 1, 4.5 % after
1+2 with the full clean; `host1x_bo_pin` 6.2 % → 3.3 % → 0.7 %. Thread time per frame
(schedstat): Jelly/Wikipedia 10.17 → 9.84 ms (gather_cache N → Y), Settings within noise (±0.3 ms).

Going back: the previous kernel and modules are on the tablet in `/android/kernel.prev-20261228/` and
`/android/modules.prev-20261228/`, on the VM in `build/android/kernel/out-prev-20261228/`
(copy them back to `/android/kernel/` and `/android/modules/7.4.0-rc5-surface2-android/`
from Ubuntu).
