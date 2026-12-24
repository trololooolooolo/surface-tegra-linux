# Linux na Microsoft Surface RT: notatki z dwóch filmów (dla agenta konsolowego)

> **Źródła**
> 1. *Installing Linux on a Surface RT*, kanał Michael MJD, ok. 23:25, https://youtu.be/4HcYghFEGOE → **Raspberry Pi OS (32-bit)**
> 2. *From E-Waste to Linux: Reviving the Microsoft Surface RT*, kanał DevWithZachary, ok. 23:46, https://youtu.be/UbpHdumMVPQ → **postmarketOS (edge, XFCE4)**
>
> To jest uporządkowane streszczenie techniczne zrobione z automatycznych napisów (ASR), a nie zapis słowo w słowo. Znaczniki `[mm:ss]` wskazują miejsca w filmach. Część poleceń w napisach była przekręcona. Zaznaczono je jako **[DO WERYFIKACJI]** i trzeba je sprawdzić w podlinkowanych poradnikach, zanim się je uruchomi.

---

## 0. Kontekst sprzętowy (wspólny dla obu filmów)

| Parametr | Wartość |
|---|---|
| SoC | NVIDIA Tegra 3, 4 rdzenie, 1,3 GHz, ARMv7 (**32-bit**) |
| RAM | 2 GB |
| Pamięć | eMMC 32 GB lub 64 GB, gniazdo microSD |
| Złącza | USB-A, micro-HDMI, zasilanie (złącze własne), złącze klawiatury Touch/Type Cover, jack 3,5 mm |
| Bootowanie z USB | przytrzymaj **głośność w dół** i wciśnij **power**; puść, gdy pojawi się logo Surface |
| Obsługiwany system | tylko obrazy **ARM 32-bit (armhf/armv7)** |

**Co nie działa pod Linuksem (oba filmy):** akceleracja 3D/GPU, sprzętowe dekodowanie wideo, Bluetooth i kamera (wg strony funkcji Open Surface RT, film 1 [11:47]). YouTube i wideo HD praktycznie nie działają. Przeglądarki działają wolno.

**Co działa:** ekran dotykowy, Wi‑Fi (po wgraniu firmware/modułów), Touch/Type Cover (klawiatura i touchpad), bateria, wyjście micro-HDMI (film 2), narzędzia CLI, SSH, htop.

---

## 1. Etap wspólny: odblokowanie Secure Boot (metoda „Tegra”)

Poradnik: https://windows-rt-devices.gitbook.io/windows/tools/tegra-jailbreak-usb

**Warunki wstępne**
- Na urządzeniu musi być **Windows RT 8 lub 8.1 bez aktualizacji wydanych po październiku 2016**, bo późniejsza poprawka blokuje exploit (film 1 [2:06–2:30]). Nie łącz urządzenia z internetem przed odblokowaniem (film 2 [6:14]).
- Jeśli system jest za nowy albo zainstalowano Windows 10, przywróć fabryczny obraz. Poradnik: https://windows-rt-devices.gitbook.io/windows/miscellaneous/bare-metal-recovery
- Przyda się hub USB z klawiaturą i myszą, bo Touch Cover nie działa w menu bootowania (film 2 [5:59]).

**Przygotowanie pendrive'a (na PC)**
1. Sformatuj pendrive jako **FAT32**.
2. Pobierz archiwum z podlinkowanego poradnika i rozpakuj **całą zawartość do katalogu głównego** pendrive'a.

**Wariant A: boot z USB (film 1 [2:37–3:49])**
1. Podłącz pendrive, przytrzymaj głośność w dół i wciśnij power. Pojawi się Windows Boot Manager.
2. Wybierz **Install Golden Keys**, potem **Accept and install**. Urządzenie zrestartuje się.
3. Ponownie uruchom z USB, wybierz **Install Yahallo**. Gdy pojawi się komunikat „please reset your device manually”, wyłącz urządzenie przytrzymując power.
4. Uruchom Windows, naciśnij `Win+R`, wpisz `msinfo32` i sprawdź, czy **Secure Boot State = Off**. Jeśli nie, powtórz kroki.

**Wariant B: z poziomu Windows, gdy boot z USB nie działa (film 2 [8:32–11:04])**
1. Na włączonym Windows RT uruchom z pendrive'a skrypt menu odblokowania **jako administrator**.
2. Wybierz opcję **1** (Install Golden Keys), potem **B** (boot z USB), potem **R** (restart). W menu rozruchowym zatwierdź instalację Golden Keys.
3. Ponownie uruchom skrypt jako administrator. Wybierz opcję **3** (Yahallo), potem **B**, potem restart, i zatwierdź instalację.
4. Wyłącz urządzenie przyciskiem power i sprawdź w `msinfo32`, że Secure Boot jest wyłączony.

