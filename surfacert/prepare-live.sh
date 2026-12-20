#!/usr/bin/env bash
# prepare-live.sh — przygotowuje świeżą sesję "Try Ubuntu" (live USB) tak,
# żeby Claude mógł wejść przez SSH i prowadzić dalej (nagrywanie karty, APX, boot Surface RT).
#
# UŻYCIE po restarcie live Ubuntu:
#   1. "Try Ubuntu", podłącz sieć (ma być 192.168.x.x), włóż kartę SanDisk.
#   2. Terminal (Ctrl+Alt+T):
#        bash prepare-live.sh
#      (albo wklej całą treść tego pliku do terminala)
#   3. Podaj Claude adres IP z ostatniej linii.
#
# Skrypt jest idempotentny — można go odpalić wielokrotnie bez szkody.
#
# UWAGA: na pendrive z TRWAŁĄ PAMIĘCIĄ (persistence) wystarczy odpalić ten
# skrypt JEDEN RAZ — klucz SSH, zainstalowane pakiety i konfiguracja zostaną
# zapamiętane między restartami. Patrz PERSISTENT-USB-README.md.
set -e

echo "==> [1/4] openssh-server"
sudo apt-get update -qq || true
sudo DEBIAN_FRONTEND=noninteractive apt-get install -y -qq openssh-server

echo "==> [2/4] klucz publiczny Claude"
mkdir -p ~/.ssh && chmod 700 ~/.ssh
KEY='ssh-ed25519 AAAA...YOUR-PUBLIC-KEY... you@host'
grep -qF "$KEY" ~/.ssh/authorized_keys 2>/dev/null || echo "$KEY" >> ~/.ssh/authorized_keys
chmod 600 ~/.ssh/authorized_keys

echo "==> [3/4] start sshd"
sudo systemctl enable --now ssh 2>/dev/null || sudo systemctl start ssh

echo "==> [4/4] narzędzia do kart (f3, gddrescue) i stan czytnika"
sudo DEBIAN_FRONTEND=noninteractive apt-get install -y -qq f3 gddrescue 2>/dev/null || true
# reset wewnętrznego czytnika Realtek (bywa niestabilny z kartami UHS)
sudo modprobe -r rtsx_pci_sdmmc 2>/dev/null || true
sleep 2
sudo modprobe rtsx_pci_sdmmc 2>/dev/null || true
sleep 2

echo
echo "================ GOTOWE ================"
echo "Karty/bloki:"
lsblk -o NAME,SIZE,TYPE,FSTYPE,LABEL | grep -viE 'loop|nvme' || true
echo
echo "==> PODAJ CLAUDE TEN IP (user: ubuntu):"
hostname -I
echo "========================================"
