#!/bin/bash
# benchload.sh [label]: thread CPU (from /proc, 100 Hz ticks) during one a-bench run of Settings: top 14
# threads in % of one core over the run. Snapshots are taken outside the measured interval.
# Run in the sidecar as root.
A=/android/sidecar/bin/a; export LC_ALL=C
snap(){ for t in /proc/[0-9]*/task/[0-9]*; do
  read -r l < $t/stat 2>/dev/null || continue
  p=${t#/proc/}; p=${p%%/*}; c=${l#*(}; c=${c%)*}; r=${l##*) }; set -- $r
  echo "${t##*/} $p ${12} ${13} $(echo $c | tr ' ' _)"; done; }
$A "am force-stop com.android.settings" </dev/null; sleep 1
read -r _ u0 n0 s0 i0 w0 q0 sq0 _ < /proc/stat
snap > /tmp/bl0; T0=$(date +%s.%N)
/android/sidecar/bin/a-bench </dev/null 2>&1 | grep fps
T1=$(date +%s.%N); snap > /tmp/bl1
read -r _ u1 n1 s1 i1 w1 q1 sq1 _ < /proc/stat
S=$(awk "BEGIN{print $T1-$T0}")
awk -v s=$S -v b=$((u1+n1+s1+q1+sq1-u0-n0-s0-q0-sq0)) -v i=$((i1+w1-i0-w0)) 'BEGIN{printf "interval %.1fs, all CPUs busy %.0f%% of %d cores, idle %.0f%%\n", s, 100*b/(b+i)*2, 2, 100*i/(b+i)}'
join <(sort /tmp/bl0) <(sort /tmp/bl1) | awk -v s=$S '{u=$7+$8-$3-$4; if (u>0) print u/s, $1, $2, $9}' | sort -rn | head -14 | while read pc tid pid comm; do
  pn=$(tr '\0' ' ' < /proc/$pid/cmdline 2>/dev/null | cut -c1-40); printf "%6.1f%%  %-6s %-16s %s\n" $pc $tid "$comm" "${pn:-[$pid]}"; done
