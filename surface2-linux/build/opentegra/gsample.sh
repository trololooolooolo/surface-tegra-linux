#!/bin/sh
# gsample.sh PID [samples] [thread]: sampling profiler for one thread of a running process.
# gdb attaches once (symbols load once), the process is interrupted every ~120 ms with SIGINT
# (stopped by gdb, never delivered), a backtrace is taken, and it continues.  Needs root.
# Output: /tmp/gsample.<PID>.log (+ .maps); summarise with gsample-sum.py, or for frames inside
# WebKit (no symbols on the tablet) with gsample-wk.py on the VM.
P=$1; N=${2:-60}; T=${3:-1}    # DEPTH=n sets the backtrace depth (default 18)
cat > /tmp/gsample.$P.py <<PY
import gdb
gdb.execute("set pagination off"); gdb.execute("handle SIGINT stop print nopass")
for i in range($N):
    try:
        gdb.execute("continue")
        gdb.execute("thread $T", to_string=True)
        print("==SAMPLE"); gdb.execute("bt ${DEPTH:-18}")
    except gdb.error as e:
        print("ERR", e); break
# stop the sender, then swallow any SIGINT still pending before letting the process go
import os, time
os.unlink("/tmp/gsample.$P.run"); time.sleep(0.5)
def pending():
    for l in open("/proc/$P/status"):
        if l.startswith(("SigPnd:", "ShdPnd:")) and int(l.split()[1], 16) & 2: return True
    return False
for i in range(5):
    if not pending(): break
    gdb.execute("continue")
gdb.execute("detach")
PY
# SIGINT goes out only while gdb is attached and wants samples: one delivered after the detach
# kills the process (it did kill a browser page process on 2026-12-24).
: > /tmp/gsample.$P.run
( sleep 4; while [ -e /tmp/gsample.$P.run ] && grep -qs '^TracerPid:[[:space:]]*[1-9]' /proc/$P/status; do kill -INT $P; sleep 0.12; done; rm -f /tmp/gsample.$P.run ) &
grep -E ' r-xp | r--p 00000000 ' /proc/$P/maps > /tmp/gsample.$P.maps 2>/dev/null
DEBUGINFOD_URLS=${DEBUGINFOD_URLS-https://debuginfod.ubuntu.com} gdb -q -batch -iex "set debuginfod enabled ${DEBUGINFOD:-off}" -p $P -x /tmp/gsample.$P.py > /tmp/gsample.$P.log 2>&1
wait
grep -c "==SAMPLE" /tmp/gsample.$P.log
