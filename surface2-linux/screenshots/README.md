# Screenshots (Surface 2, 2026-12-31)

All taken on the one tablet this work was done on, at the panel's native 1920x1080.

## Ubuntu 26.04 + XFCE, kernel 7.4-rc5

| | |
|---|---|
| ![desktop](ubuntu-desktop.png) Desktop | ![terminal](ubuntu-terminal.png) Kernel, distribution, GLES renderer (`Tegra`, grate Mesa 22.2.4) |
| ![browser](ubuntu-browser.png) `surface2-browser` (WebKitGTK 4.1 on the GPU driver) | ![vlc](ubuntu-vlc-1080p.jpg) VLC, 1080p30 H.264, software decode + Xv overlay |

| ![htop](ubuntu-htop.png) `htop`, idle desktop | ![hwinfo](ubuntu-hwinfo.png) `build/screenshots/hwinfo.sh` |

The VLC picture is put together from two captures taken at the same moment: the X screenshot and the
contents of the display controller's overlay plane. The Xv overlay is a separate hardware plane that an X
screenshot cannot read (it shows a black rectangle there), so `build/screenshots/planedump.c` dumps the
plane and `compose.py` pastes it at the position and size the controller uses. The terminal shows VLC's own
counters read through its `rc` interface by `vlcstats.py`: stream resolution and nominal frame rate, and the
frames actually displayed in the last interval (29.1 fps, 0 lost in this capture).

## Android 13 (LineageOS 20, GPU variant) booted next to Ubuntu

| | |
|---|---|
| ![home](android-home.png) Home screen | ![drawer](android-app-drawer.png) App drawer |
| ![settings](android-settings.png) Settings | ![bluetooth](android-bluetooth.png) Bluetooth settings |
| ![browser](android-browser.png) Browser (Jelly) | ![vlc](android-vlc-1080p.jpg) VLC, 1080p30 H.264 with its "Video information" overlay |

| ![htop](android-htop.png) `htop` with the browser loading a page | ![hwinfo](android-hwinfo.png) `build/screenshots/hwinfo-android.sh` |

The last two are not screenshots of the tablet's screen: this Android image has no terminal app, so both
programs ran over ssh in the sidecar (an Ubuntu chroot next to Android that sees all of Android's
processes) and their terminal output was rendered to a picture with `build/screenshots/termshot.py`. In
`htop` the numeric users are Android UIDs; `surface` is how the Ubuntu user database names UID 1000
(Android's `system`).

VLC's overlay on Android shows the stream's resolution and nominal frame rate, not a measured one; the
measured figures are in `INSTALL.md` section 5. Netflix cannot be shown: its window is `FLAG_SECURE` and
comes out black in screenshots. The camera is left out on purpose (it would show a private room).

The film is *Big Buck Bunny*, (c) Blender Foundation, CC BY 3.0, https://peach.blender.org. Web page:
Wikipedia, CC BY-SA. App icons and names belong to their owners.
