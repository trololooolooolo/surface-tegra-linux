#!/bin/bash
# kmtrace.sh SECONDS: top call sites of 65..128-byte kmalloc / 128-byte kmem_cache_alloc (sidecar, root, debugfs mounted)
T=${1:-2}; TR=/sys/kernel/tracing; [ -d $TR/events ] || TR=/sys/kernel/debug/tracing
echo 0 > $TR/tracing_on; echo > $TR/trace; echo 8192 > $TR/buffer_size_kb
echo 'bytes_alloc == 128' > $TR/events/kmem/kmalloc/filter
echo 'bytes_alloc == 128' > $TR/events/kmem/kmem_cache_alloc/filter
echo 1 > $TR/events/kmem/kmalloc/enable; echo 1 > $TR/events/kmem/kmem_cache_alloc/enable
echo 1 > $TR/tracing_on; sleep $T; echo 0 > $TR/tracing_on
echo 0 > $TR/events/kmem/kmalloc/enable; echo 0 > $TR/events/kmem/kmem_cache_alloc/enable
echo 0 > $TR/events/kmem/kmalloc/filter; echo 0 > $TR/events/kmem/kmem_cache_alloc/filter
grep -o 'call_site=[^ ]*' $TR/trace | sed 's/+0x[0-9a-f]*\/0x[0-9a-f]*//' | sort | uniq -c | sort -rn | head -15
echo "lost: $(grep -c LOST $TR/trace)"; echo > $TR/trace; echo 1408 > $TR/buffer_size_kb
