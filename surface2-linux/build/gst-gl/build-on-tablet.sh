#!/bin/bash
# Build the patched GStreamer GL library on the tablet and install it next to the grate driver
# (/opt/grate/lib/..., which only programs started with the grate environment load).
# Run on the tablet from a directory holding patch-gstgl.py.  The version must match the installed
# libgstgl-1.0.so.0 (dpkg -l libgstreamer-gl1.0-0); after a GStreamer upgrade rebuild with the new one.
set -e
V=${V:-1.28.2}
sudo apt-get install -y libgstreamer1.0-dev libegl-dev libgles-dev libgl-dev libwayland-dev wayland-protocols \
    libgbm-dev libgudev-1.0-dev libglib2.0-dev libxcb1-dev meson ninja-build
[ -f gst-plugins-base-$V.tar.xz ] || curl -sLO https://gstreamer.freedesktop.org/src/gst-plugins-base/gst-plugins-base-$V.tar.xz
rm -rf gst-plugins-base-$V; tar xf gst-plugins-base-$V.tar.xz
python3 patch-gstgl.py gst-plugins-base-$V/gst-libs/gst/gl/gstglmemory.c
cd gst-plugins-base-$V
# nofallback: the bundled gl-headers clash with the system GLES headers on 32-bit ARM;
# x11 and drm must be on or the X11 window code and the dmabuf functions are left out
meson setup build --wrap-mode=nofallback --buildtype=release -Dauto_features=disabled -Dgl=enabled -Dx11=enabled -Ddrm=enabled \
    -Dgl_api=opengl,gles2 -Dgl_platform=egl,glx -Dgl_winsys=x11,wayland,gbm \
    -Dexamples=disabled -Dtests=disabled -Dtools=disabled -Dintrospection=disabled -Ddoc=disabled -Dnls=disabled
L=$(ninja -C build -t targets all | sed -n 's|^\(gst-libs/gst/gl/libgstgl-1.0.so.0.[0-9.]*\):.*|\1|p' | head -1)
ninja -C build "$L"
SYS=/usr/lib/arm-linux-gnueabihf/libgstgl-1.0.so.0
[ -z "$(LC_ALL=C comm -23 <(nm -D --defined-only $SYS | awk '{print $3}' | LC_ALL=C sort) <(nm -D --defined-only build/$L | awk '{print $3}' | LC_ALL=C sort))" ] 2>/dev/null \
    || echo "WARNING: check that no exported symbol of $SYS is missing"
strip --strip-unneeded -o /tmp/libgstgl-1.0.so.0 "build/$L"
sudo install -m644 /tmp/libgstgl-1.0.so.0 /opt/grate/lib/arm-linux-gnueabihf/libgstgl-1.0.so.0
echo GSTGL-OK
