#!/bin/bash
# run-bench.sh <dir under /data/local/tmp/grate> [VAR=value ...]: eglt -B (drawer-like frame) with the libraries in that directory. Run in the sidecar.
v=$1; shift
echo "== $v $*"
sudo /android/sidecar/bin/a "cd /data/local/tmp/grate/$v && $* LD_LIBRARY_PATH=\$PWD LIBGL_DRIVERS_PATH=\$PWD ./eglt -q -B -n 60 -e \$PWD/libEGL_grate.so -g \$PWD/libGLESv2_grate.so 2>&1 | grep -E 'drawer|RESULT|error|rror|grate'" </dev/null
