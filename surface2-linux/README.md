# Surface 2 — Linux (Tegra 4 / tegra114)

Pakiet przygotowujący uruchomienie Linuksa na **Microsoft Surface 2** (SoC NVIDIA **Tegra 4 / T114**, ARMv7 32-bit). System operacyjny rozwijany jest w tym katalogu (`/home/user/surface2-linux`). To jest czysty development nowego kodu/konfiguracji bootu — nic nie jest nadpisywane na urządzeniu bez wyraźnej decyzji (domyślna ścieżka ładuje U-Boot do RAM, zostawiając wewnętrzny system nietknięty).

## ⚠️ To NIE jest Surface RT

Surface 2 i Surface RT to **różny krzem** i łańcuchy boot się NIE przenoszą 1:1:

| | Surface RT | **Surface 2** |
|---|---|---|
| SoC | Tegra 3 (tegra30) | **Tegra 4 (tegra114 / T114)** |
| APX USB PID | `0955:7130` | **`0955:7335`** |
| RCM (wejście w APX) | Power + Volume-**DOWN** | **Power + Volume-UP** |
| fusee payload | tegra30 | **T114** (`payloads/out/T114/patch_irom.bin`) |
| nvflash | v1.13.87205 | **v3.08.1700** |
| BCT | `surface-rt.bct` | **`surface-2.bct`** |

**Zasada bezpieczeństwa (twarda):** payload T114 wolno wysłać WYŁĄCZNIE do urządzenia z PID `0955:7335`. Nigdy do `0955:7130` (Surface RT). I odwrotnie — payload tegra30 nigdy do `7335`. Skrypt `boot-surface2.sh` wymusza ten warunek i odmawia startu, jeśli widzi zły PID.

## Łańcuch boot (potwierdzony)

1. Surface 2 w trybie RCM/APX: **Power + Volume-UP** (z pełnego OFF) → host widzi `0955:7335`.
2. `fusee-launcher.py payloads/out/T114/patch_irom.bin` — exploit RCM ładuje stage do IRAM.
3. `nvflash_v3.08.1700_miniloader_patched --setbct --bct bct/surface-2.bct --configfile utils/flash.cfg --bl u-boot-dtb-tegra.bin --go` — wgranie U-Boota do RAM.
4. U-Boot szuka `extlinux.conf` najpierw na **microSD**, potem na **eMMC**. (Volume-DOWN w trakcie → bootmenu: mount SD/eMMC jako mass storage, fastboot, poweroff, konsola U-Boot.)

Szczegóły: **[boot-method.md](boot-method.md)**. Budowa binarek: **[build.md](build.md)**. Stan prac i braki: **[STATUS.md](STATUS.md)**.

> **⚠️ PIVOT 2026-12-20:** metoda boot zmieniona z U-Boot/RCM (utknęła na nvflash) na **Yahallo + EFI-stub (kernel 5.17)** wg `dxmxzj/surface2-revival`. Phase 1 (odblokowanie Secure Boot) ZROBIONE. **Zadanie do budowy systemu dla agenta: [task-fable-build.md](task-fable-build.md)** — najświeższy Ubuntu z dotykiem na eMMC.

## Układ katalogu

```
surface2-linux/
├── README.md             — ten plik
├── boot-method.md        — dokładna procedura boot + bezpieczeństwo
├── hardware.md           — specyfikacja Surface 2, PIDy, różnice vs RT
├── build.md              — jak zbudować payload T114 i U-Boot surface-2
├── STATUS.md             — co mamy / czego brakuje / następne kroki
├── boot-surface2.sh      — skrypt bootujący z zabezpieczeniem PID (7335, nie 7130)
└── resources/
    ├── REFERENCES.md     — źródła (repo, dokumentacja, wątki)
    ├── fusee/fusee-tools/ — toolchain coldboot (run_bootloader.sh, surface-2.bct, nvflash, payloady-źródła, submoduły)
    ├── kernel/           — tegra114-microsoft-surface-2.dtb, zImage 3.4 (bootfiles), (docelowo 5.17)
    ├── uboot/            — (docelowo) u-boot-dtb-tegra.bin z surface-2_defconfig
    └── firmware/         — wskaźniki do firmware UEFI Surface 2 i blobów WiFi
```

## Stan w skrócie

- ✅ Toolchain coldboot (fusee-tools) z `surface-2.bct`, nvflash v3.08, submoduły — kompletny.
- ✅ DTB `tegra114-microsoft-surface-2.dtb` (potwierdzony `model = "Microsoft Surface 2"`).
- ✅ Referencyjny `zImage` 3.4 + `uboot.env`.
- ⏳ **Do zbudowania:** payload `patch_irom.bin` (T114) oraz `u-boot-dtb-tegra.bin` (`surface-2_defconfig`). Krok budowy wymaga zatwierdzenia (auto-mode).
- ⏳ **Do ustalenia:** docelowa wersja kernela (najnowszy znany jako bootujący ≈ 5.17), rootfs/dystrybucja, nośnik (microSD vs eMMC).
