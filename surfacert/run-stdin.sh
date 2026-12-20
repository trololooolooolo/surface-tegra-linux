#!/bin/bash
# usage: TABLET=ip run-stdin.sh <local script> ; pipes the script to sh on the tablet (for systems without scp)
A=$(mktemp); printf '#!/bin/sh\necho ${TABLET_PW:-raspberry}\n' > $A; chmod +x $A
O="-o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -o ConnectTimeout=10 -o PubkeyAuthentication=no"
SSH_ASKPASS=$A SSH_ASKPASS_REQUIRE=force DISPLAY=none setsid -w ssh $O pi@${TABLET:-tablet.lan} "sh -s" < "$1"
r=$?; rm -f $A; exit $r
