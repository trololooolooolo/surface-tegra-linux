# Surface 2 — building the boot binaries

The full boot chain is missing two binaries: the **T114 payload** and **U-Boot (surface-2)**. Both are built with an ARM cross-compiler.

> Note: on this VM `arm-linux-gnueabihf-gcc` is available (it was used to build the RT U-Boot). There is no bare-metal `arm-none-eabi-`. The payload is freestanding (`-nostdlib -ffreestanding`), so it should build with the `CROSS_COMPILE=arm-linux-gnueabihf-` override; if not, install `gcc-arm-none-eabi`.
>
> **The payload build step was blocked by auto-mode (reason "Undermining Oversight")** — it requires the user's explicit consent before being run. The commands below are documented for the user to approve/execute.

## 1. T114 payload (`patch_irom.bin`)
Directory: `resources/fusee/fusee-tools/payloads/`
```
cd resources/fusee/fusee-tools/payloads
make T114 CROSS_COMPILE=arm-linux-gnueabihf-
# (or, after installing the bare-metal toolchain:)
# sudo apt-get install -y gcc-arm-none-eabi
# make T114
```
Expected result: `payloads/out/T114/patch_irom.bin` (plus UART variants). This is the payload that `run_bootloader.sh -s T114` uses.

## 2. U-Boot (`u-boot-dtb-tegra.bin` from `surface-2_defconfig`)
The local `surfacert/build/u-boot` tree only has `dalmore_defconfig` (no `surface-2`). You need a newer U-Boot (mainline or Svyatoslav Ryhel's tree with Tegra20/30/114 support).
```
git clone https://source.denx.de/u-boot/u-boot.git u-boot-s2     # mainline (has surface-2_defconfig)
# or Ryhel's tree (GitLab) if mainline lacks the given device
cd u-boot-s2
export CROSS_COMPILE=arm-linux-gnueabihf-     # per the docs: arm-none-eabi-; gnueabihf works for the RT
make surface-2_defconfig
make -j"$(nproc)"
# result: u-boot-dtb-tegra.bin
```
We copy the finished `u-boot-dtb-tegra.bin` into the fusee-tools directory (next to `run_bootloader.sh`) or pass it via `-b`.

## 3. Kernel + DTB + modules
- DTB: `resources/kernel/tegra114-microsoft-surface-2.dtb` (we have it, 2024-04).
- Reference zImage 3.4: in `surface-2-3.4-kernel-ubuntu-bootfiles.zip` (we have it).
- Eventually: a ~5.17 kernel for tegra114-surface-2 (open-rt / grate-linux / revival projects). **Kernel + modules + DTB must come from the same version/build.**

## 4. Deployment to the laptop (USB host)
After building: copy `resources/fusee/fusee-tools/` + `u-boot-dtb-tegra.bin` to the laptop (`ubuntu@192.0.2.10`, e.g. `~/fusee-tools-s2/`). Then `boot-surface2.sh` will launch the boot remotely (with the PID 7335 check).

## Host dependencies (laptop)
- `python3` + `pyusb`/`libusb` (for fusee-launcher),
- permissions for the USB device (udev/root),
- `nvflash` is shipped in `utils/` (no need to install it).
