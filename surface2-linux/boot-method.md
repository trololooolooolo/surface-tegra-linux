# Surface 2 — metoda boot (Tegra 4 / T114)

Źródła potwierdzające: oficjalna dokumentacja U-Boot (`docs.u-boot.org/en/latest/board/microsoft/surface-2.html`) oraz fusee-tools (`codeberg.org/libre-tegra/fusee-tools`). Patrz [resources/REFERENCES.md](resources/REFERENCES.md).

## Dwie możliwe ścieżki

### A) Coldboot do RAM (domyślna, nieinwazyjna) — ZALECANA na start
U-Boot ładowany do RAM przez RCM/Fusée przy każdym starcie. **Nie dotyka eMMC, Windows RT zostaje nietknięty.** Dokładny analog tego, co działa na Surface RT. To jest ścieżka tego pakietu.

### B) UEFI + „Yahallo" (trwała)
Boot przez firmware UEFI Surface 2 z wyłączonym Secure Boot (metoda „Yahallo"), następnie kernel z EFI-stub, łańcuch przez pliki boot Windows → loader open-rt → kernel. Trwałe, ale inwazyjne i trudniejsze. Do rozważenia później. (Surface 2 fabrycznie ma Secure Boot = ON i nie uruchomi niepodpisanego loadera, dopóki nie zostanie wyłączony.)

---

## Ścieżka A — krok po kroku

### 1. Wejście w tryb RCM/APX
Z **pełnego wyłączenia**: przytrzymaj **Power + Volume-UP**. Host PC powinien wykryć urządzenie **APX** o PID **`0955:7335`**.

> Uwaga: na Surface 2 to **Volume-UP** (na Surface RT było Volume-DOWN). Volume-DOWN na Surface 2 służy do wejścia w bootmenu U-Boota już PO załadowaniu.

### 2. Sprawdzenie bezpieczeństwa (OBOWIĄZKOWE)
```
lsusb -d 0955:7335   # MUSI pokazać urządzenie APX (Tegra114 = Surface 2)
lsusb -d 0955:7130   # MUSI być PUSTE (to Surface RT / tegra30 — zły payload!)
```
Jeśli widać `7130` albo nie widać `7335` → **NIE kontynuuj**. `boot-surface2.sh` robi ten check automatycznie i odmawia startu.

### 3. Odpalenie (z katalogu fusee-tools)
Jedną komendą:
```
./run_bootloader.sh -s T114 -t ./bct/surface-2.bct
```
To wykonuje dwa etapy (zawartość `run_bootloader.sh`):
```
./fusee-launcher-new/fusee-launcher.py ./payloads/out/T114/patch_irom.bin
sleep 1
./utils/nvflash_v3.08.1700_miniloader_patched \
    --setbct --bct ./bct/surface-2.bct \
    --configfile ./utils/flash.cfg \
    --bl u-boot-dtb-tegra.bin --go
```
- `-s T114` → wybiera nvflash v3.08.1700 i payload z `payloads/out/T114/`.
- `-t ./bct/surface-2.bct` → BCT Surface 2 (obecny w repo, 8192 B).
- `-b` (opcjonalny) → ścieżka bootloadera; domyślnie `u-boot-dtb-tegra.bin` w bieżącym katalogu.

Końcowy komunikat nvflash w stylu „bootloader failed / download failed" jest **normalny** (U-Boot przejął), analogicznie jak na RT.

### 4. U-Boot → Linux
U-Boot szuka `extlinux.conf`:
1. najpierw na **microSD**,
2. potem na **eMMC**.

Przytrzymanie **Volume-DOWN** podczas ładowania → **bootmenu** U-Boota: montowanie microSD/eMMC jako mass storage (USB), fastboot, poweroff, konsola U-Boot.

Przykładowy `extlinux/extlinux.conf` (na partycji boot microSD):
```
default surface2
label surface2
    kernel /zImage
    fdt /tegra114-microsoft-surface-2.dtb
    append root=/dev/mmcblk1p2 rw rootwait console=tty0
```
(Nazwy/ścieżki do dopasowania do faktycznego layoutu karty i wersji kernela — kernel, moduły i DTB MUSZĄ pochodzić z tej samej wersji/buildu.)

---

## Gdzie to uruchamiać (topologia)
Surface 2 podłączasz kablem USB do **laptopa** (`ubuntu@192.0.2.10`, tak jak RT). fusee-tools muszą być **na laptopie**, bo to on jest hostem USB rozmawiającym z APX. `boot-surface2.sh` (na tej VM) łączy się po SSH z laptopem, robi check PID i odpala `run_bootloader.sh` w rozłożonym na laptopie katalogu fusee-tools.

Deployment (jednorazowo, po zbudowaniu binarek): skopiować cały `resources/fusee/fusee-tools/` na laptop (np. do `~/fusee-tools-s2/`) wraz z `u-boot-dtb-tegra.bin`. Szczegóły w [STATUS.md](STATUS.md).
