#!/bin/sh
# s2eval.sh PID 'javascript expression' : evaluate in the front tab of a surface2-browser started
# with SURFACE2_BROWSER_DEBUG=1 and print the result.
printf '%s\n' "$2" > /tmp/s2-eval.js; rm -f /tmp/s2-eval.out
kill -USR1 "$1"
for i in $(seq 100); do [ -s /tmp/s2-eval.out ] && break; sleep 0.2; done
cat /tmp/s2-eval.out 2>/dev/null || echo "(no answer in 20 s)"
