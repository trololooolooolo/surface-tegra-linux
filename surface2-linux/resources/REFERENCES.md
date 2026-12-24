# Surface 2 — źródła

## Boot / U-Boot / fusee
- U-Boot board (oficjalne): https://docs.u-boot.org/en/latest/board/microsoft/surface-2.html
  - `make surface-2_defconfig` → `u-boot-dtb-tegra.bin`
  - coldboot: `./run_bootloader.sh -s T114 -t ./bct/surface-2.bct`
  - RCM: Power + Volume-UP; U-Boot szuka extlinux.conf na microSD, potem eMMC; Volume-DOWN = bootmenu
- fusee-tools (narzędzia Fusée Gelée T20/T30/T114): https://codeberg.org/libre-tegra/fusee-tools
  - mirror/fork: https://codeberg.org/vizPilot/fusee-tools , https://codeberg.org/SileNTViP/fusee-tools
  - submoduły: https://codeberg.org/libre-tegra/fusee-launcher-new , https://codeberg.org/libre-tegra/tegrarcm
- U-Boot Svyatoslav Ryhel (wiele urządzeń Tegra20/30/114) — GitLab (profil Ryhel; sign-off patcha surface-2)

## Kernel / DTB
- Open-RT pliki kernela: https://files.open-rt.party/Linux/Kernel/
  - `tegra114-microsoft-surface-2.dtb` (22 KB, 2024-04)
  - `surface-2-3.4-kernel-ubuntu-bootfiles.zip` (zImage 3.4 + uboot.env)
  - `3.4.113jeybee-g5a1d624surface_2.tar.gz`
  - (kernele 5.17 w nazwach „surface-rt" — do weryfikacji czy obejmują tegra114)
- grate-linux (kernel z patchami Tegra, w tym Surface 2): https://github.com/Open-Surface-RT/grate-linux
- Open-RT gitbook (Surface RT; sekcja boot/Fusée): https://open-rt.gitbook.io/open-surfacert/

## Projekty „revival" / referencyjne
- Arch Linux na Surface 2: https://github.com/sidchintamaneni/surface-2-arch-linux
- Surface 2 Ubuntu 22.04 (eMMC replacement, 1080p display): https://github.com/dxmxzj/surface2-revival
- Blog (2025) Running Linux on Microsoft Surface 2 RT: https://www.andrewjameslee.com/2025/03/running-linux-on-microsoft-surface-2-rt.html
- Ubuntu wiki ARM/SurfaceRT (wspomina tegra114-microsoft-surface-2.dtb): https://wiki.ubuntu.com/ARM/SurfaceRT

## Firmware (lokalnie, na VM)
- UEFI Surface 2: `/home/user/surfacert/download/extracted/Firmware/Surface_2/Surface2UEFI.bin` (do analizy ścieżki „Yahallo"/UEFI)
- Recovery Windows RT 8.1: `/home/user/surfacert/Surface2_BMR_60.2.19.0.zip` (świeży system fabryczny na eMMC)

## Uwaga o nazewnictwie
„Fusée Gelée" w projekcie open-rt/fusee-tools oznacza metodę coldboot RCM dla całej rodziny T20/T30/T114 (nie tylko oryginalny exploit T210/Switch). Dla Surface 2 używany jest payload i nvflash z gałęzi T114.
