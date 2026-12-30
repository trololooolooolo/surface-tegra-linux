# Rust Binder on a 32-bit ARM kernel with the 64-bit binder ABI: audit

Date: 2026-12-25. Read-only audit of
`downloads/linux/linux-7.4-rc5/drivers/android/binder/` (plus `rust/kernel/{uaccess,page,mm,time,bitmap,id_pool,security}.rs`,
`rust/bindings/lib.rs`, `include/uapi/linux/android/binder.h`). Nothing was built, modified or run.

Tags: **[verified]** = read in this tree (file:line given); **[memory]** = from my knowledge of the
removed C driver (`drivers/android/binder.c`, `binder_alloc.c`) or of AOSP libbinder/libhwbinder,
not re-read here.

## 0. Ground truth on the build inputs

* bindgen output is for 32-bit ARM: `rust/bindings/bindings_generated.rs:2389 BITS_PER_LONG = 32`;
  `rust/uapi/uapi_generated.rs:10163-10164 binder_size_t = __u64, binder_uintptr_t = __u64`;
  `BINDER_CURRENT_PROTOCOL_VERSION = 8` (`uapi_generated.rs:2649`). [verified]
* Rust target `arm-unknown-linux-gnueabi` (`arch/arm/Makefile:153`), bindgen target `arm-linux-gnueabi`
  (`rust/Makefile:466`). Both are AAPCS/EABI: `u64` alignment 8. Bionic armeabi-v7a is also EABI, so
  userspace and kernel layouts agree. [verified for kernel side; EABI rule from the ABI spec]
* Every binder uapi struct contains only `__u32/__s32/__u64` (and a packed `binder_handle_cookie`,
  `#[repr(C, packed)]` at `uapi_generated.rs:~10434`). No pointer, `size_t` or `long` anywhere.
  `binderfs_device` is `char[256] + 2×__u32` (C side only). [verified]
* The ioctl/BC/BR numbers below come from the generated constants; the size field (bits 16-29) is
  what clang computed for ARM and equals the 64-bit ABI size userspace uses:

