#!/usr/bin/env bash
#
# boot-surface-rt.sh
# ------------------
# Boots the Surface RT (Tegra30) from APX/RCM mode and checks SSH access.
#
# Run on THIS machine (the VM). Connects over SSH to the laptop that the
# Surface is physically attached to in APX mode, and fires the payload there.
#
# SAFETY:
#   0955:7130 = Tegra30 = Surface RT  -> OK, the payload may be fired
#   0955:7335 = Tegra114 = Surface 2  -> STOP! A tegra30 payload can DAMAGE the hardware.
# The script NEVER fires the payload if it sees 7335 or does not see 7130.
#
# Usage:
#   ./boot-surface-rt.sh            # full cycle: check -> fire -> SSH probe
#   ./boot-surface-rt.sh --check    # only check APX mode, fire nothing
#   ./boot-surface-rt.sh --no-probe # fire, but skip the SSH check

set -u

# --- Configuration ----------------------------------------------------------
LAPTOP="ubuntu@laptop.lan"
LAPTOP_KEY="$HOME/.ssh/id_surface"
BOOT_SCRIPT='~/surface-boot.sh'        # catch-and-fire script on the laptop
TABLET_IPS=("tablet.lan" "tablet.lan")  # WiFi(mlan0), eth0
BOOT_WAIT=25                           # seconds for the system to come up before the SSH probe

SSH="ssh -i ${LAPTOP_KEY} -o StrictHostKeyChecking=no -o ConnectTimeout=10"

# --- Colors ----------------------------------------------------------------
R='\033[0;31m'; G='\033[0;32m'; Y='\033[1;33m'; N='\033[0m'
ok()   { echo -e "${G}[OK]${N}  $*"; }
warn() { echo -e "${Y}[!!]${N}  $*"; }
die()  { echo -e "${R}[STOP]${N} $*" >&2; exit 1; }

MODE="full"
[[ "${1:-}" == "--check" ]]    && MODE="check"
[[ "${1:-}" == "--no-probe" ]] && MODE="noprobe"

# --- Step 1: APX safety check ----------------------------------------------
echo "=== Step 1: checking APX mode on the laptop (${LAPTOP}) ==="
APX=$($SSH "$LAPTOP" '
  echo "T30:$(lsusb -d 0955:7130 | wc -l)"
  echo "T114:$(lsusb -d 0955:7335 | wc -l)"
' 2>/dev/null) || die "No SSH connection to the laptop (${LAPTOP})."

N7130=$(echo "$APX" | sed -n 's/^T30://p')
N7335=$(echo "$APX" | sed -n 's/^T114://p')

if [[ "${N7335:-0}" -gt 0 ]]; then
  die "Detected 0955:7335 = SURFACE 2 (Tegra114)! NOT firing the tegra30 payload (risk of damage). Disconnect the Surface 2."
fi
if [[ "${N7130:-0}" -eq 0 ]]; then
  warn "0955:7130 not visible (Surface RT in APX). Put the Surface RT into APX mode and try again."
  exit 2
fi
ok "0955:7130 (Surface RT / Tegra30) present, 7335 absent -> safe."

if [[ "$MODE" == "check" ]]; then
  echo "(--check: check only, payload not fired)"
  exit 0
fi

# --- Step 2: firing the payload --------------------------------------------
echo
echo "=== Step 2: firing the payload (U-Boot) on the laptop ==="
$SSH "$LAPTOP" "bash $BOOT_SCRIPT 2>&1 | tail -12"
echo
ok "Payload sent. A final 'bootloader failed / NvError 0x0' = NORMAL (U-Boot took over, booting the kernel from SD)."

if [[ "$MODE" == "noprobe" ]]; then
  echo "(--no-probe: skipping the SSH check)"
  exit 0
fi

# --- Step 3: SSH probe ------------------------------------------------------
echo
echo "=== Step 3: waiting ${BOOT_WAIT}s and checking SSH on the tablet ==="
sleep "$BOOT_WAIT"
FOUND=""
for ip in "${TABLET_IPS[@]}"; do
  if $SSH "$LAPTOP" "timeout 6 bash -c 'echo > /dev/tcp/$ip/22'" 2>/dev/null; then
    ok "SSH OPEN: $ip"
    [[ -z "$FOUND" ]] && FOUND="$ip"
  else
    echo "    no ssh: $ip"
  fi
done

echo
if [[ -n "$FOUND" ]]; then
  ok "Surface RT is up. Access: from the laptop -> pi@${FOUND} (password: raspberry, passwordless sudo)."
else
  warn "Port 22 is not responding yet. Give it a few more seconds and check manually, or glance at the Surface screen."
fi
