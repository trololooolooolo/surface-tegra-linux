# Surface 2 — boot method (Tegra 4 / T114)

Confirming sources: the official U-Boot documentation (`docs.u-boot.org/en/latest/board/microsoft/surface-2.html`) and fusee-tools (`codeberg.org/libre-tegra/fusee-tools`). See [resources/REFERENCES.md](resources/REFERENCES.md).

## Two possible paths

### A) Coldboot into RAM (default, non-invasive) — RECOMMENDED to start
U-Boot loaded into RAM via RCM/Fusée on every boot. **It does not touch the eMMC, Windows RT stays untouched.** An exact analog of what works on the Surface RT. This is the path of this package.

### B) UEFI + "Yahallo" (persistent)
Boot via the Surface 2 UEFI firmware with Secure Boot disabled (the "Yahallo" method), then an EFI-stub kernel, chained through the Windows boot files → the open-rt loader → the kernel. Persistent, but invasive and harder. To be considered later. (The Surface 2 ships with Secure Boot = ON and will not run an unsigned loader until it is disabled.)

---

## Path A — step by step

### 1. Entering RCM/APX mode
From a **full power-off**: hold **Power + Volume-UP**. The host PC should detect an **APX** device with PID **`0955:7335`**.

> Note: on the Surface 2 it is **Volume-UP** (on the Surface RT it was Volume-DOWN). Volume-DOWN on the Surface 2 is used to enter the U-Boot bootmenu AFTER loading.

### 2. Safety check (MANDATORY)
```
lsusb -d 0955:7335   # MUST show the APX device (Tegra114 = Surface 2)
lsusb -d 0955:7130   # MUST be EMPTY (that is a Surface RT / tegra30 — wrong payload!)
```
If you see `7130`, or you do not see `7335` → **do NOT continue**. `boot-surface2.sh` performs this check automatically and refuses to start.

### 3. Launch (from the fusee-tools directory)
With a single command:
```
./run_bootloader.sh -s T114 -t ./bct/surface-2.bct
```
This performs two stages (the contents of `run_bootloader.sh`):
```
./fusee-launcher-new/fusee-launcher.py ./payloads/out/T114/patch_irom.bin
sleep 1
./utils/nvflash_v3.08.1700_miniloader_patched \
    --setbct --bct ./bct/surface-2.bct \
    --configfile ./utils/flash.cfg \
    --bl u-boot-dtb-tegra.bin --go
```
- `-s T114` → selects nvflash v3.08.1700 and the payload from `payloads/out/T114/`.
- `-t ./bct/surface-2.bct` → the Surface 2 BCT (present in the repo, 8192 B).
- `-b` (optional) → path to the bootloader; defaults to `u-boot-dtb-tegra.bin` in the current directory.

The final nvflash message along the lines of "bootloader failed / download failed" is **normal** (U-Boot took over), just as on the RT.

### 4. U-Boot → Linux
U-Boot looks for `extlinux.conf`:
1. first on **microSD**,
2. then on **eMMC**.

Holding **Volume-DOWN** during loading → the U-Boot **bootmenu**: mounting microSD/eMMC as mass storage (USB), fastboot, poweroff, U-Boot console.

Example `extlinux/extlinux.conf` (on the microSD boot partition):
```
default surface2
label surface2
    kernel /zImage
    fdt /tegra114-microsoft-surface-2.dtb
    append root=/dev/mmcblk1p2 rw rootwait console=tty0
```
(Names/paths to be matched to the actual card layout and kernel version — kernel, modules and DTB MUST come from the same version/build.)

---

## Where to run this (topology)
You connect the Surface 2 with a USB cable to the **laptop** (`ubuntu@192.0.2.10`, just like the RT). fusee-tools must be **on the laptop**, because it is the USB host talking to APX. `boot-surface2.sh` (on this VM) connects over SSH to the laptop, runs the PID check and launches `run_bootloader.sh` in the fusee-tools directory deployed on the laptop.

Deployment (one-time, after building the binaries): copy the entire `resources/fusee/fusee-tools/` to the laptop (e.g. to `~/fusee-tools-s2/`) together with `u-boot-dtb-tegra.bin`. Details in [STATUS.md](STATUS.md).
