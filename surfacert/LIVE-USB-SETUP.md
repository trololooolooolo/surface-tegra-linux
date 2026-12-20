# RANO: Ubuntu Live USB → dokończenie Surface RT (krok 3-4)

Wszystko przygotowane na VM. Twoja robota rano = flash + boot + jedna wklejka. Reszta po SSH.

## Co już gotowe (na VM, nic nie musisz robić)
- ✅ Karta SD nagrana (jądro + rootfs + mwifiex)
- ✅ ISO Ubuntu pobrane i zweryfikowane: `~/surfacert/ubuntu-24.04.5.1-desktop-amd64.iso`
- ✅ U-Boot zbudowany z **poprawnym** devicetree Open RT: `~/surfacert/build/u-boot/u-boot-dtb-tegra.bin`
- ✅ Płyta startowa Linuksa, exploit, nvflash — gotowe do odpalenia natywnie

Dlaczego live USB, nie WSL: usbip (WSL) NIE przenosi exploita fusée. Natywny Linux na
laptopie = stabilne USB + działający exploit + nvflash.

---

## 1. Zrób pendrive z Ubuntu (Windows, Rufus) — można dziś wieczorem
ISO masz na VM. Pobierz je na laptop (jedno z):
- w przeglądarce: https://releases.ubuntu.com/24.04/ubuntu-24.04.5.1-desktop-amd64.iso
  (SHA256: `4da4a0c9035da8e68a59a838674f403f0a54472c78a83b4fb7f78d03588f85a7`)
- albo scp z VM: `scp user@vm.lan:$HOME/surfacert/ubuntu-24.04.5.1-desktop-amd64.iso .`

Nagraj **Rufus‑em na ZAPASOWY pendrive ≥8 GB** (NIE na kartę Surface!). Domyślne ustawienia.

## 2. Bootnij laptop z pendrive'a
Restart → **F12** (Dell boot menu) → wybierz pendrive (UEFI) → **„Try Ubuntu"** (NIE Install).

## 3. W live Ubuntu: sieć + SSH (jedna wklejka)
- Podłącz sieć: kabel LAN / stacja dokująca (auto) albo Wi‑Fi (ikona u góry). Ma być sieć 192.168.x.x.
- Terminal (Ctrl+Alt+T), wklej:
```bash
sudo apt update && sudo apt install -y openssh-server
mkdir -p ~/.ssh && chmod 700 ~/.ssh
echo 'ssh-ed25519 AAAA...YOUR-PUBLIC-KEY... you@host' >> ~/.ssh/authorized_keys
chmod 600 ~/.ssh/authorized_keys
sudo systemctl start ssh
echo "==> PODAJ CLAUDE TEN IP:"; hostname -I
```
Podaj mi **IP** (z ostatniej linii) i **użytkownika** (zwykle `ubuntu`).

## 4. Surface (potem ja przejmuję przez SSH)
1. Karta (nagrana) w Surface.
2. RCM: wyłącz całkowicie (Power ~10 s) → trzymaj **Vol‑Up** + wciśnij **Power** → czarny ekran.
3. Kabel A‑A **bezpośrednio w port USB laptopa — NIE przez stację dokującą** (dok migotał).
4. Napisz „gotowe".

Wtedy ja (po SSH): skopiuję u-boot z VM, sklonuję narzędzia, zainstaluję i386+pyusb,
i odpalę: `fusee-launcher` → `nvflash --getbct` → `nvflash_patched --setbct ... --bl u-boot-dtb-tegra.bin --go`.
U‑Boot ruszy z RAM (nic trwale nie zapisywane), wczyta jądro z karty → **Linux bootuje**.

---
Mój klucz publiczny (gdyby trzeba dodać ręcznie):
`ssh-ed25519 AAAA...YOUR-PUBLIC-KEY... you@host`
