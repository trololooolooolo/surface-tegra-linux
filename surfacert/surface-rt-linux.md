# Linux on the Microsoft Surface RT: notes from two videos (for a console agent)

> **Sources**
> 1. *Installing Linux on a Surface RT*, Michael MJD channel, ~23:25, https://youtu.be/4HcYghFEGOE → **Raspberry Pi OS (32-bit)**
> 2. *From E-Waste to Linux: Reviving the Microsoft Surface RT*, DevWithZachary channel, ~23:46, https://youtu.be/UbpHdumMVPQ → **postmarketOS (edge, XFCE4)**
>
> This is an organized technical summary made from automatic captions (ASR), not a word-for-word transcript. The `[mm:ss]` markers point to places in the videos. Some commands in the captions were garbled. Those are flagged as **[TO VERIFY]** and must be checked against the linked guides before running them.

---

## 0. Hardware context (common to both videos)

| Parameter | Value |
|---|---|
| SoC | NVIDIA Tegra 3, 4 cores, 1.3 GHz, ARMv7 (**32-bit**) |
| RAM | 2 GB |
| Storage | eMMC 32 GB or 64 GB, microSD slot |
| Ports | USB-A, micro-HDMI, power (proprietary connector), Touch/Type Cover keyboard connector, 3.5 mm jack |
| Booting from USB | hold **volume down** and press **power**; release when the Surface logo appears |
| Supported system | **ARM 32-bit (armhf/armv7)** images only |

**What does not work under Linux (both videos):** 3D/GPU acceleration, hardware video decoding, Bluetooth and the camera (per the Open Surface RT features page, video 1 [11:47]). YouTube and HD video are effectively unusable. Browsers are slow.

**What works:** the touchscreen, Wi‑Fi (after loading firmware/modules), Touch/Type Cover (keyboard and touchpad), the battery, micro-HDMI output (video 2), CLI tools, SSH, htop.

---

## 1. Common stage: unlocking Secure Boot (the "Tegra" method)

Guide: https://windows-rt-devices.gitbook.io/windows/tools/tegra-jailbreak-usb

**Prerequisites**
- The device must be running **Windows RT 8 or 8.1 with no updates released after October 2016**, because a later patch blocks the exploit (video 1 [2:06–2:30]). Do not connect the device to the internet before unlocking (video 2 [6:14]).
- If the system is too new or Windows 10 was installed, restore the factory image. Guide: https://windows-rt-devices.gitbook.io/windows/miscellaneous/bare-metal-recovery
- A USB hub with a keyboard and mouse is handy, because the Touch Cover does not work in the boot menu (video 2 [5:59]).

**Preparing the USB stick (on a PC)**
1. Format the USB stick as **FAT32**.
2. Download the archive from the linked guide and extract its **entire contents to the root** of the USB stick.

**Variant A: boot from USB (video 1 [2:37–3:49])**
1. Plug in the USB stick, hold volume down and press power. The Windows Boot Manager appears.
2. Choose **Install Golden Keys**, then **Accept and install**. The device will restart.
3. Boot from USB again and choose **Install Yahallo**. When the "please reset your device manually" message appears, turn the device off by holding power.
4. Boot Windows, press `Win+R`, type `msinfo32` and check that **Secure Boot State = Off**. If not, repeat the steps.

**Variant B: from within Windows, when booting from USB does not work (video 2 [8:32–11:04])**
1. With Windows RT running, launch the unlock menu script from the USB stick **as administrator**.
2. Choose option **1** (Install Golden Keys), then **B** (boot from USB), then **R** (restart). In the boot menu, confirm installing Golden Keys.
3. Run the script as administrator again. Choose option **3** (Yahallo), then **B**, then restart, and confirm the installation.
4. Turn the device off with the power button and verify in `msinfo32` that Secure Boot is disabled.

> The option numbers come from video 2 and may depend on the package version. **[TO VERIFY]** against the current guide.

---

## 2. Path A: Raspberry Pi OS 32-bit (video 1)

Guide: https://openrt.gitbook.io/open-surfacert/surface-rt/linux/root-filesystem/distros/raspberry-pi-os
Post-install fixes: https://firesphere.dev/articles/on-the-surface-its-buster

### 2.1 Preparing the medium on a PC [4:03–6:52]
1. In **Raspberry Pi Imager** choose: Device → *No filtering*, OS → **Raspberry Pi OS (32-bit)**, Storage → the USB stick. Skip the personalization settings.
2. From the Open Surface RT guide, download:
   - `USB Linux boot .zip`,
   - from the *pre-built binaries* section (the newest `surface-rt/` directory; in the video it was 2022‑02‑13) the **first three files**: the kernel `zImage…`, the DTB file, and the modules/firmware archive (`srt-modules…tar.xz`).
3. On the USB stick's FAT partition (bootfs):
   - rename the kernel file to exactly **`zImage`** (no extension),
   - replace the contents of **`startup.nsh`** with the text from the box in the guide. In the USB version, the root parameter points to `/dev/sda2`,
   - copy all the downloaded files to the root of this partition.

### 2.2 First boot from USB [6:59–8:16]
- Boot from USB (volume down + power). Touch works right away.
- Go through the first-boot wizard: user, password; the network can be skipped. Restart at the end.
- Optionally you can stay on the USB-based system and keep Windows on the eMMC.

### 2.3 Moving the system to the internal eMMC [8:23–10:35]
1. Launch **SD Card Copier** (menu → Accessories). Source: the USB stick, destination: the internal disk (`mmcblk0`). Check **New Partition UUIDs** and confirm the data deletion.
2. In the file manager, mount `bootfs` on the eMMC (`mmcblk0p1`). You will be prompted for a password.
3. In the `startup.nsh` file **on the eMMC**, change the root parameter from `/dev/sda2` to **`/dev/mmcblk0p2`** and save.
4. Turn the device off, unplug the USB stick and boot the system from the eMMC.

