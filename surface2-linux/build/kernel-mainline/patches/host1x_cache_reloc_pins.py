#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0
# Generates a patch against Linux (drivers/gpu/host1x); inserted code is GPL-2.0.
"""host1x legacy submit: keep relocation buffer mappings in the client's BO cache.

Without this every DRM_IOCTL_TEGRA_SUBMIT builds an SG table and dma-maps (cache-syncs) each
target buffer - including the 8 MB framebuffer - and unmaps it again from a worker when the job
is freed. Measured on Surface 2 with xf86-video-opentegra: 7.3 ms per submit, Xorg + kworker at
~90 % CPU each. The cache (already used by planes and the new UAPI) drops mappings when the BO
is freed. User-space maps these buffers write-combined, so no per-job cache sync is needed.
"""
import sys
p = sys.argv[1] + "/drivers/gpu/host1x/job.c"
s = open(p).read()
a = "\t\tmap = host1x_bo_pin(dev, bo, direction, NULL);\n"
b = "\t\tmap = host1x_bo_pin(dev, bo, direction, &client->cache);\n"
if b in s:
    print("host1x reloc pin cache: already applied"); sys.exit(0)
assert s.count(a) == 1, "pin_job pattern"
open(p, "w").write(s.replace(a, b))
print("host1x reloc pin cache applied")