> Numery opcji pochodzą z filmu 2 i mogą zależeć od wersji pakietu. **[DO WERYFIKACJI]** w aktualnym poradniku.

---

## 2. Ścieżka A: Raspberry Pi OS 32-bit (film 1)

Poradnik: https://openrt.gitbook.io/open-surfacert/surface-rt/linux/root-filesystem/distros/raspberry-pi-os
Poprawki po instalacji: https://firesphere.dev/articles/on-the-surface-its-buster

### 2.1 Przygotowanie nośnika na PC [4:03–6:52]
1. W **Raspberry Pi Imager** wybierz: Device → *No filtering*, OS → **Raspberry Pi OS (32-bit)**, Storage → pendrive. Pomiń ustawienia personalizacji.
2. Z poradnika Open Surface RT pobierz:
   - `USB Linux boot .zip`,
   - z sekcji *pre-built binaries* (najnowszy katalog `surface-rt/`; w filmie był to 2022‑02‑13) **trzy pierwsze pliki**: kernel `zImage…`, plik DTB i archiwum modułów/firmware (`srt-modules…tar.xz`).
3. Na partycji FAT pendrive'a (bootfs):
   - zmień nazwę pliku kernela na dokładnie **`zImage`** (bez rozszerzenia),
   - zastąp treść **`startup.nsh`** tekstem z ramki w poradniku. W wersji dla USB parametr root wskazuje `/dev/sda2`,
   - skopiuj wszystkie pobrane pliki do katalogu głównego tej partycji.

### 2.2 Pierwszy rozruch z USB [6:59–8:16]
- Uruchom z USB (głośność w dół + power). Dotyk działa od razu.
- Przejdź kreator pierwszego uruchomienia: użytkownik, hasło, sieć można pominąć. Na koniec zrestartuj.
- Opcjonalnie można zostać przy systemie na USB i zachować Windows na eMMC.

### 2.3 Przeniesienie systemu na wewnętrzną eMMC [8:23–10:35]
1. Uruchom **SD Card Copier** (menu → Accessories). Źródło: pendrive, cel: wewnętrzny dysk (`mmcblk0`). Zaznacz **New Partition UUIDs** i zatwierdź usunięcie danych.
2. W menedżerze plików zamontuj `bootfs` na eMMC (`mmcblk0p1`). Zostaniesz poproszony o hasło.
3. W pliku `startup.nsh` **na eMMC** zmień parametr root z `/dev/sda2` na **`/dev/mmcblk0p2`** i zapisz.
4. Wyłącz urządzenie, odłącz pendrive i uruchom system z eMMC.

### 2.4 Po instalacji [10:43–13:21]
```bash
sudo raspi-config          # Advanced Options → Expand Filesystem, potem reboot
```
- **Wi‑Fi nie zadziała, dopóki nie wgrasz modułów i firmware.** Rozpakuj archiwum `srt-modules…tar.xz` z `/boot/firmware` (zawiera katalog `lib/` z `firmware/` i `modules/`) i nadpisz nim `/lib` w głównym systemie plików. W filmie przeciąganie w menedżerze plików skończyło się błędem uprawnień, więc zrób to jako root, np.:
  ```bash
  sudo tar -xJf /boot/firmware/srt-modules*.tar.xz -C /    # [DO WERYFIKACJI] nazwa pliku i struktura katalogów w archiwum
  sudo reboot
  ```
- Potem ustaw kraj Wi‑Fi i połącz się z siecią (`raspi-config` → System Options → Wireless LAN).
- Zaktualizuj system: `sudo apt update && sudo apt full-upgrade` [16:28].

### 2.5 Poprawki opcjonalne [16:53–19:31]
- Według firesphere.dev: zainstaluj sterownik **xf86 video** (wcześniej `xserver-xorg-video-…` **[DO WERYFIKACJI]**) i skrypt włączający **prawy klik przez długie przytrzymanie** palca. Grafika działa wtedy trochę żwawiej, ale wideo nadal nie działa: VLC się zawiesza, karta YouTube się zawiesza.
- **Wskaźnik baterii pokazuje 0%:** kliknij prawym na panelu → Panel Settings → Panel Applets, usuń *Power and Battery* i dodaj **Battery Monitor**.
- Pakiety z GUI (Add/Remove Software) działają, np. gry.

### 2.6 Wydajność (film 1)
- Firefox 120, a po aktualizacji 122: działa wolno, CPU obciążone w ok. 95%. YouTube zawiesza kartę. Proste strony (np. theoldnet.com) działają dobrze.

---

## 3. Ścieżka B: postmarketOS edge + XFCE4 (film 2)