| code | value | size | driver consumes / produces |
|---|---|---|---|
| BINDER_WRITE_READ | 0xC0306201 | 48 | `BinderWriteRead` 48 |
| BINDER_VERSION | 0xC0046209 | 4 | `binder_version` 4 |
| BINDER_SET_MAX_THREADS | 0x40046205 | 4 | `reader.read()` → `u32` (`process.rs:1674`, `set_max_threads(max: u32)`) |
| BINDER_SET_CONTEXT_MGR | 0x40046207 | 4 | nothing read (ok) |
| BINDER_SET_CONTEXT_MGR_EXT | 0x4018620D | 24 | `FlatBinderObject` 24 |
| BINDER_THREAD_EXIT | 0x40046208 | 4 | nothing read |
| BINDER_GET_NODE_DEBUG_INFO | 0xC018620B | 24 | `BinderNodeDebugInfo` 24 |
| BINDER_GET_NODE_INFO_FOR_REF | 0xC018620C | 24 | `BinderNodeInfoForRef` 24 |
| BINDER_FREEZE | 0x400C620E | 12 | `BinderFreezeInfo` 12 |
| BINDER_GET_FROZEN_INFO | 0xC00C620F | 12 | `BinderFrozenStatusInfo` 12 |
| BINDER_ENABLE_ONEWAY_SPAM_DETECTION | 0x40046210 | 4 | `u32` (`process.rs:1681`, `enabled: u32`) |
| BINDER_GET_EXTENDED_ERROR | 0xC00C6211 | 12 | `ExtendedError` 12 |
| BC_TRANSACTION / BC_REPLY | 0x40406300/01 | 64 | `BinderTransactionData` 64 |
| BC_TRANSACTION_SG / BC_REPLY_SG | 0x40486311/12 | 72 | `BinderTransactionDataSg` 72 |
| BC_FREE_BUFFER | 0x40086303 | 8 | **was 4 (usize inference) – fixed on disk**, `thread.rs:1533` now `read::<u64>()` |
| BC_INCREFS/ACQUIRE/RELEASE/DECREFS | 0x4004630{4..7} | 4 | `update_ref(handle: u32, ..)` (`process.rs:968`) |
| BC_INCREFS_DONE / BC_ACQUIRE_DONE | 0x40106308/09 | 16 | `read::<u64>()` ×2 (`process.rs:1046-1047`) |
| BC_REQUEST/CLEAR_DEATH_NOTIFICATION | 0x400C630E/0F | 12 | `u32` + `u64`, read sequentially, no padding (`process.rs:1277-1278, 1333-1334`) |
| BC_DEAD_BINDER_DONE | 0x40086310 | 8 | `dead_binder_done(cookie: u64, ..)` (`process.rs:1380`) |
| BC_REQUEST/CLEAR_FREEZE_NOTIFICATION | 0x400C6313/14 | 12 | packed `BinderHandleCookie` 12 (`freeze.rs:179, 312`) |
| BC_FREEZE_NOTIFICATION_DONE | 0x40086315 | 8 | `FreezeCookie(u64)` (`freeze.rs:22, 271`) |
| BC_ENTER/EXIT/REGISTER_LOOPER | 0x0000630{b,c,d} | 0 | nothing |
| BR_TRANSACTION / BR_REPLY | 0x80407202/03 | 64 | `write_payload(&*tr)` 64 (`transaction.rs:712`) |
| BR_TRANSACTION_SEC_CTX | 0x80487202 | 72 | `write_payload(&tr_sec)` 72 (`transaction.rs:710`) |
| BR_INCREFS/ACQUIRE/RELEASE/DECREFS | 0x8010720{7..a} | 16 | `self.ptr: u64`, `self.cookie: u64` (`node.rs:194-195, 521-523`) |
| BR_DEAD_BINDER / BR_CLEAR_DEATH_NOTIFICATION_DONE | 0x8008720F/10 | 8 | `cookie: u64` (`node.rs:948, 1132-1133`) |
| BR_FROZEN_BINDER | 0x80107215 | 16 | `BinderFrozenStateInfo` 16 (`freeze.rs:135-136`) |
| BR_CLEAR_FREEZE_NOTIFICATION_DONE | 0x80087216 | 8 | `self.cookie.0: u64` (`freeze.rs:100, 120`) |
| BR_NOOP/SPAWN_LOOPER/TRANSACTION_COMPLETE/… | size 0 | 0 | `write_code` only |
| BR_ERROR | 0x80047200 | 4 | only the code is written, like the C driver [memory]; arch-independent, not a 32-bit issue |

Every BC handler consumes exactly the encoded size and every BR writer produces exactly the encoded
size. The `reader.read()?` calls that rely on type inference were all followed to their callee
signature (`u32`, `u64`, `FlatBinderObject`, `FreezeCookie(u64)`); `buffer_get(ptr: usize)` was the
only one whose parameter was `usize`. [verified]

## 1. MUST FIX before Android can boot

**None remaining in the driver** besides the one you already found:

* `thread.rs:1533` BC_FREE_BUFFER — fixed on disk (`self.process.buffer_get(reader.read::<u64>()? as usize)`).

I found no other read/write whose width comes from `usize`/`isize`/inference instead of the uapi type,
and no ioctl whose struct differs between ARM32 kernel and ARM32-userspace-with-64-bit-ABI.

Environment item that is *not* a 32-bit problem but would look like one (boot blocker if wrong):
servicemanager registers with `FLAT_BINDER_FLAG_TXN_SECURITY_CTX`, so every transaction to handle 0
goes through `security::SecurityCtx::from_secid()` (`thread.rs:1038-1050`). Without an LSM that
implements `secid_to_secctx` (i.e. no SELinux) this returns `EOPNOTSUPP`, the driver logs
`Failed to get security ctx for id …` and every `addService/getService` gets BR_FAILED_REPLY. The C driver
behaved the same way [memory]. `build/android/kernel/out/config` has `CONFIG_SECURITY_SELINUX=y` and
`CONFIG_LSM=…,selinux,bpf`, so this is fine **if** that config is what gets built. Note: the in-tree
`linux-7.4-rc5/.config` changed while I was reading it (at 02:34 it had no RUST, no binder, no
SELinux; it looks like another build is reusing the tree). Make sure the Android build really uses `out/config`.

## 2. Latent findings (do not block a normal Android boot)

