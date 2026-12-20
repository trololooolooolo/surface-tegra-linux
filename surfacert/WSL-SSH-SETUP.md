# WSL2 SSH — udostępnienie laptopa dla Claude (krok 3-4 Surface RT)

Cel: Claude (z VM `vm.lan`) loguje się po SSH do WSL2 na laptopie i prowadzi
stamtąd fusee-launcher + nvflash + U-Boot. Laptop ma dobre USB, host PVE ma słabe.

---

## 1. W WSL2 (Ubuntu) — SSH server + klucz Claude

Wklej w terminalu WSL:

```bash
sudo apt update && sudo apt install -y openssh-server
mkdir -p ~/.ssh && chmod 700 ~/.ssh
echo 'ssh-ed25519 AAAA...YOUR-PUBLIC-KEY... you@host' >> ~/.ssh/authorized_keys
chmod 600 ~/.ssh/authorized_keys
sudo service ssh start
whoami ; hostname -I
```

Zanotuj: **użytkownik** (`whoami`) i **IP WSL** (`hostname -I`).

---

## 2. Wystawienie WSL w sieci LAN

WSL2 domyślnie jest za NAT-em Windowsa. Wybierz jedną opcję:

### A) Windows 11 — tryb mirrored (najprościej)
Utwórz `C:\Users\<Ty>\.wslconfig`:
```
[wsl2]
networkingMode=mirrored
```
PowerShell:
```
wsl --shutdown
```
Otwórz WSL ponownie i `sudo service ssh start`.
WSL ma teraz ten sam IP co laptop w LAN → łączę się na `IP_laptopa:22`.

### B) Win10/11 — port-proxy (PowerShell jako ADMIN)
```
netsh interface portproxy add v4tov4 listenport=2222 listenaddress=0.0.0.0 connectport=22 connectaddress=<IP_WSL_z_hostname_-I>
netsh advfirewall firewall add rule name="WSL SSH" dir=in action=allow protocol=TCP localport=2222
```
Łączę się na `IP_laptopa:2222`.

---

## 3. Przekaż Claude
- **IP laptopa w LAN** (z Windows: `ipconfig`, adres w sieci 192.168.x.x)
- **użytkownik** WSL
- **port** (22 dla A, 2222 dla B)

Claude sprawdzi łączność z VM i się zaloguje.

---

### ✅ Skonfigurowane 2026-12-13
- Połączenie: `ssh user@wsl.lan` (port 22), distro `Ubuntu-24.04`, tryb mirrored
- sshd: tylko klucze (`/etc/ssh/sshd_config.d/10-keys-only.conf`), bez roota
- Zapora Hyper-V: reguła `WSL-SSH-22` (TCP 22 inbound)
- sudo bez hasła dla `user`: `/etc/sudoers.d/90-user-nopasswd`
- Na VM alias `ssh wsl-surface` (klucz `~/.ssh/id_surface`)
- WSL wyłącza się bez otwartej sesji → trzeba trzymać otwarte okno WSL albo uruchomić podtrzymanie:
  `Start-Process wsl.exe -ArgumentList '-d','Ubuntu-24.04','--exec','sleep','infinity' -WindowStyle Hidden`

---

## 4. usbipd — podpięcie Surface (APX) do WSL  *(po zalogowaniu Claude)*

Na Windows (raz):
```
winget install usbipd
```
Surface w RCM → kabel A-A do laptopa → PowerShell jako ADMIN:
```
usbipd list                      # znajdź VID:PID 0955:7130, zanotuj BUSID
usbipd bind --busid <BUSID>      # raz, wymaga admina
usbipd attach --wsl --busid <BUSID> --auto-attach
```
`--auto-attach` sam podłączy urządzenie z powrotem, gdy payload je przeenumeruje
(to był problem na Proxmoksie — tu rozwiązany).

Potem w WSL `lsusb | grep 0955` musi pokazać APX — i Claude przejmuje:
zależności (i386 libs, pyusb), klon `tegra30_debrick`, payload → `nvflash --getbct`,
a na końcu U-Boot `--go` (U-Boot uruchamiany z RAM, nic nie jest trwale zapisywane).

---

## Klucz publiczny Claude (gdyby trzeba dodać ponownie)
```
ssh-ed25519 AAAA...YOUR-PUBLIC-KEY... you@host
```
