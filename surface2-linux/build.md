# Surface 2 — budowa binarek boot

Do pełnego łańcucha boot brakuje dwóch binarek: **payload T114** i **U-Boot (surface-2)**. Oba budowane są cross-compilerem ARM.

> Uwaga: na tej VM dostępny jest `arm-linux-gnueabihf-gcc` (tym budowano U-Boota RT). Brak bare-metal `arm-none-eabi-`. Payload jest freestanding (`-nostdlib -ffreestanding`), więc powinien zbudować się override'em `CROSS_COMPILE=arm-linux-gnueabihf-`; jeśli nie, doinstalować `gcc-arm-none-eabi`.
>
> **Krok budowy payloadu był blokowany przez auto-mode (reason „Undermining Oversight")** — wymaga wyraźnej zgody użytkownika, zanim zostanie wykonany. Poniższe komendy są udokumentowane do zatwierdzenia/wykonania przez użytkownika.

## 1. Payload T114 (`patch_irom.bin`)
Katalog: `resources/fusee/fusee-tools/payloads/`
```
cd resources/fusee/fusee-tools/payloads
make T114 CROSS_COMPILE=arm-linux-gnueabihf-
# (lub, po doinstalowaniu toolchaina bare-metal:)
# sudo apt-get install -y gcc-arm-none-eabi
# make T114
```
Wynik oczekiwany: `payloads/out/T114/patch_irom.bin` (plus warianty UART). To jest payload, którego używa `run_bootloader.sh -s T114`.

## 2. U-Boot (`u-boot-dtb-tegra.bin` z `surface-2_defconfig`)
Lokalne drzewo `surfacert/build/u-boot` ma tylko `dalmore_defconfig` (brak `surface-2`). Trzeba nowszego U-Boota (mainline lub drzewo Svyatoslava Ryhela z obsługą Tegra20/30/114).
```
git clone https://source.denx.de/u-boot/u-boot.git u-boot-s2     # mainline (ma surface-2_defconfig)
# albo drzewo Ryhela (GitLab) jeśli mainline nie ma danego urządzenia
cd u-boot-s2
export CROSS_COMPILE=arm-linux-gnueabihf-     # wg dokumentacji: arm-none-eabi-; gnueabihf działa dla RT
make surface-2_defconfig
make -j"$(nproc)"
# wynik: u-boot-dtb-tegra.bin
```
Gotowy `u-boot-dtb-tegra.bin` kopiujemy do katalogu fusee-tools (obok `run_bootloader.sh`) albo podajemy przez `-b`.

## 3. Kernel + DTB + moduły
- DTB: `resources/kernel/tegra114-microsoft-surface-2.dtb` (mamy, 2024-04).
- zImage referencyjny 3.4: w `surface-2-3.4-kernel-ubuntu-bootfiles.zip` (mamy).
- Docelowo: kernel ~5.17 dla tegra114-surface-2 (open-rt / grate-linux / projekty revival). **Kernel + moduły + DTB muszą pochodzić z tej samej wersji/buildu.**

## 4. Deployment na laptop (host USB)
Po zbudowaniu: skopiować `resources/fusee/fusee-tools/` + `u-boot-dtb-tegra.bin` na laptop (`ubuntu@192.0.2.10`, np. `~/fusee-tools-s2/`). Wtedy `boot-surface2.sh` odpali start zdalnie (z checkiem PID 7335).

## Zależności hosta (laptop)
- `python3` + `pyusb`/`libusb` (dla fusee-launcher),
- uprawnienia do urządzenia USB (udev/root),
- `nvflash` jest dostarczony w `utils/` (nie trzeba instalować).
