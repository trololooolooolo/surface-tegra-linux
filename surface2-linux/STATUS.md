# Surface 2 — stan prac

Aktualizacja: 2026-12-20.

## 🔀 PIVOT 2026-12-20 — metoda boot zmieniona
Ścieżka U-Boot/RCM/nvflash **utknęła**: APX (Power+Vol-UP) działa, exploit fusée (patch_irom T114) działa, ale **`nvflash_v3.08.1700` zawiesza się zaraz po „started"** i nie wgrywa U-Boota (próbowano sudo, pty, czyste urządzenie). Co ważne — **żaden działający projekt (surface2-revival, surface-2-arch-linux) NIE używa U-Boot/RCM**. Oba używają **Golden Keys + Yahallo (wyłączenie Secure Boot z Windows RT) → kernel EFI-stub**, boot **Vol-DOWN + Power** z USB (ta sama droga co recovery przez hub).

**Decyzja:** przechodzimy na metodę **Yahallo/EFI-stub wg `dxmxzj/surface2-revival` (Ubuntu 22.04 + Linux 5.17 na eMMC)**. Repo w `resources/surface2-revival/`. Zbudowane payload T114 + U-Boot zostają jako fallback (nieaktywne).

**Plan nowej ścieżki:**
1. **Phase 1 — odblokowanie Secure Boot** (gotowe): pendrive FAT32 z `resources/surface2-revival/unlock-usb/` → w Windows RT uruchomić `1-Install_Golden_Keys.cmd` → `2-Enable_Test_Signing.cmd` → `3-Disable_Secure_Boot_Yahallo.cmd`. Samowystarczalne.
2. **Phase 2 — rootfs + boot.efi + golden DTB**: surface2-revival klonuje „golden backup" z działającego Surface 2 #1 — nie mamy, więc trzeba **zbudować od zera** (Ubuntu 22.04 ARMhf rootfs, kernel 5.17 `boot.efi`, golden DTB z `scripts/build_golden_dtb.py`). To większe zadanie.
3. **Instalacja na eMMC** przez installer USB (`build-usb-installer.sh`), boot Vol-Down+Power.

---

## 🛠️ Budowa systemu (Phase 2) — w toku od 2026-12-20
Katalog `build/` (opis: `build/README.md`). Cel: Ubuntu **26.04 armhf** (resolute; jest w ports, ma Phosh 0.54) + installer USB dwupoziomowy.

