# WSL2 SSH — exposing the laptop to Claude (Surface RT steps 3-4)

Goal: Claude (from the VM `vm.lan`) logs in over SSH to WSL2 on the laptop and runs
fusee-launcher + nvflash + U-Boot from there. The laptop has good USB; the PVE host has poor USB.

---

## 1. In WSL2 (Ubuntu) — SSH server + Claude's key

Paste in the WSL terminal:

```bash
sudo apt update && sudo apt install -y openssh-server
mkdir -p ~/.ssh && chmod 700 ~/.ssh
echo 'ssh-ed25519 AAAA...YOUR-PUBLIC-KEY... you@host' >> ~/.ssh/authorized_keys
chmod 600 ~/.ssh/authorized_keys
sudo service ssh start
whoami ; hostname -I
```

Note down: the **user** (`whoami`) and the **WSL IP** (`hostname -I`).

---

## 2. Exposing WSL on the LAN

WSL2 is behind Windows NAT by default. Choose one option:

### A) Windows 11 — mirrored mode (simplest)
Create `C:\Users\<You>\.wslconfig`:
```
[wsl2]
networkingMode=mirrored
```
PowerShell:
```
wsl --shutdown
```
Open WSL again and `sudo service ssh start`.
WSL now has the same IP as the laptop on the LAN → I connect to `laptop_IP:22`.

### B) Win10/11 — port-proxy (PowerShell as ADMIN)
```
netsh interface portproxy add v4tov4 listenport=2222 listenaddress=0.0.0.0 connectport=22 connectaddress=<WSL_IP_from_hostname_-I>
netsh advfirewall firewall add rule name="WSL SSH" dir=in action=allow protocol=TCP localport=2222
```
I connect to `laptop_IP:2222`.

---

## 3. Hand to Claude
- **the laptop's LAN IP** (from Windows: `ipconfig`, the address on the 192.168.x.x network)
- the WSL **user**
- the **port** (22 for A, 2222 for B)

Claude will check connectivity from the VM and log in.

---

### ✅ Configured 2026-12-13
- Connection: `ssh user@wsl.lan` (port 22), distro `Ubuntu-24.04`, mirrored mode
- sshd: keys only (`/etc/ssh/sshd_config.d/10-keys-only.conf`), no root
- Hyper-V firewall: rule `WSL-SSH-22` (TCP 22 inbound)
- passwordless sudo for `user`: `/etc/sudoers.d/90-user-nopasswd`
- On the VM, the alias `ssh wsl-surface` (key `~/.ssh/id_surface`)
- WSL shuts down without an open session → you must keep a WSL window open or run a keep-alive:
  `Start-Process wsl.exe -ArgumentList '-d','Ubuntu-24.04','--exec','sleep','infinity' -WindowStyle Hidden`

---

## 4. usbipd — attaching the Surface (APX) to WSL  *(after Claude logs in)*

On Windows (once):
```
winget install usbipd
```
Surface in RCM → A-A cable to the laptop → PowerShell as ADMIN:
```
usbipd list                      # find VID:PID 0955:7130, note the BUSID
usbipd bind --busid <BUSID>      # once, requires admin
usbipd attach --wsl --busid <BUSID> --auto-attach
```
`--auto-attach` reattaches the device by itself when the payload re-enumerates it
(this was a problem on Proxmox — solved here).

Then in WSL `lsusb | grep 0955` must show APX — and Claude takes over:
dependencies (i386 libs, pyusb), clone of `tegra30_debrick`, payload → `nvflash --getbct`,
and finally U-Boot `--go` (U-Boot is run from RAM, nothing is written permanently).

---

## Claude's public key (in case it needs to be added again)
```
ssh-ed25519 AAAA...YOUR-PUBLIC-KEY... you@host
```