### 2.4 After installation [10:43–13:21]
```bash
sudo raspi-config          # Advanced Options → Expand Filesystem, then reboot
```
- **Wi‑Fi will not work until you load the modules and firmware.** Extract the `srt-modules…tar.xz` archive from `/boot/firmware` (it contains a `lib/` directory with `firmware/` and `modules/`) and overlay it onto `/lib` in the root filesystem. In the video, dragging it in the file manager ended with a permissions error, so do it as root, e.g.:
  ```bash
  sudo tar -xJf /boot/firmware/srt-modules*.tar.xz -C /    # [TO VERIFY] the file name and the directory structure inside the archive
  sudo reboot
  ```
- Then set the Wi‑Fi country and connect to a network (`raspi-config` → System Options → Wireless LAN).
- Update the system: `sudo apt update && sudo apt full-upgrade` [16:28].

### 2.5 Optional fixes [16:53–19:31]
- Per firesphere.dev: install the **xf86 video** driver (formerly `xserver-xorg-video-…` **[TO VERIFY]**) and a script that enables **right-click via a long press** of the finger. Graphics then run a bit more briskly, but video still does not work: VLC hangs, the YouTube tab hangs.
- **The battery indicator shows 0%:** right-click the panel → Panel Settings → Panel Applets, remove *Power and Battery* and add **Battery Monitor**.
- GUI packages (Add/Remove Software) work, e.g. games.

### 2.6 Performance (video 1)
- Firefox 120, and after updating 122: runs slowly, CPU loaded at about 95%. YouTube hangs the tab. Simple sites (e.g. theoldnet.com) work fine.

---

## 3. Path B: postmarketOS edge + XFCE4 (video 2)

Guides:
- https://wiki.postmarketos.org/wiki/Microsoft_Surface_RT_(microsoft-surface-rt)
- https://www.mickaelwalter.fr/linux-on-surface-rt-nearly-full-featured-os/

### 3.1 The image [11:11–11:52]
- From the wiki page, download the image for `microsoft-surface-rt`: **stable** or **edge**. The video used **edge + XFCE4**, because of the lack of GPU acceleration.
- Write the image to a USB stick, e.g.:
  ```bash
  xzcat <image>.img.xz | sudo dd of=/dev/sdX bs=4M status=progress conv=fsync   # check /dev/sdX!
  ```

### 3.2 Live boot from USB [12:23–13:40]
- Turn the device off, hold volume down and power, and when the Surface logo appears, release both buttons.
- At startup the text is very small and the resolution is wrong. Startup takes a long time.
- Default password of the demo image: **`147147`** (per the video; **[TO VERIFY]** on the wiki).
- Connect to Wi‑Fi. On the live image, Wi‑Fi works right away.

### 3.3 Installing to eMMC via pmbootstrap [13:40–15:34]
The commands in the captions were garbled. Reconstructed flow:
```bash
pmbootstrap init                 # channel: edge | vendor: microsoft | codename: surface-rt | UI: xfce4
pmbootstrap install --disk=/dev/mmcblk0   # [TO VERIFY] exact syntax and target device per the wiki
```
- Installation takes a long time. 32 GB of eMMC is enough for a minimal environment.
- After installation, boot the system without the USB stick.

### 3.4 State after installation [15:41–21:15]
- **micro-HDMI** output works at the correct resolution (screen mirror).
- RAM usage at idle is about **300 MB**, the CPU is unloaded, the system is stable.
- **The CLI works well**: htop, SSH, programming in the terminal. This is the recommended use.
- The Touch Cover is usable as a keyboard.
- **Video:** no hardware decoding; an HD file (e.g. 2.3 GB) plays at below 1 fps. Not suitable for multimedia.
- **Browser (LibreWolf):** slow to start and to load pages. Simple text pages are usable.
- The touchscreen works, but the interface is slow.
- **Battery:** the unit in the video had about 25 Wh (about 79% of its factory capacity) and lasted a few hours. No CPU frequency scaling.
- Any **ARM 32-bit** distribution should work. postmarketOS was chosen because it has a ready-made wiki page.

---

## 4. Comparison and recommendations for the agent

| | Raspberry Pi OS (video 1) | postmarketOS (video 2) |
|---|---|---|
| Base | Debian, armhf | Alpine, armv7 |
| Installation | Imager image + manual kernel/DTB/`startup.nsh` files, copy to eMMC via SD Card Copier | ready-made image + `pmbootstrap install` |
| Wi‑Fi | requires manually loading `srt-modules` | works right away |
| Package manager | `apt` | `apk` |
| GPU / video | none | none |
| Best use | lightweight desktop, 2D games | CLI terminal, SSH |

**Order of operations:**
1. Check the Windows RT version and update status. Restore the factory image if needed.
2. Perform the Secure Boot unlock (section 1) and verify it is disabled.
3. Choose path A or B. For console work, B is recommended.
4. Before every `dd` or copy to eMMC, confirm the target device (`lsblk`).
5. Verify every command flagged **[TO VERIFY]** against the linked guides.

**Pitfalls:**
- A too-new Windows RT (updates after 10.2016) blocks the unlock exploit.
- The kernel file must be named exactly `zImage`.
- After moving to eMMC you must change root in `startup.nsh` to `/dev/mmcblk0p2`, or the system will not boot.
- Without `srt-modules` there will be no Wi‑Fi in Raspberry Pi OS.
- The Touch Cover does not work in the boot menu; a USB keyboard is needed.