### L1. `read()` reports a wrong `read_consumed` when `read_size - read_consumed ≥ 2^32` — likely, 32-bit only
`thread.rs:1589-1592, 1652`
```rust
let read_len = req.read_size.saturating_sub(req.read_consumed);          // u64
... UserSlice::new(UserPtr::from_addr(read_start as usize), read_len as usize).writer()  // truncated
req.read_consumed += read_len - writer.len() as u64;                     // mixes u64 and truncated len
```
With a 32-bit `usize` the writer gets `read_len mod 2^32` bytes, but "consumed" is computed against
the untruncated `read_len`, so `read_consumed` grows by about 4 GiB. The C driver set
`*consumed = ptr - buffer`, which is always right [memory]. libbinder passes `read_size = 256`, so only
garbage input reaches this. No overflow panic is possible (`read_consumed + x ≤ read_size`).
Symptom: none with libbinder; a buggy or malicious caller would read a nonsense `read_consumed`.
Fix:
```diff
@@ fn read(self: &Arc<Self>, req: &mut BinderWriteRead, wait: bool) -> Result {
         let read_start = req.read_buffer.wrapping_add(req.read_consumed);
-        let read_len = req.read_size.saturating_sub(req.read_consumed);
+        let read_len = usize::try_from(req.read_size.saturating_sub(req.read_consumed))
+            .unwrap_or(usize::MAX);
         let mut writer = BinderReturnWriter::new(
-            UserSlice::new(UserPtr::from_addr(read_start as usize), read_len as usize).writer(),
+            UserSlice::new(UserPtr::from_addr(read_start as usize), read_len).writer(),
             self,
         );
@@
-        req.read_consumed += read_len - writer.len() as u64;
+        req.read_consumed += (read_len - writer.len()) as u64;
```
(`write()` is safe: `write_consumed` is computed from what the reader actually consumed, `thread.rs:1582`.)

### L2. Silent truncation of u64 user values to 32-bit `usize` — certain that it truncates, harmless for libbinder
Spots: `thread.rs:1307-1311` (`data.ptr.buffer`, `data_size`, `data.ptr.offsets`, `offsets_size`,
`buffers_size` `as usize`), `thread.rs:813` (`obj.buffer as usize` → `sender_uaddr`),
`thread.rs:1520, 1592, 1657-1658` (`write_buffer/read_buffer/sizes as usize`), `thread.rs:1533`
(BC_FREE_BUFFER pointer).
32-bit userspace zero-extends every pointer and size, so the upper halves are always 0. Garbage in the
upper half is accepted as if it were the low half (e.g. `data_size = 2^32+16` → 16). The values are
used consistently after truncation (bounds checks, allocation, copies), so there is **no memory-safety
problem**. The C driver on a 32-bit kernel truncated the same way through `size_t` / `(uintptr_t)` parameters [memory].
Symptom: none. Optional hardening (reject instead of truncating):
```diff
@@ fn read_transaction_info(
-        info.data_ptr = UserPtr::from_addr(trd_data_ptr.buffer as usize);
-        info.data_size = td.transaction_data.data_size as usize;
-        info.offsets_ptr = UserPtr::from_addr(trd_data_ptr.offsets as usize);
-        info.offsets_size = td.transaction_data.offsets_size as usize;
-        info.buffers_size = td.buffers_size as usize;
+        let to_usize = |v: u64| usize::try_from(v).map_err(|_| EINVAL);
+        info.data_ptr = UserPtr::from_addr(to_usize(trd_data_ptr.buffer)?);
+        info.data_size = to_usize(td.transaction_data.data_size)?;
+        info.offsets_ptr = UserPtr::from_addr(to_usize(trd_data_ptr.offsets)?);
+        info.offsets_size = to_usize(td.transaction_data.offsets_size)?;
+        info.buffers_size = to_usize(td.buffers_size)?;
@@ BinderObjectRef::Ptr(obj) => {
-                        sender_uaddr: obj.buffer as usize,
+                        sender_uaddr: usize::try_from(obj.buffer).map_err(|_| EINVAL)?,
@@ BC_FREE_BUFFER => {
-                    let buffer = self.process.buffer_get(reader.read::<u64>()? as usize);
+                    let buffer = usize::try_from(reader.read::<u64>()?)
+                        .ok()
+                        .and_then(|p| self.process.buffer_get(p));
```
Caveat: an `Err` from `read_transaction_info` makes the whole `BINDER_WRITE_READ` fail with EINVAL instead of
BR_FAILED_REPLY. That is acceptable for garbage input. (The `sender_uaddr` line sits inside a struct
literal passed to `push`; hoist it into a `let` first.)

