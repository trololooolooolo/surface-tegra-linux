# Native Android 13 (Waydroid LOS 20 armv7) next to Ubuntu - boot scaffolding

Everything lives on the Ubuntu ext4 root (`mmcblk0p2`); no repartitioning, the ESP is only written
by `kswitch try` (called from `android-boot`).

```
/android/system.img, vendor.img        Waydroid images (raw ext4), loop-mounted read-only
/android/overlay/vendor/{upper,work}   overlayfs upper for /vendor (../overlay/README.md)
/android/data/                         Android /data (bind mount; 1000:1000 0771)
/android/logs/<boot-id>/               initramfs.log sidecar.log dmesg.log logcat.log status.log getprop.txt
                                       waydroid.prop.used wpa_supplicant.log udhcpc.log sshd.log
/android/sidecar/                      run.sh lib.sh audio.sh udhcpc.script audio/ (PipeWire config)
                                       bin/{a,a-audio,a-shot,a-reboot,busybox}
/android/config                        MAX_MINUTES, PROPS, SYSTEM_IMG, VENDOR_IMG (KEY=VALUE, never sourced)
/android/kernel/                       boot-android.efi + config, kernel.release, dtb (from kernel/out)
/android/modules/<kernel.release>/     modules of the Android kernel (modules.dep layout)
/android/next                          "android" = boot Android once (written by android-boot)
/android/stay, /android/reboot-now     control files for the sidecar watchdog
/android/no-audio                      no sound server in the sidecar, null audio HAL (initramfs)
/android/overlay/btservices/app/       Bluetooth.apk, overlaid onto the flattened btservices APEX (initramfs)
/android/no-ssh                        the sidecar does not start sshd on port 2222 (untested)
/android/no-bt                         no hciattach in the sidecar, no Bluetooth.apk overlay
/android/no-camera                     no sensor modules / v4l2loopback / s2cam in the sidecar
/android/no-blank                      no idle blanking (backlight stays on; the power button then does nothing)
/android/camera-test                   sidecar stores raw test frames of both sensors in the log dir
/android/camera-on                     offer the cameras to Android also on the llvmpipe variant (on PROPS=*.grate they are offered by default)
/android/sidecar/modules/              out-of-tree modules for the Android kernel (v4l2loopback.ko)
/usr/local/sbin/android-boot           Ubuntu side: checks, arms the one-shot boot, reboots
```

## Build and deploy

```
build/android/boot/mk-initramfs.sh            # -> boot/out/initramfs.cpio (no root needed)
INITRAMFS=$PWD/build/android/boot/out/initramfs.cpio build/android/kernel/build-android-kernel.sh
build/android/deploy.sh                       # images, overlay, sidecar, android-boot, kernel+modules
ssh surface@surface2.lan sudo android-boot --check
ssh surface@surface2.lan sudo android-boot    # REBOOTS into Android once
```
`deploy.sh` copies the `.efi` only if `kernel/out/config` has a non-empty `CONFIG_INITRAMFS_SOURCE`.
Without `INITRAMFS` the kernel would mount the root itself and boot Ubuntu.

## Boot flow (kernel 7.4 "android" + built-in initramfs)

1. `/init` (busybox sh) mounts proc/sys/devtmpfs, waits up to 30 s for `mmcblk0p2`, mounts it rw on `/host`.
2. Unless `/host/android/next` contains `android`: move /dev /proc /sys into `/host` and
   `switch_root /host /sbin/init` = Ubuntu (no file is written on this path). Otherwise `next` is
   deleted and synced first, so every later boot is Ubuntu again.
