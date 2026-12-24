#!/bin/bash
# Build and install xf86-video-opentegra on the tablet (run as user surface; needs sudo + network).
# Commit 9be4b4a; the bundled FreeBSD stdatomic.h does not compile with GCC 15 -> use the compiler's.
set -euo pipefail
sudo apt-get -y install --no-install-recommends git build-essential autoconf automake libtool pkg-config \
    xserver-xorg-dev libdrm-dev xutils-dev libudev-dev liblz4-dev libturbojpeg0-dev libpng-dev libpixman-1-dev \
    flex bison x11proto-dev libxv-dev
mkdir -p ~/src && cd ~/src
[ -d xf86-video-opentegra ] || git clone https://github.com/grate-driver/xf86-video-opentegra
cd xf86-video-opentegra
printf '#include_next <stdatomic.h>\n' > src/tegradrm/uapi_v3/stdatomic.h
./autogen.sh --prefix=/usr
make -j4 CFLAGS="-O2 -g -std=gnu17 -Wno-error=implicit-function-declaration -Wno-error=incompatible-pointer-types -Wno-error=int-conversion"
sudo make install
echo "now install xorg-opentegra.conf as /etc/X11/xorg.conf.d/20-surface2.conf and restart lightdm"
