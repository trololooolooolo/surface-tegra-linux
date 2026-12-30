#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0
# Edits a Linux source tree; the inserted code is GPL-2.0.
"""Rust binder on 32-bit kernels: BC_FREE_BUFFER carries a binder_uintptr_t (always __u64 in the
uapi), but the driver read it as `usize`, i.e. only 4 bytes on ARM32. The upper half was then parsed
as the next command (0) and the whole write failed with EINVAL forever ("binder: Write failure EINVAL",
libbinder: "mOut.dataSize() > 0 after flushCommands()"). Idempotent. Usage: <script> <kernel tree>"""
import sys
p = sys.argv[1] + '/drivers/android/binder/thread.rs'
s = open(p).read()
old = 'let buffer = self.process.buffer_get(reader.read()?);'
new = 'let buffer = self.process.buffer_get(reader.read::<u64>()? as usize);'
if new in s:
    print('binder_free_buffer_u64: already applied')
elif old in s:
    open(p, 'w').write(s.replace(old, new)); print('binder_free_buffer_u64: applied')
else:
    sys.exit('binder_free_buffer_u64: pattern not found')