### L3. `ptr_align` is 4 on ARM32; scatter-gather buffers are packed tighter than in C binder — likely harmless, recommend hardening
`rust_binder_main.rs:296-299`
```rust
fn ptr_align(value: usize) -> Option<usize> {
    let size = core::mem::size_of::<usize>() - 1;   // 3 on ARM32, 7 on arm64
```
Comparison of each use with the C driver on a 32-bit kernel ([memory] for the C side):

| use | Rust (ARM32) | C binder (32-bit kernel) | verdict |
|---|---|---|---|
| offsets array start `aligned_data_size = ptr_align(data_size)` (`thread.rs:1057`), reported as `data_address + ptr_align(data_size)` (`transaction.rs:689-690`) | 4-aligned | `ALIGN(data_size, sizeof(void *))` = 4 | **identical**; the kernel hands the pointer to userspace, and placement and the reported pointer agree |
| allocation size and buffer start (range allocator gets multiples of 4) | 4-aligned | `ALIGN(…, sizeof(void *))` each part = 4 | identical; buffers start 4-aligned in both |
| start of SG area `offsets_end` | 4-aligned (offsets_size is a multiple of 8) | `ALIGN(off_end_offset, sizeof(void *))` = 4 | identical |
| per-buffer advance in `UnusedBufferSpace::claim_next` (`thread.rs:216`) | `ALIGN(len, 4)` | `sg_buf_offset += ALIGN(bp->length, sizeof(u64))` | **differs**: Rust uses less space (it can never overflow `buffers_size` where C would not), but the 2nd and later SG buffers can sit 4 mod 8 *relative* to the first |
| secctx `ptr_align(ctx.len())` (`thread.rs:1061`) | 4 | `ALIGN(secctx_sz, sizeof(u64))` | harmless: it is a C string reached through the explicit `secctx` pointer |
| min allocation `max(len, size_of::<u64>())` (`thread.rs:1073-1080`) | 8 | `sizeof(void *)` = 4 | harmless |
| `offsets_size % 8`, `buffers_size % 8` checks (`thread.rs:1065-1069`) | 8 | `IS_ALIGNED(offsets_size, sizeof(binder_size_t))`, `IS_ALIGNED(extra_buffers_size, sizeof(u64))` | identical |
| object offset `% 4`, FDA parent offset and parent buffer `% 4` (`thread.rs:880, 899, 1117`) | 4 | `IS_ALIGNED(…, sizeof(u32))` | identical |
| PTR parent fixup width `size_of::<u64>()` (`thread.rs:836, 976, 1000`) | 8 | `sizeof(binder_uintptr_t)` | correct |

Userspace: libbinder (Parcel) pads data to 4, writes the offsets as `binder_size_t` and reads them
through `tr.data.ptr.offsets`. libhwbinder accounts `buffers_size` with 8-byte per-buffer padding
(this must be so, otherwise the C check `IS_ALIGNED(extra_buffers_size, 8)` would reject it) [memory].
Because buffers already started only 4-aligned under C on 32-bit kernels, 32-bit Android userspace
demonstrably tolerates 4-aligned `u64` fields (ARMv7 `LDRD/LDM` need only 4-byte alignment).
Residual risk: NEON loads with an `:64` alignment hint on a `hidl_vec<uint64_t>` element buffer would
SIGBUS on a 4-mod-8 address. That is speculative, and the same risk existed with C for the first buffer.
Symptom if it ever bites: SIGBUS (alignment fault) in a HAL or hwservicemanager while it reads an
embedded HIDL buffer; no kernel message.
Hardening fix (no-op on 64-bit; on 32-bit it makes the layout identical to the well-tested 64-bit build
and keeps every buffer 8-aligned absolutely, which is stricter than C):
```diff
--- a/drivers/android/binder/rust_binder_main.rs
+++ b/drivers/android/binder/rust_binder_main.rs
@@
-fn ptr_align(value: usize) -> Option<usize> {
-    let size = core::mem::size_of::<usize>() - 1;
+/// Align to the binder ABI word (`binder_uintptr_t`, 8 bytes) on every architecture so that a
+/// 32-bit kernel lays buffers out exactly like a 64-bit one.
+fn ptr_align(value: usize) -> Option<usize> {
+    let size = core::mem::size_of::<u64>() - 1;
     Some(value.checked_add(size)? & !size)
 }
```
Safe because `transaction.rs:690` uses the same function for the offsets pointer it reports, and
userspace never derives the offsets location itself. Confidence that it is harmless either way: likely.

