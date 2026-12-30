#!/usr/bin/env bash
# prepare-live.sh — prepares a fresh "Try Ubuntu" session (live USB) so that
# Claude can log in over SSH and carry on (writing the card, APX, booting the Surface RT).
#
# USAGE after restarting live Ubuntu:
#   1. "Try Ubuntu", connect to the network (should be 192.168.x.x), insert the SanDisk card.
#   2. Terminal (Ctrl+Alt+T):
#        bash prepare-live.sh
#      (or paste the entire contents of this file into the terminal)
#   3. Give Claude the IP address from the last line.
#
# The script is idempotent — it can be run many times without harm.
#
# NOTE: on a USB stick with PERSISTENT storage (persistence), it's enough to run this
# script JUST ONCE — the SSH key, installed packages and configuration will be
# remembered across restarts. See PERSISTENT-USB-README.md.
set -e

echo "==> [1/4] openssh-server"
sudo apt-get update -qq || true
sudo DEBIAN_FRONTEND=noninteractive apt-get install -y -qq openssh-server

echo "==> [2/4] Claude's public key"
mkdir -p ~/.ssh && chmod 700 ~/.ssh
KEY='ssh-ed25519 AAAA...YOUR-PUBLIC-KEY... you@host'   # put your own public key here
grep -qF "$KEY" ~/.ssh/authorized_keys 2>/dev/null || echo "$KEY" >> ~/.ssh/authorized_keys
chmod 600 ~/.ssh/authorized_keys

echo "==> [3/4] start sshd"
sudo systemctl enable --now ssh 2>/dev/null || sudo systemctl start ssh

echo "==> [4/4] card tools (f3, gddrescue) and reader state"
sudo DEBIAN_FRONTEND=noninteractive apt-get install -y -qq f3 gddrescue 2>/dev/null || true
# reset the internal Realtek reader (it can be unstable with UHS cards)
sudo modprobe -r rtsx_pci_sdmmc 2>/dev/null || true
sleep 2
sudo modprobe rtsx_pci_sdmmc 2>/dev/null || true
sleep 2

echo
echo "================ DONE ================"
echo "Cards/blocks:"
lsblk -o NAME,SIZE,TYPE,FSTYPE,LABEL | grep -viE 'loop|nvme' || true
echo
echo "==> GIVE CLAUDE THIS IP (user: ubuntu):"
hostname -I
echo "========================================"
