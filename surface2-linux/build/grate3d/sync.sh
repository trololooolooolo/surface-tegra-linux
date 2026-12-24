#!/bin/sh
# Copy the grate gallium driver sources from the VM tree to the tablet, rebuild and install to /opt/grate.
S="-i $HOME/.ssh/id_surface -o BatchMode=yes -o ConnectTimeout=8 -o ServerAliveInterval=15"
D=src/gallium/drivers/grate
cd /home/user/surface2-linux/downloads/grate/mesa || exit 1
# one file outside the driver: the uniform inlining analysis learns about vec4 constant-buffer loads
X=src/compiler/nir/nir_inline_uniforms.c
tar cf - $D $X | ssh $S surface@surface2.lan 'cd ~/src/grate-mesa-src && tar xf - && ninja -C build 2>&1 | grep -E "error|warning: (implicit|unused var)|FAILED|ninja: build stopped" | head -${ERRS:-30}; ninja -C build >/dev/null 2>&1 && sudo ninja -C build install >/dev/null 2>&1 && echo BUILD-OK'