3. Android path, logged to `/android/logs/<id>/initramfs.log` + kmsg + console; any fatal error =
   log, sync, `reboot -f`:
   gr2d/gr3d `power/control=on`; insmod `panel-samsung-ltl106hl02` then `tegra-drm` (from
   `/android/modules/$(uname -r)`, else `/lib/modules/…`, else `/usr/local/lib/surface2-accel/…`), wait
   ≤ 5 s for `*-DSI-*`; find tegra-drm's card node; `/a` = system.img ro; tmpfs `/a/mnt_extra` (0700);
   vendor.img ro on `/a/mnt_extra/vendor-ro`; overlay ro on `/a/vendor`; bind `/android/data` on `/a/data`;
   tmpfs `/a/dev` filled with `cp -a` from devtmpfs minus `kmsg kmsg_debug random urandom socket`
   (Waydroid's first stage mknods/mkdirs those and dies on EEXIST), permissions as ueventd.rc,
   `/dev/tun`; devpts; binderfs on `/dev/binderfs` + `/dev/{binder,hwbinder,vndbinder}` symlinks, 0666;
   proc (`hidepid=2,gid=3009`), sysfs, tmpfs `/tmp /var /run`; optional generated `waydroid.prop`
   bind (other card number, `PROPS=`, or `/android/no-audio`, which turns `ro.hardware.audio.primary` into
   `default`); `firmware_class.path=/mnt_extra/host/usr/lib/firmware`.
4. `/host` is moved to `/a/mnt_extra/host`; `/a/dev` (rbind), `/a/proc`, `/a/sys` (rbind) are bound
   onto its `dev proc sys`, tmpfs on its `run tmp var/log` (only in-RAM mounts over existing dirs:
   nothing is created or written in Ubuntu's /etc /dev /run). The sidecar starts there:
   `chroot … setsid -f /bin/bash /android/sidecar/run.sh <id>`. Then `exec switch_root /a /init`.

Why the sidecar survives: it is a separate session, a child of PID 1; Android's init reaps unknown
children. Its root is the ext4 mount itself, which `switch_root` does not touch (busybox switch_root
deletes only files on the initramfs device and moves `/a` to `/`). The loop devices stay attached
because their filesystems stay mounted (`/` and the overlay's lower layer). After the switch the
kernel resolves firmware paths from PID 1's root (`kernel_init` shares `init_task`'s fs_struct via
`CLONE_FS`, switch_root's chroot changes both; if init later unshares its mount namespace,
`init_task` keeps the original one, which is where `/mnt_extra/host` is mounted), so
`/mnt_extra/host/usr/lib/firmware` is Ubuntu's `/lib/firmware`.

## Sidecar (Ubuntu binaries, chroot, root, `oom_score_adj -1000`)

* watchdog: `reboot` after `MAX_MINUTES` (re-read every 5 s, default 12) unless `/android/stay`
  exists: first `setprop sys.powerctl reboot,sidecar`, after 45 s hard. `/android/reboot-now`: hard at
  once. Hard = sync, sysrq `s`, `u`, busybox `reboot -f`, sysrq `b`.
* logs: `dmesg -w` (once Android created `/dev/kmsg`), `logcat -b all` via `chroot /proc/1/root`
  (restarted), status every 30 s (meminfo, `ps`, filtered getprop, ip), full `getprop.txt` every 2 min,
  `sync` every 10 s.
* network: waits for Android's init as PID 1, sets the firmware path, insmods
  `cfg80211 → mwifiex → mwifiex_sdio` from `/android/modules` **once** (never reloads), `power_save off`,
  wpa_supplicant (config generated in RAM from NetworkManager's `*.nmconnection`, or
  `/android/wpa_supplicant.conf` if present), busybox `udhcpc` (`udhcpc.script`), Ubuntu sshd on port
  2222 (`UsePAM=no`, host keys and `authorized_keys` of Ubuntu), `ip rule add pref 100 lookup main`
  kept in place (netd's rules end in `32000: unreachable`).
* sound (`audio.sh`, started next to the network job, independent of Wi-Fi; skipped by `/android/no-audio`):
  Ubuntu's PipeWire 1.6 as root with its own config (`XDG_CONFIG_HOME=/android/sidecar/audio`, runtime dir
  `/run/sidecar/audio`, no D-Bus/udev/logind): `pipewire` with one static ALSA sink and one source on `hw:0,0`
  (tegra-wm8962; WirePlumber's ALSA monitor cannot work without the udev database), `wireplumber -p s2-android`
  (linking policy only, stateless), `pipewire-pulse` listening on `/proc/1/root/run/user/1000/pulse/native` = Android's
  `/run/user/1000/pulse/native`, where Waydroid's HAL (`ro.hardware.audio.primary=waydroid`, see
  `../overlay/README.md`) connects. Each daemon has a restart loop (pipewire-pulse does not exit when pipewire dies, so
  the pipewire loop kills both clients). Mixer: `alsactl restore` of Ubuntu's `/var/lib/alsa/asound.state`, then
  digital playback 0 dB, speaker 127 (+6 dB, Ubuntu's value), `Input Mode` Digital (the internal mics are DMICs;
  Ubuntu's Analog setting records digital zero), digital capture +12 dB; keys `AUDIO_DIGITAL`, `AUDIO_SPEAKER`,
  `AUDIO_HEADPHONE` (115), `AUDIO_CAPTURE`, `AUDIO_INPUT_MODE` in `/android/config`. A keeper polls the codec's
  `Headphone Jack` control every 2 s and switches speaker/headphones in the codec (Android itself always sees
  "speaker"; its own volume, keys included, scales the stream before the HAL; sink volume stays 1.0) and keeps the
  socket directory owned by the HAL's uid:gid. Socket ready ~8 s after kernel start; audioserver opens the stream lazily.
  The sink is suspended after 30 s of silence (resuming costs Android's first write ~0.5 s). Logs:
  `audio-{pipewire,wireplumber,pulse}.log` + `sidecar.log`. Playback (`top`, per core): pipewire ~3 %, pipewire-pulse ~4 %, HAL ~3 %, audioserver ~2 %.

```
ssh -p 2222 surface@surface2.lan            # PATH includes /android/sidecar/bin
a getprop sys.boot_completed                # root shell inside Android (sudo is implied)
a 'logcat -d -b crash'; a dumpsys SurfaceFlinger | head
a-shot /tmp/x.png                           # screencap -p
a-reboot                                    # clean reboot -> Ubuntu
a-audio                                     # sound: daemons, sink, streams, ALSA state, mixer
a-audio pw wpctl status                     # any PipeWire/Pulse client with the sidecar's environment
a-audio restart | stop | start | route
touch /android/stay                         # keep Android up (rm it again!)
```

* bluetooth (`android_bt`, after Android's init is PID 1; skipped by `/android/no-bt`): waits for `mlan0`, checks
  that mwifiex runs the Windows RT `14.62.17.p215` firmware (the only one with UART Bluetooth), raises PK4/PK2
  (`gpioset -z -c gpiochip0 84=1 82=1`, as Ubuntu's `surface2-bt.service`), 2 s, then
  `hciattach -n -s 3000000 /dev/ttyTHS1 any 3000000 flow` (up to 5 attempts, `hciattach.log`) and gives the rfkill
  `state` file of `hci0` to uid/gid 1002 (bluetooth). No bluetoothd: hci0 stays DOWN and Android's vendor HAL
  (`android.hardware.bluetooth@1.1-service.btlinux`) takes it over the HCI user channel when Bluetooth is switched
  on. The initramfs overlays `/android/overlay/btservices` (Bluetooth.apk, missing in Waydroid's APEX) onto
  `/system/apex/com.android.btservices`. The kernel lets CAP_BLOCK_SUSPEND stand in for CAP_WAKE_ALARM
  (`kernel/patches/alarm_cap_block_suspend.py`): Waydroid's zygote does not grant the latter to Bluetooth.
  `tune_android` grants `BLUETOOTH_CONNECT/SCAN/ADVERTISE` to `com.android.bluetooth` after boot (the app arrives
  after first boot, so the default grants never ran; without them enabling times out in BLE_TURNING_ON).
  Details: `../research/bluetooth.md`.
* kernel memory watch (`slab_watch`): once a minute `SUnreclaim` and the `kmalloc-128` object counts into
  `slab.log` in the boot's log dir (a VI capture leak OOM-killed boot 49, see `../research/camera.md` §9).
* cameras (`android_camera`, from the start; skipped by `/android/no-camera`): insmods `ov5693` and `ar0330` (Android
  has no module loader; the VI/CSI driver is built in) → raw Bayer on `/dev/video1` (rear) and `/dev/video2` (front).
  `/android/camera-test`: a few raw frames of each into the log dir (`cam-*.raw`, `camera.log`). On the GPU
  variant (`PROPS=*.grate`, default since 2026-12-29: grate patch 0015 + patched minigbm show the YV12 preview),
  on llvmpipe only with `/android/camera-on` (a preview there is untested since the minigbm fix): insmods `modules/v4l2loopback.ko` (video10/11, MJPEG) and
  runs one `bin/s2cam` per sensor (`s2cam-{rear,front}.log`; source `../camera/s2cam.c`): Bayer → JPEG, sensor
  streaming only while a client has the loopback node open; the VI buffers are taken at boot (later CMA allocations
  fail). Then `ctl.restart vendor.camera-provider-2-7-ext`, so Android's external camera HAL sees both nodes.
  Details: `../research/camera.md`.

## Iterating

* Change the overlay/sidecar on the VM, `SKIP_IMAGES=1 build/android/deploy.sh`, `android-boot`.
  Changes to `initramfs/init` need `mk-initramfs.sh` + kernel rebuild + deploy.
* `boot/test/dryrun-on-tablet.sh` runs `/init` with `S2_DRYRUN=1` on the live Ubuntu inside a private
  mount namespace (no modules, no sysfs writes, no switch_root; the sidecar in TEST MODE) and prints
  the logs plus a leak check.
* Plan B graphics: `PROPS=waydroid.prop.angle` in `/android/config`.
* A failed boot leaves `/android/logs/<id>/`; the next power cycle is Ubuntu.
* Ubuntu itself on the Android kernel (path 2 with this kernel as `btry.efi`) has no modules
  unless `/lib/modules/7.4.0-rc5-surface2-android` and `/usr/local/lib/surface2-accel/<rel>` exist
  (not installed by deploy.sh): display and Wi-Fi would be missing there.
