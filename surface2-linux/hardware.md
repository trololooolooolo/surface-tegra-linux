# Surface 2 — sprzęt

## SoC i podstawy
- **SoC:** NVIDIA Tegra 4 (**T114**, `nvidia,tegra114`), ARM Cortex-A15 quad-core (ARMv7, 32-bit) + rdzeń oszczędny (4+1).
- **RAM:** 2 GB.
- **Ekran:** 10.6", 1920×1080 (ClearType Full HD).
- **Pamięć wewnętrzna:** eMMC 32 GB lub 64 GB (wariant zależny od modelu — do potwierdzenia na egzemplarzu).
- **System fabryczny:** Windows RT 8.1 (ARM32), bootloader zablokowany, Secure Boot = ON.
- **DTB (Linux):** `tegra114-microsoft-surface-2.dtb` — potwierdzone `model = "Microsoft Surface 2"`, `compatible = "microsoft,surface-2","nvidia,tegra114"`.

## Identyfikacja USB w trybie APX
- **Surface 2 (Tegra114):** `0955:7335` ← TO jest cel payloadu T114.
- Surface RT (Tegra30): `0955:7130` ← inne urządzenie, NIE mylić.

Weryfikacja: `lsusb -d 0955:7335` (musi być) oraz `lsusb -d 0955:7130` (musi być puste).

## Wejście w tryb RCM/APX
**Power + Volume-UP** z pełnego wyłączenia. (Na Surface RT było Volume-DOWN — tu odwrotnie.)

## Różnice łańcucha boot vs Surface RT
| element | Surface RT | Surface 2 |
|---|---|---|
| SoC | tegra30 | tegra114 (T114) |
| APX PID | 0955:7130 | **0955:7335** |
| RCM combo | Power+Vol-Down | **Power+Vol-Up** |
| fusee payload | tegra30 | **T114 patch_irom.bin** |
| nvflash | v1.13.87205 | **v3.08.1700** |
| BCT | surface-rt.bct | **surface-2.bct** |
| DTB | tegra30-microsoft-surface-rt | **tegra114-microsoft-surface-2** |

## Peryferia (do weryfikacji na sprzęcie pod Linuksem)
- **WiFi:** Surface 2 używa układu Marvell (rodzina 88W8797/88W8897, `mwifiex`/SDIO) — do potwierdzenia, jaki dokładnie i czy ten sam fix co na RT (regulator/GPIO) ma zastosowanie. Firmware = zamknięte bloby Marvella z `linux-firmware`.
- **Type Cover:** na tym egzemplarzu Type Cover był testowany pod świeżym Windows RT 8.1 i **nie działał** — uznany za uszkodzony sprzętowo (nie problem sterownika). Patrz notatka projektowa `typecover-hardware-faulty`.
- **Dotyk / GPU (grate):** GPU Tegra 4 obsługiwane eksperymentalnie przez sterownik `grate`; stan do weryfikacji na docelowym kernelu.
- **Bateria / ładowanie / czujniki:** do zmapowania z DTB i testów.

## Stan kernela (ważne ograniczenie)
W przeciwieństwie do Surface RT (kernel 7.0.1), dla Surface 2 **najświeższy znany jako bootujący to ~5.17** (open-rt / Arch ARM). Dostępny też stary, dobrze działający **3.4** (bootfiles z zImage). To realne ograniczenie projektu — nowszych kerneli dla tegra114-surface-2 trzeba szukać/portować.