Ustalenia korygujące `task-fable-build.md`:
- **`boot.efi` rc4 (bootfiles RPi) nie umie ładować initrd** (`EFI_GENERIC_STUB_INITRD_CMDLINE_LOADER` wyłączone w jego IKCONFIG). Instalator z initrd musi startować z **rc3** (`boot.efi` 7 508 480 B z `surface-2-debian-usb-bootfiles.zip` — ten sam, którego używa surface2-revival). Na eMMC instalowany jest rc4, bo tylko do niego mamy moduł `mwifiex_sdio`.
- **`archlinux-surface2.img.xz` nie zawiera modułów 5.17** (ma 6.2.1-ARCH i 3.4). Moduły rc4 pochodzą z `rpi-bookworm-bootable-usb-winpe-installer-surface2.img.xz`.
- **Linux 5.17 nie widzi zewnętrznego USB bez przełączenia padów** (hack MMIO z surface2-revival, użyty w `/init`); fallback: ta sama zawartość na microSD.
- **Tablica partycji eMMC: GPT** (tak faktycznie robią oba projekty wzorcowe; „MBR" w README revival jest nieaktualne). ESP 256 MB.
- **GPU:** Mesa z Ubuntu nie ma sterownika GR3D (grate to osobny fork) → Phosh na llvmpipe.
- Golden DTB był walidowany z rc3, nie rc4 → na nośniku są alternatywy (`alt/`, `install.conf`).

Stan: **nośnik instalacyjny zbudowany** → `build/out/media/` (735 MB: rc3 + initrd 4,3 MB + `surface2-rootfs.tar.gz` 707 MiB, Ubuntu 26.04, Phosh 0.54, 1124 pakiety). Narzędzia initrd sprawdzone pod emulacją; **nic nie było jeszcze testowane na tablecie.** Następny krok (decyzja użytkownika): skopiować zawartość `build/out/media/` na pendrive FAT32/MBR (opcjonalnie dodać `wifi.txt`), boot Vol-Down+Power — instalator kasuje eMMC.

---

## (poniżej: stan ścieżki U-Boot/RCM — zaparkowana)

## ✅ Mamy (zebrane/zweryfikowane)
- **fusee-tools** (`resources/fusee/fusee-tools/`) — kompletny toolchain coldboot:
  - `run_bootloader.sh` z obsługą `-s T114`
  - `bct/surface-2.bct` (8192 B) — potwierdzony
  - `utils/nvflash_v3.08.1700_miniloader_patched` + `utils/flash.cfg`
  - submoduły `fusee-launcher-new` (fusee-launcher.py, intermezzo.bin, iram_loader.bin) i `tegrarcm` — dociągnięte
  - źródła payloadów (`payloads/`, w tym `dump_irom_surface2.c`)
- **DTB**: `resources/kernel/tegra114-microsoft-surface-2.dtb` — potwierdzone `model = "Microsoft Surface 2"`.
- **Kernel referencyjny 3.4**: `resources/kernel/bootfiles-3.4/{zImage,uboot.env}`.
- **boot-surface2.sh** — skrypt bootujący z twardym zabezpieczeniem PID (wymaga 7335, odmawia przy 7130).
- Dokumentacja: README, boot-method, hardware, build, references.
- Lokalnie dostępne: firmware UEFI Surface 2 i recovery Windows RT (patrz references).

## ✅ Zbudowane (2026-12-20)
1. **Payload T114** `resources/fusee/fusee-tools/payloads/out/T114/patch_irom.bin` (156 B) — `make T114 CROSS_COMPILE=arm-linux-gnueabihf-`.
2. **U-Boot** `u-boot-dtb-tegra.bin` (815 KB) z `surface-2_defconfig` — mainline U-Boot (`resources/uboot/u-boot-s2/`), toolchain `arm-linux-gnueabihf-`. Wdrożony do `fusee-tools/` (domyślna ścieżka bootloadera) + kopia w `resources/uboot/`.
   - Uwaga: mainline buduje DWIE rewizje DTB: `tegra114-microsoft-surface-2-0b.dtb` i `-13.dtb` (warianty płyty/panelu) — obie zachowane w `resources/kernel/`. Do ustalenia, która pasuje do egzemplarza.

## ⏳ Do zrobienia (blokujące uruchomienie)
3. **Deployment na laptop**: skopiować cały `resources/fusee/fusee-tools/` (z wbudowanym `u-boot-dtb-tegra.bin` i `payloads/out/T114/`) do `~/fusee-tools-s2/` na `ubuntu@laptop.lan`; zweryfikować pyusb/libusb/uprawnienia USB.
4. **Pierwszy boot testowy (bez karty)**: Surface 2 → RCM (Power+Vol-UP) → `boot-surface2.sh` → sprawdzić, czy U-Boot w ogóle wstaje (ekran/konsola) i widzi eMMC/USB.
5. **Karta microSD**: partycja boot z `extlinux/extlinux.conf` + `zImage` + właściwy DTB + rootfs; potem boot do Linuksa.

## ⏳ Do ustalenia (kierunek OS)
- **Wersja kernela**: 3.4 (pewny, stary) vs ~5.17 (najświeższy znany jako bootujący). Nowszego niż 5.17 dla tegra114-surface-2 prawdopodobnie trzeba portować.
- **Rootfs / dystrybucja**: Arch ARM armv7h (jak rt-shell na RT) / Ubuntu (jak surface2-revival) / Raspbian-like.
- **Nośnik**: microSD (nieinwazyjnie, U-Boot czyta ją pierwszą) vs eMMC (trwale, wymaga ostrożności — kasuje Windows RT).
- **WiFi/peryferia**: potwierdzić układ WiFi i czy fix z RT ma zastosowanie.
- **Trwałość bootu**: na razie coldboot do RAM (RCM przy każdym starcie). Opcja UEFI+Yahallo później.

## Następny sensowny krok
Zbudować obie binarki (payload + U-Boot) — po Twojej zgodzie na krok budowy payloadu — potem deploy na laptop i pierwszy boot testowy do konsoli U-Boot (bez karty: sprawdzimy czy U-Boot w ogóle wstaje i widzi eMMC/USB).
