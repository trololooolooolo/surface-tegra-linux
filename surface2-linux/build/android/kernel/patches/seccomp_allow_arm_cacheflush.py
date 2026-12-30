#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0
# Edits a Linux source tree; the inserted code is GPL-2.0.
"""seccomp (32-bit ARM): always allow the ARM-private cacheflush call.

Android's media.swcodec runs under a minijail seccomp filter that does not list cacheflush. On this
system the gralloc mapper in that process loads Mesa with llvmpipe (the only renderer in the vendor
Mesa), whose JIT calls __clear_cache() -> cacheflush: the Codec2 software decoders die with SIGSYS
on first use, which is why Waydroid forces the old single-threaded OMX decoders
(debug.stagefright.ccodec=0; 1080p H.264 then reaches 7 fps). cacheflush only flushes the caller's
own instruction cache, so letting it through a filter gives a sandboxed process nothing new.
Idempotent. Usage: <script> <kernel tree>"""
import sys
p = sys.argv[1] + "/kernel/seccomp.c"
s = open(p).read()
a = """	smp_rmb();

	populate_seccomp_data(&sd);

	filter_ret = seccomp_run_filters(&sd, &match);
"""
b = """	smp_rmb();

#ifdef CONFIG_ARM
	if (this_syscall == __ARM_NR_cacheflush) /* s2: arm-cacheflush-allowed */
		return true;
#endif

	populate_seccomp_data(&sd);

	filter_ret = seccomp_run_filters(&sd, &match);
"""
if "arm-cacheflush-allowed" in s:
    print("seccomp arm cacheflush: already applied"); sys.exit(0)
assert s.count(a) == 1, "pattern"
open(p, "w").write(s.replace(a, b)); print("seccomp arm cacheflush applied")
