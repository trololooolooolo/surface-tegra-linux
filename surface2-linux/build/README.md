# build/ — Ubuntu armhf with Phosh on the Surface 2 (USB installer → eMMC)

> Historical: stages 01–06 build the old 5.17 + Phosh system. The current system (kernel 7.4, XFCE) and native Android (`android/`) are described in [`../INSTALL.md`](../INSTALL.md).

Implements `../task-fable-build.md`. Everything here runs locally on the VM; **no script touches the physical device or medium** — the result is the `out/media/` directory, whose contents you copy onto a FAT32 flash drive.

## Stages

| Script | What it does | Root |
|---|---|---|
| `01-debootstrap.sh` | base armhf rootfs (`SUITE=resolute` = 26.04; fallback `SUITE=noble`) | yes |
| `02-extract-kernel-payload.sh` | modules `5.17.0-rc4-next-20220217-g21d89a4d51a7` + Marvell firmware from the Open-RT image (without mounting) → `kernel-payload/` | no |
| `03-packages.sh` | Phosh (`phosh-core`), NetworkManager, SSH, tools — via `systemd-nspawn` + qemu-user | yes |
| `04-configure.sh` | modules/firmware into the rootfs, `overlay/`, user, services | yes |
| `05-build-initrd.sh` | the installer initrd (`out/initrd`, 50 MB limit) | yes (reads the rootfs) |
| `06-assemble-media.sh` | `out/media/` = boot chain + initrd + `surface2-rootfs.tar.gz` | yes (reads the rootfs) |

Host dependencies: `debootstrap qemu-user-static binfmt-support systemd-container mtools ntfs-3g`.
Inputs: `../downloads/rpi-winpe-surface2.img.xz`, `../downloads/surface-2-debian-usb-bootfiles.zip`, `../resources/boot-chain/*.zip`, `../resources/surface2-revival/`.

## Two kernels — why

Established from the `IKCONFIG` of both images (`kver.py` unpacks it):

| | `boot.efi` rc4 (RPi bootfiles, 7 356 928 B) | `boot.efi` rc3 (Debian USB, 7 508 480 B) |
|---|---|---|
| version | `5.17.0-rc4-next-20220217-g21d89a4d51a7` | `5.17.0-rc3-next-20220207` |
| initrd loading (`initrd=`) | **no** (`EFI_GENERIC_STUB_INITRD_CMDLINE_LOADER` disabled) | **yes** |
| `mwifiex_sdio` module (=m in both) | **we have it** (from the RPi Open-RT image) | no matching module |

Hence: **the flash drive boots from rc3 + initrd** (installer), while **rc4 goes onto the eMMC** with matching WiFi modules. The system on the eMMC does not need an initrd. The rest of the drivers (DSI display, touch, eMMC/SD, USB, ext4/vfat, USB-Ethernet AX88179/CDC) are built into both kernels.

The kernel lacks, among others, `MEMCG`, `BPF_SYSCALL`, `AUTOFS_FS`, `FUSE_FS`, `FANOTIFY`, `TUN`, `UHID`, `HID_MULTITOUCH` — hence the masked binfmt/fuse units and the absence of gvfs-fuse.

## USB under Linux

Kernel 5.17 does not see the external USB port until a pad switch is performed (XUSB_PADCTL → USB1 EHCI). `installer/usb-handoff.sh` is functions taken verbatim from `surface2-revival/scripts/build_lean_initrd.py` (verified there on rc3 + golden DTB). The UEFI firmware reads the flash drive on its own, so the kernel and initrd always load; the hack is only needed so that `/init` can find the system archive. **Fallback:** `/init` first checks the microSD card (`mmcblk1`), which the kernel sees without hacks — just copy the same contents onto the card as well.

## Installation medium (`out/media/`)

```
efi/ test.efi boot.efi(rc3) initrd cmdline.txt tegra114-…dtb(golden)   ← this is what the firmware boots
esp/                    ← contents of the future EFI partition on the eMMC (rc4 + golden DTB)
alt/                    ← boot-rc3.efi, dtb-openrt2022.dtb, dtb-openrt2024.dtb
install.conf            ← KERNEL= / DTB= / COUNTDOWN=
cmdline-emmc.txt        ← cmdline of the installed system
wifi.txt                ← optional: SSID= / PSK=  (template: wifi.txt.example)
authorized_keys         ← optional: additional SSH keys
surface2-rootfs.tar.gz (+ .sha256)
```

Flash drive: FAT32, MBR table. Boot: Volume-DOWN + Power (possibly through a USB hub). The installer verifies the archive checksum, shows a countdown (abort = hold Power), wipes the eMMC (GPT: 256 MB ESP + the rest ext4), installs, writes `install.log` to the medium and reboots.

## The installed system

- user `surface`, lock-screen password/PIN `1234` (change: `passwd`), passwordless `sudo`; SSH by key only (`~/.ssh/id_surface.pub` loaded for `surface` and `root`).
- UI: Phosh (`phosh.service`), on-screen keyboard from the Phosh OSK package.
- WiFi via NetworkManager (power save off, no MAC randomization). A conscious deviation from "Fix 4" in surface2-revival: there `wpa_supplicant` was started by a custom script, here NM needs the system D-Bus `wpa_supplicant` service, so it is not masked.
- `surface-touch-init.service` (maXTouch power/reset via GPIO) — from surface2-revival; `surface-panel-reset.py`, `surface-hdmi-phy.py`, `fast-reboot` installed, inactive.
- `surface2-diag` — a hardware report for the first boot.

## Not verified on hardware

None of this has been run on the tablet yet. Main risks: (1) the golden DTB was verified by its author with rc3, not rc4 — hence `alt/` and `install.conf`; (2) GPU: Mesa in Ubuntu does not have a Tegra 4 GR3D driver (grate is a separate fork), so Phosh will run on software rendering (llvmpipe) — it may be slow; (3) systemd 259 from 26.04 on the 5.17 kernel without MEMCG/BPF.

## Monolithic variant (05b)

Linux 5.17 does not see the external USB port (the surface2-revival handoff does not work — `PORTSC1=0x1000`), so only the UEFI reads the flash drive. `05b-build-mono-initrd.sh` (after `05` and `06`, via `sudo`) builds `out/mono/initrd`: tools + `/init` + `/payload/` with a slimmed-down `surface2-rootfs.tar.xz`, `esp/`, `alt/`, `install.conf`, `cmdline-emmc.txt` (optionally `build/wifi.txt`). The file replaces `initrd` on the flash drive; `cmdline.txt` is unchanged. Limit: the ARM EFI-stub loads the initrd below kernel+512 MB, the script rejects an image ≥ 420 MiB. It unpacks the real `xz` (`installer/xz/`), because busybox does not support the ARM filter or the 192 MiB dictionary. `REPACK=1` forces repacking the rootfs.
