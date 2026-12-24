# Surface 2 — sources

## Boot / U-Boot / fusee
- U-Boot board (official): https://docs.u-boot.org/en/latest/board/microsoft/surface-2.html
  - `make surface-2_defconfig` → `u-boot-dtb-tegra.bin`
  - coldboot: `./run_bootloader.sh -s T114 -t ./bct/surface-2.bct`
  - RCM: Power + Volume-UP; U-Boot looks for extlinux.conf on microSD, then eMMC; Volume-DOWN = bootmenu
- fusee-tools (Fusée Gelée T20/T30/T114 tools): https://codeberg.org/libre-tegra/fusee-tools
  - mirror/fork: https://codeberg.org/vizPilot/fusee-tools , https://codeberg.org/SileNTViP/fusee-tools
  - submodules: https://codeberg.org/libre-tegra/fusee-launcher-new , https://codeberg.org/libre-tegra/tegrarcm
- U-Boot by Svyatoslav Ryhel (many Tegra20/30/114 devices) — GitLab (Ryhel's profile; sign-off on the surface-2 patch)

## Kernel / DTB
- Open-RT kernel files: https://files.open-rt.party/Linux/Kernel/
  - `tegra114-microsoft-surface-2.dtb` (22 KB, 2024-04)
  - `surface-2-3.4-kernel-ubuntu-bootfiles.zip` (zImage 3.4 + uboot.env)
  - `3.4.113jeybee-g5a1d624surface_2.tar.gz`
  - (5.17 kernels under "surface-rt" names — to be verified whether they cover tegra114)
- grate-linux (kernel with Tegra patches, including Surface 2): https://github.com/Open-Surface-RT/grate-linux
- Open-RT gitbook (Surface RT; boot/Fusée section): https://open-rt.gitbook.io/open-surfacert/

## "Revival" / reference projects
- Arch Linux on the Surface 2: https://github.com/sidchintamaneni/surface-2-arch-linux
- Surface 2 Ubuntu 22.04 (eMMC replacement, 1080p display): https://github.com/dxmxzj/surface2-revival
- Blog (2025) Running Linux on Microsoft Surface 2 RT: https://www.andrewjameslee.com/2025/03/running-linux-on-microsoft-surface-2-rt.html
- Ubuntu wiki ARM/SurfaceRT (mentions tegra114-microsoft-surface-2.dtb): https://wiki.ubuntu.com/ARM/SurfaceRT

## Firmware (local, on the VM)
- Surface 2 UEFI: `/home/user/surfacert/download/extracted/Firmware/Surface_2/Surface2UEFI.bin` (for analyzing the "Yahallo"/UEFI path)
- Windows RT 8.1 recovery: `/home/user/surfacert/Surface2_BMR_60.2.19.0.zip` (a fresh factory system on the eMMC)

## A note on naming
"Fusée Gelée" in the open-rt/fusee-tools project refers to the RCM coldboot method for the whole T20/T30/T114 family (not just the original T210/Switch exploit). For the Surface 2 the payload and nvflash from the T114 branch are used.
