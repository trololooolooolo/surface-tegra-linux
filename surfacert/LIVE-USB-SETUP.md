# MORNING: Ubuntu Live USB → finishing Surface RT (steps 3-4)

Everything is prepared on the VM. Your job in the morning = flash + boot + one paste. The rest over SSH.

## What is already done (on the VM, nothing for you to do)
- ✅ SD card written (kernel + rootfs + mwifiex)
- ✅ Ubuntu ISO downloaded and verified: `~/surfacert/ubuntu-24.04.5.1-desktop-amd64.iso`
- ✅ U-Boot built with the **correct** Open RT devicetree: `~/surfacert/build/u-boot/u-boot-dtb-tegra.bin`
- ✅ Linux boot media, exploit, nvflash — ready to run natively

Why a live USB, not WSL: usbip (WSL) does NOT carry the fusée exploit across. Native Linux on
the laptop = stable USB + a working exploit + nvflash.

---

## 1. Make an Ubuntu USB stick (Windows, Rufus) — can be done tonight
The ISO is on the VM. Download it to the laptop (one of):
- in a browser: https://releases.ubuntu.com/24.04/ubuntu-24.04.5.1-desktop-amd64.iso
  (SHA256: `4da4a0c9035da8e68a59a838674f403f0a54472c78a83b4fb7f78d03588f85a7`)
- or scp from the VM: `scp user@vm.lan:$HOME/surfacert/ubuntu-24.04.5.1-desktop-amd64.iso .`

Write it with **Rufus to a SPARE USB stick ≥8 GB** (NOT to the Surface card!). Default settings.

## 2. Boot the laptop from the USB stick
Restart → **F12** (Dell boot menu) → choose the USB stick (UEFI) → **"Try Ubuntu"** (NOT Install).

## 3. In live Ubuntu: network + SSH (one paste)
- Connect to the network: LAN cable / docking station (automatic) or Wi‑Fi (icon at the top). The network should be 192.168.x.x.
- Terminal (Ctrl+Alt+T), paste:
```bash
sudo apt update && sudo apt install -y openssh-server
mkdir -p ~/.ssh && chmod 700 ~/.ssh
echo 'ssh-ed25519 AAAA...YOUR-PUBLIC-KEY... you@host' >> ~/.ssh/authorized_keys
chmod 600 ~/.ssh/authorized_keys
sudo systemctl start ssh
echo "==> GIVE CLAUDE THIS IP:"; hostname -I
```
Give me the **IP** (from the last line) and the **user** (usually `ubuntu`).

## 4. Surface (then I take over via SSH)
1. The card (written) in the Surface.
2. RCM: power off completely (Power ~10 s) → hold **Vol‑Up** + press **Power** → black screen.
3. An A‑A cable **directly into the laptop's USB port — NOT through the docking station** (the dock flickered).
4. Write "done".

Then I (over SSH): copy u-boot from the VM, clone the tools, install i386+pyusb,
and run: `fusee-launcher` → `nvflash --getbct` → `nvflash_patched --setbct ... --bl u-boot-dtb-tegra.bin --go`.
U‑Boot starts from RAM (nothing written permanently), loads the kernel from the card → **Linux boots**.

---
My public key (in case it needs to be added manually):
`ssh-ed25519 AAAA...YOUR-PUBLIC-KEY... you@host`
