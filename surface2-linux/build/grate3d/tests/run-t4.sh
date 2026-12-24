#!/bin/sh
# Copy t4.c to the tablet, build it and run it on the grate driver. Arguments are passed to t4 (case number).
S="-i $HOME/.ssh/id_surface -o BatchMode=yes -o ConnectTimeout=8 -o ServerAliveInterval=15"
scp -q $S /home/user/surface2-linux/build/grate3d/tests/t4.c surface@surface2.lan:/tmp/ || exit 1
ssh $S surface@surface2.lan "cd /tmp && L=/opt/grate/lib/arm-linux-gnueabihf && gcc -O2 -o t4 t4.c -I/opt/grate/include -L\$L -Wl,-rpath-link,\$L -lEGL -lGLESv2 -lglapi -lX11 -lm 2>&1 | head; export DISPLAY=:0; . /opt/grate/env; sudo dmesg -C; $ENVV timeout 300 ./t4 $* 2>/tmp/t4.err; grep -E 'magenta|not supported' /tmp/t4.err | sort | uniq -c; echo \"timeouts=\$(sudo dmesg | grep -c cdma_timeout)\""