### L4. No compile-time guard on uapi struct sizes — defensive, certain
The layout is correct today (§0), but nothing in the driver asserts it. Cheap guard (e.g. in `defs.rs`):
```diff
+const _: () = {
+    use core::mem::size_of;
+    assert!(size_of::<uapi::binder_write_read>() == 48);
+    assert!(size_of::<uapi::binder_transaction_data>() == 64);
+    assert!(size_of::<uapi::binder_transaction_data_sg>() == 72);
+    assert!(size_of::<uapi::binder_transaction_data_secctx>() == 72);
+    assert!(size_of::<uapi::flat_binder_object>() == 24);
+    assert!(size_of::<uapi::binder_fd_object>() == 24);
+    assert!(size_of::<uapi::binder_buffer_object>() == 40);
+    assert!(size_of::<uapi::binder_fd_array_object>() == 32);
+    assert!(size_of::<uapi::binder_handle_cookie>() == 12);
+    assert!(size_of::<uapi::binder_frozen_state_info>() == 16);
+    assert!(size_of::<uapi::binder_node_debug_info>() == 24);
+};
```

## 3. Areas checked and found correct on ARM32

* **All BC/BR payloads and all ioctls**: table in §0. Union reads (`target.handle` u32 vs `ptr` u64,
  `flat_binder_object.binder/handle`, `binder_fd_object.fd/pad_binder`) read and write the right half
  (little-endian low word at offset 8), and outgoing objects are built from `Default` (zeroed), so the
  upper halves are 0 (`allocation.rs:382-415`, `thread.rs:777-782`). [verified]
* **Flat objects** `BinderObject::read_from` (`allocation.rs:485-506`): reads `min(40, remaining)` and skips
  `type_to_size()`, which uses the bindgen sizes 24/24/40/32. [verified]
* **Offsets array**: read as `u64` (`thread.rs:1113`), stored as `u64` (`thread.rs:1114`), converted with
  `try_into()` → EINVAL on >4 GiB (`thread.rs:1115`), re-read as `u64` on free (`allocation.rs:430-431`),
  stepped by `size_of::<u64>()` (`allocation.rs:263`, `thread.rs:1110, 1149`). [verified]
* **SG/PTR**: `obj.length/parent/parent_offset/num_fds` use `try_from` → EINVAL (`thread.rs:793, 830-831, 875-878`).
  The pointer fix-up value `(alloc.ptr + alloc_offset) as u64` zero-extends, and it is written as `u64`
  (`thread.rs:821, 1000`). The `obj_write.buffer` that goes back to userspace is u64. [verified]
* **FD / FDA**: fds are `u32` everywhere (`thread.rs:766, 932-937`, `allocation.rs:216`); FDA bounds use `checked_*`. [verified]
* **Death and freeze cookies**: `u64` end to end (`process.rs:1278, 1334, 1380, 312`, `node.rs:948`, `freeze.rs:22`). [verified]
* **Node identity**: `ptr/cookie: u64` (`node.rs:194-195, 325`), rbtree keyed by `u64` (`process.rs:1860`);
  `GET_NODE_DEBUG_INFO` iterates on `u64` (`process.rs:1216-1225`). [verified]
* **binder_write_read** consumed fields: `write_consumed` is correct; `read_consumed` only fails for ≥4 GiB (L1). [verified]
* **Integer overflow with `CONFIG_RUST_OVERFLOW_CHECKS=y`** (set in `out/config`): user-controlled sums are
  `checked_add` (`thread.rs:1073-1078, 181, 190, 217, 918, 969, 984`, `allocation.rs:84, 350-369`,
  `page_range.rs:505`). The unchecked sums (`secctx_off`, `offsets_end + buffers_size`, `alloc.ptr + off`,
  `data_address + off`) are bounded by an earlier checked sum or by the ≤4 MiB mapping inside TASK_SIZE
  (0xBF000000 with VMSPLIT_3G). No reachable panic found. [verified]
