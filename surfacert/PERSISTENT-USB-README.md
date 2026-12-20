# Pendrive z trwałą pamięcią (persistence) — Ubuntu 26.04.1 LTS

Cel: live USB, który **pamięta ustawienia między restartami** (klucz SSH, pakiety,
konfigurację), żeby nie trzeba było za każdym razem od zera puszczać `prepare-live.sh`.
Opcjonalnie szybszy start przez wczytanie systemu do RAM-u (`toram`).

Dziś najnowsze stabilne wydanie to **Ubuntu 26.04.1 LTS „Resolute Raccoon"** — i to
polecam (nowszy kernel = lepsza obsługa czytników kart niż na 24.04, wsparcie do 2031).

---

## Co pobrać (na laptopie z Windows)

1. **ISO Ubuntu 26.04.1 LTS Desktop (amd64)** — https://ubuntu.com/download/desktop
   (plik ~6 GB, nazwa typu `ubuntu-26.04.1-desktop-amd64.iso`)
2. **Rufus** (wersja portable, nic nie instaluje) — https://rufus.ie

Pendrive: **min. 16 GB, polecam 32 GB** (trwała pamięć zjada miejsce).
UWAGA: cała zawartość pendrive'a zostanie **skasowana**.

---

## Wariant A — Rufus + partycja trwała  (najszybszy do zrobienia, POLECANY)

1. Włóż pendrive, uruchom Rufus.
2. **Device** = Twój pendrive (upewnij się, że to właściwy!).
3. **Boot selection** → `SELECT` → wskaż pobrane ISO Ubuntu.
4. Pojawi się suwak **„Persistent partition size"** → ustaw np. **8–16 GB**
   (to miejsce na zapamiętane zmiany; reszta pójdzie na system).
5. Partition scheme: **GPT**, Target system: **UEFI** (dla tego laptopa OK).
6. `START`. Rufus zapyta o tryb zapisu:
   - wybierz **„Write in ISO Image mode"** — ⚠️ trwała pamięć działa TYLKO w tym trybie,
     w „DD mode" suwak persistence nie zadziała.
7. Poczekaj do końca, wyjmij, włóż do docelowego laptopa, zabootuj z USB.
8. W menu GRUB wybierz **„Try or Install Ubuntu"** → **„Try Ubuntu"**.
   Od teraz zmiany (klucz SSH, pakiety) **zostają** po restarcie.

> Jeśli persistence na najnowszym Ubuntu nie chce zapisywać (zdarza się z casper),
> przejdź do Wariantu B — jest najpewniejszy.

---

## Wariant B — Pełna instalacja na pendrive  (najbardziej niezawodny + najszybszy w działaniu)

To nie jest „live" — to normalny Ubuntu zainstalowany NA pendrive. Pamięta wszystko
w 100%, działa szybciej (ext4 zamiast squashfs), przeżywa aktualizacje.
Potrzebne 2 pendrive'y: jeden z instalatorem (zrób Rufusem jak wyżej, bez persistence),
drugi jako cel instalacji (≥16 GB).

1. Zabootuj z pendrive'a-instalatora → **„Try Ubuntu"** (albo od razu „Install").
2. Uruchom instalator, a gdy zapyta o dysk — **wskaż drugi pendrive**
   (sprawdź rozmiar/nazwę, żeby NIE trafić w dysk laptopa!).
3. „Erase disk and install Ubuntu" na tym pendrive. Dokończ instalację, restart,
   wyjmij instalator, bootuj z docelowego pendrive'a.
4. Raz ustawiasz konto `ubuntu`, raz puszczasz `prepare-live.sh` — i gotowe na zawsze.

---

## Szybciej: start z RAM-u (`toram`) — opcjonalnie

Laptop ma dość RAM-u (sprawdzone ~15 GB), więc można wczytać cały system do pamięci:
czytnik/USB jest wtedy wolny i system jest bardzo responsywny.

W menu GRUB przy „Try or Install Ubuntu" naciśnij **`e`**, znajdź linię zaczynającą się
od `linux ...`, dopisz na jej końcu spację i **`toram`**, potem **Ctrl+X** żeby zabootować.

> `toram` + persistence (Wariant A): zwykle działa, ale gdyby zmiany przestały się
> zapisywać — zrezygnuj z `toram`. W Wariancie B `toram` jest zbędny.

---

## Po zabootowaniu (robisz RAZ przy trwałej pamięci)

1. Podłącz sieć (ma być `192.168.x.x`).
2. Terminal (Ctrl+Alt+T):
   ```
   bash prepare-live.sh
   ```
   (skopiuj `prepare-live.sh` na pendrive, albo wklej jego treść do terminala)
3. Podaj mi adres IP z ostatniej linii (user: `ubuntu`).

Przy trwałej pamięci klucz SSH hosta też zostaje ten sam, więc znika błąd
„REMOTE HOST IDENTIFICATION HAS CHANGED" przy kolejnych wejściach.

---

## Którą opcję wybrać

- **Masz 5 minut i jeden pendrive** → Wariant A (Rufus + persistence).
- **Chcesz mieć spokój raz na zawsze / A nie zapisuje** → Wariant B (pełna instalacja).
- Do tempa pracy przy karcie i tak kluczowa jest **dobra karta SD** — to wciąż nasz
  jedyny realny bloker. Trwały pendrive tylko oszczędza nam powtarzania konfiguracji.
