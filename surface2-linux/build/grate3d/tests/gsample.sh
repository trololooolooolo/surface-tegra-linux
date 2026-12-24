#!/bin/sh
# gsample.sh PID [samples] [thread]: sampling profiler for one thread of a running process.
# gdb attaches once (symbols load once), the process is interrupted every ~120 ms with SIGINT
# (stopped by gdb, never delivered), a backtrace is taken, and it continues.  Needs root.
# Output: /tmp/gsample.<PID>.log; summarise with gsample-sum.py.
P=$1; N=${2:-60}; T=${3:-1}
cat > /tmp/gsample.$P.py <<PY
import gdb
gdb.execute("set pagination off"); gdb.execute("handle SIGINT stop print nopass")
for i in range($N):
    try:
        gdb.execute("continue")
        gdb.execute("thread $T", to_string=True)
        print("==SAMPLE"); gdb.execute("bt 18")
    except gdb.error as e:
        print("ERR", e); break
gdb.execute("detach")
PY
( sleep 4; i=0; while [ $i -lt $((N + 5)) ] && kill -0 $P 2>/dev/null; do kill -INT $P; sleep 0.12; i=$((i+1)); done ) &
DEBUGINFOD_URLS=${DEBUGINFOD_URLS-https://debuginfod.ubuntu.com} gdb -q -batch -iex "set debuginfod enabled ${DEBUGINFOD:-off}" -p $P -x /tmp/gsample.$P.py > /tmp/gsample.$P.log 2>&1
wait
grep -c "==SAMPLE" /tmp/gsample.$P.log
