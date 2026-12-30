#!/bin/bash
# sysload.sh <seconds> [action]: CPU of every thread (utime+stime from /proc, 100 Hz ticks) over the
# interval, top 25, plus kernel threads. With an action, it is run in Android during the interval.
# Run in the sidecar as root.
S=${1:-10}; ACT=$2
snap(){ for t in /proc/[0-9]*/task/[0-9]*; do
  [ -r $t/stat ] || continue
  read -r l < $t/stat 2>/dev/null || continue
  p=${t#/proc/}; p=${p%%/*}
  c=${l#*(}; c=${c%)*}; r=${l##*) }; set -- $r
  echo "${t##*/} $p ${12} ${13} $(echo $c | tr ' ' _)"
done; }
snap > /tmp/sl0
if [ -n "$ACT" ]; then T0=$(date +%s.%N); /android/sidecar/bin/a "$ACT" </dev/null >/dev/null 2>&1; T1=$(date +%s.%N); S=$(awk "BEGIN{print $T1-$T0}"); else sleep $S; fi
snap > /tmp/sl1
read -r cpu a b c d e f g h < /proc/stat
export LC_ALL=C
join <(sort /tmp/sl0) <(sort /tmp/sl1) | awk -v s=$S '{u=$7+$8-$3-$4; if (u>0) print u/s, $1, $2, $9}' | sort -rn | head -25 | while read pc tid pid comm; do
  pn=$(tr '\0' ' ' < /proc/$pid/cmdline 2>/dev/null | cut -c1-50); printf "%6.1f%%  %-6s %-16s %s\n" $pc $tid "$comm" "${pn:-[$pid]}"; done
echo "interval ${S}s"
