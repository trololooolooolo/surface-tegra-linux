#!/bin/bash
# ab-gather.sh: s2bench rounds with host1x.gather_cache on/off, interleaved. Run in the sidecar as root.
P=/sys/module/host1x/parameters/gather_cache
for v in Y N Y N; do echo $v > $P; echo "### gather_cache=$(cat $P)"; bash /tmp/s2bench.sh g$v-$RANDOM 1; done
echo Y > $P
