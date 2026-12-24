#!/usr/bin/python3
# sum-samples.py [file]: summarise gdb "thread apply all bt" samples: busy/idle count per thread and the commonest busy stacks
import re, sys, collections
txt = open(sys.argv[1] if len(sys.argv) > 1 else "/tmp/samples.log", errors="replace").read()
threads = re.split(r"\nThread \d+ \(Thread 0x[0-9a-f]+ \(LWP \d+\) \"([^\"]*)\"\):", txt)
agg = collections.defaultdict(collections.Counter); cnt = collections.Counter()
for i in range(1, len(threads) - 1, 2):
    name, body = threads[i], threads[i + 1]
    frames = re.findall(r"^#\d+ +(?:0x[0-9a-f]+ in )?(\S+)", body, re.M)
    if not frames: continue
    idle = any("cond_wait" in f or "cond_timedwait" in f or "poll" in f or "futex_wait" in f or "futex_abstimed" in f or "sigtimedwait" in f or "read" == f or "accept" in f for f in frames[:6])
    cnt[name, "idle" if idle else "busy"] += 1
    if not idle:
        named = [f for f in frames if f != "??"][:int(sys.argv[2]) if len(sys.argv) > 2 else 4]
        agg[name][" < ".join(named)[:170]] += 1
for (n, st), c in sorted(cnt.items()):
    if st == "busy": print(n, "busy", c, "idle", cnt[n, "idle"])
for n in agg:
    print("==", n)
    for k, c in agg[n].most_common(10): print("  %2d %s" % (c, k))
