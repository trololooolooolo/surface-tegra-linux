#!/bin/sh
# Build s2present.so on the tablet and install it next to the grate libraries.
# Needs: libcairo2-dev libxcb-dri3-dev libx11-xcb-dev libxrender-dev, and /opt/grate (gbm.h, libgbm).
set -e
L=/opt/grate/lib/arm-linux-gnueabihf
cd "$(dirname "$0")"
gcc -O2 -Wall -shared -fPIC -o s2present.so s2present.c $(pkg-config --cflags cairo) -I/opt/grate/include \
    -L$L -Wl,-rpath-link,$L -ldl -lX11 -lX11-xcb -lxcb -lxcb-dri3 -lXrender -lcairo -lgbm
sudo install -m755 s2present.so $L/s2present.so
echo BUILD-OK
