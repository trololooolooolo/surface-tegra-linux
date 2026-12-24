# Zadanie dla agenta Fable — Surface 2: najświeższy system z dotykiem

## Cel
Zbudować i uruchomić na **Microsoft Surface 2 (Tegra 4 / T114)** możliwie najświeższy, **dotykowy** system Linux, zainstalowany na wewnętrznym **eMMC** (`/dev/mmcblk0`). **Preferencja: Ubuntu.** Boot przez odblokowany UEFI (Secure Boot już wyłączony) + kernel EFI‑stub.

## Stan wyjściowy (gotowe)
- **Phase 1 ZROBIONE:** Secure Boot trwale wyłączony na tym egzemplarzu (Golden Keys + Yahallo z Windows RT). Urządzenie uruchomi niepodpisany loader EFI.
- Mamy pełny **boot chain + kernel 5.17** oraz **golden DTB** lokalnie (patrz Zasoby).
- Windows RT 8.1 nadal na eMMC — instalacja Linuksa na eMMC go nadpisze (świadoma decyzja; recovery jest zachowane, patrz Zasoby).

## Twarde ograniczenia (to NIE jest zwykły ARM — czytaj uważnie)
- SoC **Tegra 4 / T114**, **ARMv7 32‑bit (armhf)**, 2 GB RAM, eMMC 32 GB, ekran 10.6" 1920×1080 DSI (panel Samsung 106HL02) + micro‑HDMI.
- **Kernel pinowany na ~5.17.** Dostarczony `boot.efi` = `5.17.0-rc4-next-20220217-g21d89a4d51a7` (EFI‑stub). To **najświeższy kernel znany jako działający** na tegra114 (panel DSI, GPU grate, WiFi). **NIE buduj nowszego kernela na start** — mainline tegra114 nie poszedł dalej; to ślepa uliczka. „Świeżość" bierzemy z **userspace (nowy Ubuntu)**, nie z kernela.
- **Dotyk:** Atmel maXTouch (USB `03EB:843C`, ABS_X/Y `0..4095`) — działa z 5.17.
- **WiFi:** Marvell (SD8897/SD8797, `mwifiex`/SDIO, interfejs `mlan0`) — wymaga zamkniętego blobu firmware (`mrvl/sd8897_uapsta.bin` lub `sd8797_uapsta.bin`).
- **GPU:** Tegra 4 ma sterownik **`grate`** (eksperymentalny, GLES2). Compositor GLES2 na Waylandzie (wlroots/Phosh) powinien działać; X11 raczej tylko software.
- **Type Cover NIE działa** (uszkodzony sprzętowo — patrz notatka projektu). Dlatego **klawiatura ekranowa jest obowiązkowa**.

