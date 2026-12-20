#!/bin/bash
# usage: run.sh <local script> ; runs it on the tablet directly (same LAN), password from ACCESS.md via askpass
A=$(mktemp); printf '#!/bin/sh\necho raspberry\n' > $A; chmod +x $A
O="-o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -o ConnectTimeout=10 -o PubkeyAuthentication=no"
T=${TABLET:-tablet.lan}; n=$(basename "$1")
export SSH_ASKPASS=$A SSH_ASKPASS_REQUIRE=force DISPLAY=none
setsid -w scp $O "$1" pi@$T:/tmp/$n </dev/null >/dev/null && setsid -w ssh $O pi@$T "bash /tmp/$n" </dev/null
r=$?; rm -f $A; exit $r