* **User addresses ≥ 2^31**: addresses are only ever `usize`/`u64`; the only `as i32`/`as isize` casts are on
  pids and `debug_id` (`process.rs:1646`, `transaction.rs:194`). [verified]
* **mmap / page range**: `vma.end() - vma.start()` capped at 4 MiB (`process.rs:1174`, `page_range.rs:299`),
  `vma.start()==0` rejected, `VM_MAYWRITE` cleared, `DONTCOPY|MIXEDMAP` set (`process.rs:1785-1791`), the same
  as C [memory]. Page indices use `>> PAGE_SHIFT` on `usize`. [verified]
* **HIGHMEM** (`CONFIG_HIGHMEM=y`): pages are allocated `__GFP_HIGHMEM` (`page_range.rs:402`), and every kernel
  access goes through `kmap_local_page` and byte copies (`rust/kernel/page.rs:226-338`). That path never runs on
  arm64, so it is untested there, but the code is correct; C binder does the same. `vm_insert_page` and
  `zap_vma_range` accept highmem pages. Cortex-A15 has a PIPT D-cache, so no aliasing flushes are needed
  (C binder doesn't flush either). [verified + memory]
* **Per-VMA locking**: `vma_start_read_unlocked()` falls back to `mmap_read_lock` (`mm/mmap_lock.c:388-404`);
  `lock_vma_under_rcu` in the shrinker returns NULL → `LRU_SKIP` at worst. [verified]
* **compat_ioctl**: `bindings::compat_ptr_ioctl` is a cfg-gated `Option` (`rust/bindings/lib.rs:74-79`), so it is
  None without CONFIG_COMPAT, which is correct for a native 32-bit kernel. binderfs control uses
  `binder_ctl_ioctl` for both, and `binderfs_device` has no pointers. [verified]
* **ioctl dispatch**: `arg: c_ulong` → `usize`, `UserSlice` length = `_IOC_SIZE(cmd)` (`process.rs:1762`), and the
  return value goes through `isize` = `c_long`. [verified]
* **uaccess**: `UserSliceReader::read/write` use `_inline_copy_{from,to}_user` helpers
  (`rust/kernel/uaccess.rs:339-360, 603-620`, `rust/helpers/uaccess.c`); ARM defines `INLINE_COPY_USER`. [verified]
* **Atomics**: only `Atomic<u32/usize/bool>` (`rg Atomic<` in the driver); there are no 64-bit atomics. bool uses
  READ_ONCE/WRITE_ONCE, and ARMv7 has ldrex/strex for the rest. [verified]
* **64-bit division**: `Delta::as_millis` uses `ktime_to_ms` when `!CONFIG_64BIT` (`rust/kernel/time.rs:550-560`);
  `msecs_to_jiffies` takes `c_uint`. No `__aeabi_ldivmod` issue (and the module links). [verified]
* **Handle bitmap** (`kernel::id_pool` / `bitmap`): 32-bit-aware (`bitmap.rs:27-28`, `MAX_INLINE_LEN = usize::BITS` = 32).
  The heap bitmap path is used from the 33rd handle onwards, i.e. much earlier than on arm64 (65th), but it looks correct. [verified]
* **Tracepoint and C layout glue**: `rb_*_layout` use `size_t` on both sides; `rust_binder_node_ptr` reads `binder_uintptr_t`
  from `Node.ptr: u64` (`rust_binder.h`, `node.rs:183-195`); tracepoint arguments are `size_t`/`unsigned long` = `usize`. [verified]
* **No `#[cfg(CONFIG_64BIT)]` or `target_pointer_width` anywhere in `drivers/android/binder/`.** [verified]

## 4. Not checked / limits
* I did not inspect the generated machine code (`rust_binder_main.o`) for struct sizes. The sizes are
  inferred from the bindgen ioctl constants plus EABI layout rules, which is why L4 recommends static asserts.
* The libhwbinder/libbinder behaviour cited (`BUFFER_ALIGNMENT_BYTES 8`, offsets read through
  `tr.data.ptr.offsets`) and the C driver lines are from memory, not re-read.
