# build/ — Ubuntu armhf z Phosh na Surface 2 (installer USB → eMMC)

Realizacja `../task-fable-build.md`. Wszystko tutaj działa lokalnie na VM; **żaden skrypt nie dotyka fizycznego urządzenia ani nośnika** — wynikiem jest katalog `out/media/`, którego zawartość kopiuje się na pendrive FAT32.

## Etapy

| Skrypt | Co robi | Root |
|---|---|---|
| `01-debootstrap.sh` | bazowy rootfs armhf (`SUITE=resolute` = 26.04; fallback `SUITE=noble`) | tak |
| `02-extract-kernel-payload.sh` | moduły `5.17.0-rc4-next-20220217-g21d89a4d51a7` + firmware Marvell z obrazu Open-RT (bez montowania) → `kernel-payload/` | nie |
| `03-packages.sh` | Phosh (`phosh-core`), NetworkManager, SSH, narzędzia — przez `systemd-nspawn` + qemu-user | tak |
| `04-configure.sh` | moduły/firmware do rootfs, `overlay/`, użytkownik, usługi | tak |
| `05-build-initrd.sh` | initrd instalatora (`out/initrd`, limit 50 MB) | tak (czyta rootfs) |
| `06-assemble-media.sh` | `out/media/` = boot chain + initrd + `surface2-rootfs.tar.gz` | tak (czyta rootfs) |

Zależności hosta: `debootstrap qemu-user-static binfmt-support systemd-container mtools ntfs-3g`.
Wejścia: `../downloads/rpi-winpe-surface2.img.xz`, `../downloads/surface-2-debian-usb-bootfiles.zip`, `../resources/boot-chain/*.zip`, `../resources/surface2-revival/`.

## Dwa kernele — dlaczego

Ustalone z `IKCONFIG` obu obrazów (`kver.py` je rozpakowuje):

| | `boot.efi` rc4 (bootfiles RPi, 7 356 928 B) | `boot.efi` rc3 (Debian USB, 7 508 480 B) |
|---|---|---|
| wersja | `5.17.0-rc4-next-20220217-g21d89a4d51a7` | `5.17.0-rc3-next-20220207` |
| ładowanie initrd (`initrd=`) | **nie** (`EFI_GENERIC_STUB_INITRD_CMDLINE_LOADER` wyłączone) | **tak** |
| moduł `mwifiex_sdio` (=m w obu) | **mamy** (z obrazu RPi Open-RT) | brak pasującego modułu |

Dlatego: **pendrive startuje z rc3 + initrd** (instalator), a **na eMMC trafia rc4** z pasującymi modułami WiFi. System na eMMC nie potrzebuje initrd. Reszta sterowników (ekran DSI, dotyk, eMMC/SD, USB, ext4/vfat, USB-Ethernet AX88179/CDC) jest wbudowana w oba kernele.

Kernel nie ma m.in. `MEMCG`, `BPF_SYSCALL`, `AUTOFS_FS`, `FUSE_FS`, `FANOTIFY`, `TUN`, `UHID`, `HID_MULTITOUCH` — stąd zamaskowane jednostki binfmt/fuse i brak gvfs-fuse.

## USB pod Linuksem

Kernel 5.17 nie widzi zewnętrznego portu USB, dopóki nie zostanie wykonane przełączenie padów (XUSB_PADCTL → USB1 EHCI). `installer/usb-handoff.sh` to funkcje wyjęte dosłownie z `surface2-revival/scripts/build_lean_initrd.py` (sprawdzone tam na rc3 + golden DTB). Firmware UEFI czyta pendrive samodzielnie, więc kernel i initrd ładują się zawsze; hack jest potrzebny dopiero, by `/init` znalazł archiwum systemu. **Fallback:** `/init` najpierw sprawdza kartę microSD (`mmcblk1`), którą kernel widzi bez hacków — wystarczy skopiować tę samą zawartość także na kartę.

## Nośnik instalacyjny (`out/media/`)

```
efi/ test.efi boot.efi(rc3) initrd cmdline.txt tegra114-…dtb(golden)   ← to bootuje firmware
esp/                    ← zawartość przyszłej partycji EFI na eMMC (rc4 + golden DTB)
alt/                    ← boot-rc3.efi, dtb-openrt2022.dtb, dtb-openrt2024.dtb
install.conf            ← KERNEL= / DTB= / COUNTDOWN=
cmdline-emmc.txt        ← cmdline zainstalowanego systemu
wifi.txt                ← opcjonalnie: SSID= / PSK=  (wzór: wifi.txt.example)
authorized_keys         ← opcjonalnie: dodatkowe klucze SSH
surface2-rootfs.tar.gz (+ .sha256)
```

Pendrive: FAT32, tablica MBR. Boot: Volume-DOWN + Power (ew. przez hub USB). Instalator sprawdza sumę archiwum, pokazuje odliczanie (przerwanie = przytrzymać Power), kasuje eMMC (GPT: 256 MB ESP + reszta ext4), instaluje, zapisuje `install.log` na nośniku i restartuje.

## Zainstalowany system

- użytkownik `surface`, hasło/PIN ekranu blokady `1234` (zmienić: `passwd`), `sudo` bez hasła; SSH tylko kluczem (`~/.ssh/id_surface.pub` wgrany dla `surface` i `root`).
- UI: Phosh (`phosh.service`), klawiatura ekranowa z pakietu OSK Phosh.
- WiFi przez NetworkManager (power save off, bez losowania MAC). Świadome odstępstwo od „Fix 4" z surface2-revival: tam `wpa_supplicant` był uruchamiany własnym skryptem, tu NM potrzebuje systemowej usługi D-Bus `wpa_supplicant`, więc nie jest maskowana.
- `surface-touch-init.service` (zasilanie/reset maXTouch przez GPIO) — z surface2-revival; `surface-panel-reset.py`, `surface-hdmi-phy.py`, `fast-reboot` zainstalowane, nieaktywne.
- `surface2-diag` — raport sprzętowy do pierwszego uruchomienia.

## Niezweryfikowane na sprzęcie

Nic z tego nie było jeszcze uruchomione na tablecie. Główne ryzyka: (1) golden DTB był sprawdzany przez autora z rc3, nie z rc4 — stąd `alt/` i `install.conf`; (2) GPU: Mesa w Ubuntu nie ma sterownika GR3D Tegra 4 (grate to osobny fork), więc Phosh pójdzie na renderowaniu programowym (llvmpipe) — może być wolno; (3) systemd 259 z 26.04 na kernelu 5.17 bez MEMCG/BPF.

## Wariant monolityczny (05b)

Linux 5.17 nie widzi zewnętrznego portu USB (handoff z surface2-revival nie działa — `PORTSC1=0x1000`), więc pendrive czyta tylko UEFI. `05b-build-mono-initrd.sh` (po `05` i `06`, przez `sudo`) buduje `out/mono/initrd`: narzędzia + `/init` + `/payload/` z odchudzonym `surface2-rootfs.tar.xz`, `esp/`, `alt/`, `install.conf`, `cmdline-emmc.txt` (opcjonalnie `build/wifi.txt`). Plik zastępuje `initrd` na pendrive; `cmdline.txt` bez zmian. Limit: EFI-stub ARM ładuje initrd poniżej kernel+512 MB, skrypt odrzuca obraz ≥ 420 MiB. Rozpakowuje prawdziwy `xz` (`installer/xz/`), bo busybox nie obsługuje filtra ARM ani słownika 192 MiB. `REPACK=1` wymusza ponowne spakowanie rootfs.
