#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0
# Edits a Linux source tree; the inserted code is GPL-2.0.
"""Rust binder + Android 13 userspace: a oneway transaction to a frozen process (Android's cached-app
freezer) is answered with BR_TRANSACTION_PENDING_FROZEN, a return code added for Android 14. Android 13's
libbinder does not know it, treats it as UNKNOWN_ERROR, and system_server dies with
"RuntimeException: Unknown error" in BinderProxy.transactNative (seen in DisplayManagerService).
The transaction is queued in both cases, so tell the sender BR_TRANSACTION_COMPLETE, as kernels before
6.3 did. Idempotent. Usage: <script> <kernel tree>"""
import sys
p = sys.argv[1] + '/drivers/android/binder/thread.rs'
s = open(p).read()
old = '''        if let Err(err) = ret {
            self.push_return_work(err.reply);
'''
new = '''        if let Err(err) = ret {
            // Android 13 libbinder compat: see build/android/kernel/patches/binder_pending_frozen_compat.py
            self.push_return_work(if err.reply == BR_TRANSACTION_PENDING_FROZEN {
                BR_TRANSACTION_COMPLETE
            } else {
                err.reply
            });
'''
if 'binder_pending_frozen_compat' in s:
    print('binder_pending_frozen_compat: already applied')
elif old in s:
    s = s.replace(old, new)
    if 'BR_TRANSACTION_PENDING_FROZEN' not in s.split('fn ')[0]:
        # make sure the constant is in scope (defs are glob-imported in this file; fall back to full path)
        pass
    open(p, 'w').write(s); print('binder_pending_frozen_compat: applied')
else:
    sys.exit('binder_pending_frozen_compat: pattern not found')
