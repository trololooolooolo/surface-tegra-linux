# Surface 2 — hardware

## SoC and basics
- **SoC:** NVIDIA Tegra 4 (**T114**, `nvidia,tegra114`), ARM Cortex-A15 quad-core (ARMv7, 32-bit) + low-power core (4+1).
- **RAM:** 2 GB.
- **Display:** 10.6", 1920×1080 (ClearType Full HD).
- **Internal storage:** eMMC 32 GB or 64 GB (variant depends on the model — to be confirmed on the unit).
- **Factory OS:** Windows RT 8.1 (ARM32), locked bootloader, Secure Boot = ON.
- **DTB (Linux):** `tegra114-microsoft-surface-2.dtb` — confirmed `model = "Microsoft Surface 2"`, `compatible = "microsoft,surface-2","nvidia,tegra114"`.

## USB identification in APX mode
- **Surface 2 (Tegra114):** `0955:7335` ← THIS is the target of the T114 payload.
- Surface RT (Tegra30): `0955:7130` ← a different device, do NOT confuse them.

Verification: `lsusb -d 0955:7335` (must be present) and `lsusb -d 0955:7130` (must be empty).

## Entering RCM/APX mode
**Power + Volume-UP** from a full power-off. (On the Surface RT it was Volume-DOWN — here it is the opposite.)

## Boot-chain differences vs Surface RT
| element | Surface RT | Surface 2 |
|---|---|---|
| SoC | tegra30 | tegra114 (T114) |
| APX PID | 0955:7130 | **0955:7335** |
| RCM combo | Power+Vol-Down | **Power+Vol-Up** |
| fusee payload | tegra30 | **T114 patch_irom.bin** |
| nvflash | v1.13.87205 | **v3.08.1700** |
| BCT | surface-rt.bct | **surface-2.bct** |
| DTB | tegra30-microsoft-surface-rt | **tegra114-microsoft-surface-2** |

## Peripherals (to be verified on the hardware under Linux)
- **WiFi:** the Surface 2 uses a Marvell chip (88W8797/88W8897 family, `mwifiex`/SDIO) — to be confirmed exactly which one and whether the same fix as on the RT (regulator/GPIO) applies. Firmware = Marvell's closed blobs from `linux-firmware`.
- **Type Cover:** on this unit the Type Cover was tested under a fresh Windows RT 8.1 and **did not work** — judged to be hardware-faulty (not a driver problem). See the project note `typecover-hardware-faulty`.
- **Touch / GPU (grate):** the Tegra 4 GPU is supported experimentally by the `grate` driver; status to be verified on the target kernel.
- **Battery / charging / sensors:** to be mapped from the DTB and from testing.

## Kernel state (an important limitation)
Unlike the Surface RT (kernel 7.0.1), for the Surface 2 **the latest known to boot is ~5.17** (open-rt / Arch ARM). An old, well-working **3.4** is also available (bootfiles with zImage). This is a real project limitation — newer kernels for tegra114-surface-2 have to be found/ported.