## Metoda boot
Łańcuch (EFI‑stub, nieinwazyjnie dla logiki — ale instalacja idzie na eMMC):
```
UEFI (Secure Boot OFF/Yahallo)
  → /boot/efi/efi/boot/bootarm.efi  (lub efi/microsoft/boot/bootmgfw.efi = test.efi)
  → /boot/efi/boot.efi              (kernel 5.17 EFI-stub)
  → cmdline.txt + golden DTB
  → rootfs ext4 na /dev/mmcblk0p2
```
- **Boot z USB przy instalacji:** z wyłączonego urządzenia trzymaj **Volume‑DOWN**, naciśnij/puść **Power**, puść Vol‑Down przy logo Surface. (Jeśli firmware nie widzi pendrive'a bezpośrednio — włożyć przez **hub USB**; to sprawdzone obejście na tym egzemplarzu.)
- `cmdline.txt` (sprawdzony):
  ```
  dtb=tegra114-microsoft-surface-2.dtb root=/dev/mmcblk0p2 console=tty1 consoleblank=0 loglevel=7 systemd.show_status=true cpuidle.off=1 rootwait rw
  ```

## Layout eMMC (`/dev/mmcblk0`, tablica MBR/msdos)
| Part | Rozmiar | FS | Mount | Zawartość |
|---|---|---|---|---|
| `mmcblk0p1` | 128 MB | FAT32 | `/boot/efi` | `boot.efi`, `test.efi`, `efi/boot/bootarm.efi`, `efi/microsoft/boot/bcd`, `cmdline.txt`, **golden** `tegra114-microsoft-surface-2.dtb` |
| `mmcblk0p2` | reszta (~29 GB) | ext4 | `/` | rootfs Ubuntu armhf |

## Co zbudować / dostarczyć
Preferowany format: **installer USB w architekturze dwupoziomowej** (wg surface2-revival), bo UEFI Surface 2 czyta USB 2.0 wolno (~2–5 MB/s):
1. `initrd.gz` **< 50 MB** (tylko moduły + narzędzia + `/init`), ładuje się ~2 s.
2. Duże payloady (`rootfs.tar.gz`, `boot.tar.gz`) jako **osobne pliki na FAT32** installera; `/init` montuje nośnik i streamuje na eMMC. **Nie pakuj monolitu** (UEFI zawiesza się 3+ min).
Installer ma: spartycjonować `mmcblk0`, wgrać boot chain + golden DTB + cmdline na p1, rozpakować rootfs na p2, wstrzyknąć WiFi/SSH, wygenerować świeże host keys, reboot do eMMC.
Alternatywa: gotowy obraz eMMC do zapisu (jeśli prościej na start).

## Rootfs (preferencja Ubuntu)
- **Bazowo Ubuntu 22.04 armhf (jammy)** — sprawdzone (surface2-revival). Bezpieczny start.
- **„Najświeższy":** spróbować **Ubuntu 24.04 armhf (noble) userspace** na kernelu 5.17 — glibc 24.04 wymaga kernela ≥ 3.x, więc 5.17 formalnie wystarcza; zweryfikować, czy nic nie wymaga nowszych syscalli/cgroup v2 specyfiki. Jeśli problemy → fallback 22.04.
- **Budowa:** `debootstrap` (jammy/noble) armhf → dograć:
  - moduły kernela `5.17.0-rc4-next-20220217-g21d89a4d51a7` (wyciągnąć z obrazu open-rt — jak robi `build.sh` sidchintamaneni, `rdump /usr/lib/modules/$KVER`),
  - firmware Marvell (`mrvl/sd8897_uapsta.bin`/`sd8797_uapsta.bin`) + `regulatory.db`,
  - `wpa_supplicant`, `i2c-tools`.
- Touch‑first UI (patrz niżej).

## Interfejs dotykowy (touch-first) — do wyboru/testu
- **Phosh** (mobilny shell GNOME, wlroots/GLES2) — najlepszy na tablet 1080p; wbudowana klawiatura ekranowa (squeekboard). **Rekomendacja na start.**
- Alternatywa: GNOME (tryb dotykowy) + `onboard`/`squeekboard`.
- Minimalnie: lekki kiosk/tablet shell (jak `rt-shell` na RT — Wayland/wlroots).
Wymogi: Wayland + GLES2 na `grate`, klawiatura ekranowa (Type Cover martwy), poprawna rozdzielczość 1080p i orientacja.

## Znane poprawki sprzętowe (MUSZĄ być zastosowane)
1. **Golden DTB** — użyj `resources/surface2-revival/boot/tegra114-microsoft-surface-2.dtb` (22487 B, 5 poprawek: panel `reset-gpios` active‑high; usunięty storm IRQ96 z `tps65090`; `regulator-always-on` dla dcdc3/regen1/regen2/usb3/wifi; HDMI enable + ddc + ldo4). **NIE** używaj DTB open‑rt z 2024‑09‑30 (czarny ekran po ~1 s) ani surowego z boot chain (2022). Generator: `resources/surface2-revival/scripts/build_golden_dtb.py`.
2. **wpa_supplicant:** zamaskować domyślny Ubuntu, własny `surface-wifi.service` `Type=simple`, `Restart=always`, pętla watchdog w foreground (szczegóły: surface2-revival README, Fix 4). WiFi power save off: `iw dev mlan0 set power_save off`.
3. **micro‑HDMI** (jeśli używany): kalibracja PHY TMDS (`resources/surface2-revival/appliance/surface-hdmi-phy.py`).
4. **Fast reboot / watchdog:** `RebootWatchdogSec=5s`, `fast-reboot` (surface2-revival).

## Zasoby (wszystko lokalnie w /home/user/surface2-linux/resources/, chyba że URL)
- **Boot chain + kernel:** `resources/boot-chain/surface-2-rpi-bookworm-bootfiles.zip` — `boot.efi` (5.17, 7.36 MB), `test.efi`, `efi/boot/bootarm.efi`, `efi/microsoft/boot/bcd`, `cmdline.txt`, DTB (2022 — użyj golden zamiast tego).
- **Golden DTB + skrypty + appliance:** `resources/surface2-revival/` (build-usb-installer.sh, build_lean_initrd.py, auto-install.sh, appliance/, unlock-usb/ już wykorzystane w Phase 1).
- **Bootstrap z open-rt (wzorzec wyciągania modułów/firmware):** `resources/surface-2-arch-linux/build.sh` (sidchintamaneni).
- **Mirror Open-RT** `https://files.open-rt.party/Linux/Distro/`:
  - `archlinux-surface2.img.xz` (269 MB) — gotowy Arch ARM dla Surface 2 (źródło modułów/firmware 5.17),
  - `rpi-bookworm-bootable-usb-winpe-installer-surface2.img.xz` (3.7 GB) — WinPE installer + RPi OS (moduły/firmware),
  - `ubuntu-22.04-surface.img.xz`, `debian-12.5.0-armhf-srt.img.xz`, `surface-2-debian-usb-bootfiles.zip`, `surface2-rpi-bookworm-preboot-emmc.zip`.
- **DTB (różne warianty):** `resources/kernel/*.dtb` (w tym mainline `-0b`/`-13`).
- **Fallback boot (NIEAKTYWNY — nie używać):** `resources/fusee/` (fusee-tools T114) + `resources/uboot/` (U-Boot surface-2). Ścieżka U-Boot/RCM utknęła na `nvflash` — porzucona na rzecz EFI‑stub.
- **Recovery Windows RT (gdyby trzeba cofnąć):** `/home/user/surfacert/Surface2_BMR_60.2.19.0.zip`.

## Walidacja (kryteria sukcesu)
1. Boot z USB (Vol‑Down+Power, ew. przez hub) → kernel 5.17 wstaje, **ekran 1080p się zapala** (dowód poprawnego golden DTB).
2. Instalacja na eMMC → reboot **do eMMC bez USB**.
3. **WiFi `mlan0`** łączy się z siecią.
4. **Dotyk** działa (maXTouch) + klawiatura ekranowa.
5. **Touch‑first UI** startuje (Phosh/alternatywa), GPU grate renderuje.

## Odniesienia
- surface2-revival README: `resources/surface2-revival/README.md` (pełny przepis, 5 fixów, appliance, partycje, boot chain).
- sidchintamaneni README/build.sh: `resources/surface-2-arch-linux/`.
- U-Boot surface-2 (fallback): https://docs.u-boot.org/en/latest/board/microsoft/surface-2.html
- Open-RT: https://open-rt.gitbook.io/open-surfacert/
- Pełny stan projektu: `/home/user/surface2-linux/STATUS.md`, `boot-method.md`, `hardware.md`.
