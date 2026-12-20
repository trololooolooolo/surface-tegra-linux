#!/bin/bash
cd $HOME/surfacert
ISO=ubuntu-24.04.5.1-desktop-amd64.iso
SUM=4da4a0c9035da8e68a59a838674f403f0a54472c78a83b4fb7f78d03588f85a7
echo "=== pobieram $ISO $(date) ==="
curl -L -C - -o "$ISO" "https://releases.ubuntu.com/24.04/$ISO"
echo "=== weryfikacja sha256 ==="
echo "$SUM  $ISO" | sha256sum -c - && echo ">>> ISO OK" || echo ">>> ISO USZKODZONE"
ls -lh "$ISO"
echo "=== koniec $(date) ==="