Poradniki:
- https://wiki.postmarketos.org/wiki/Microsoft_Surface_RT_(microsoft-surface-rt)
- https://www.mickaelwalter.fr/linux-on-surface-rt-nearly-full-featured-os/

### 3.1 Obraz [11:11–11:52]
- Ze strony wiki pobierz obraz dla `microsoft-surface-rt`: **stable** albo **edge**. W filmie użyto **edge + XFCE4**, ze względu na brak akceleracji GPU.
- Nagraj obraz na pendrive, np.:
  ```bash
  xzcat <obraz>.img.xz | sudo dd of=/dev/sdX bs=4M status=progress conv=fsync   # sprawdź /dev/sdX!
  ```

### 3.2 Rozruch live z USB [12:23–13:40]
- Wyłącz urządzenie, przytrzymaj głośność w dół i power, a gdy pojawi się logo Surface, puść oba przyciski.
- Na starcie tekst jest bardzo mały, a rozdzielczość błędna. Start trwa długo.
- Domyślne hasło obrazu demo: **`147147`** (wg filmu; **[DO WERYFIKACJI]** na wiki).
- Połącz się z Wi‑Fi. W obrazie live Wi‑Fi działa od razu.

### 3.3 Instalacja na eMMC przez pmbootstrap [13:40–15:34]
W napisach polecenia były przekręcone. Odtworzony przebieg:
```bash
pmbootstrap init                 # kanał: edge | vendor: microsoft | codename: surface-rt | UI: xfce4
pmbootstrap install --disk=/dev/mmcblk0   # [DO WERYFIKACJI] dokładna składnia i urządzenie docelowe wg wiki
```
- Instalacja trwa długo. eMMC 32 GB wystarcza na minimalne środowisko.
- Po instalacji uruchom system bez pendrive'a.

### 3.4 Stan po instalacji [15:41–21:15]
- Działa wyjście **micro-HDMI** z poprawną rozdzielczością (lustro ekranu).
- Zużycie RAM w spoczynku ok. **300 MB**, CPU bez obciążenia, system stabilny.
- **CLI działa dobrze**: htop, SSH, programowanie w terminalu. To zalecane zastosowanie.
- Touch Cover jako klawiatura jest używalny.
- **Wideo:** brak dekodowania sprzętowego, plik HD (np. 2,3 GB) wyświetla się z prędkością poniżej 1 kl./s. Do multimediów się nie nadaje.
- **Przeglądarka (LibreWolf):** wolno się uruchamia i ładuje strony. Proste strony tekstowe są używalne.
- Ekran dotykowy działa, ale interfejs jest wolny.
- **Bateria:** egzemplarz z filmu miał ok. 25 Wh (ok. 79% fabrycznej pojemności) i wytrzymywał kilka godzin. Brak skalowania częstotliwości CPU.
- Powinna działać każda dystrybucja **ARM 32-bit**. postmarketOS wybrano, bo ma gotową stronę wiki.

---

## 4. Porównanie i zalecenia dla agenta

| | Raspberry Pi OS (film 1) | postmarketOS (film 2) |
|---|---|---|
| Baza | Debian, armhf | Alpine, armv7 |
| Instalacja | obraz Imagera + ręczne pliki kernel/DTB/`startup.nsh`, kopia na eMMC przez SD Card Copier | gotowy obraz + `pmbootstrap install` |
| Wi‑Fi | wymaga ręcznego wgrania `srt-modules` | działa od razu |
| Menedżer pakietów | `apt` | `apk` |
| GPU / wideo | brak | brak |
| Najlepsze zastosowanie | lekki desktop, gry 2D | terminal CLI, SSH |

**Kolejność działań:**
1. Sprawdź wersję Windows RT i stan aktualizacji. W razie potrzeby przywróć fabryczny obraz.
2. Wykonaj odblokowanie Secure Boot (sekcja 1) i sprawdź, czy jest wyłączony.
3. Wybierz ścieżkę A lub B. Do pracy w konsoli zalecana jest B.
4. Przed każdym `dd` lub kopiowaniem na eMMC potwierdź urządzenie docelowe (`lsblk`).
5. Wszystkie polecenia oznaczone **[DO WERYFIKACJI]** sprawdź w podlinkowanych poradnikach.

**Pułapki:**
- Za nowy Windows RT (aktualizacje po 10.2016) blokuje exploit odblokowujący.
- Plik kernela musi nazywać się dokładnie `zImage`.
- Po przeniesieniu na eMMC trzeba zmienić root w `startup.nsh` na `/dev/mmcblk0p2`, inaczej system nie wystartuje.
- Bez `srt-modules` nie będzie Wi‑Fi w Raspberry Pi OS.
- Touch Cover nie działa w menu rozruchowym, potrzebna jest klawiatura USB.
