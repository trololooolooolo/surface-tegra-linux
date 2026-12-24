#!/usr/bin/env bash
#
# boot-surface2.sh
# ----------------
# Boots Surface 2 (Tegra 4 / T114) from APX/RCM mode (coldboots U-Boot into RAM).
# Analog of boot-surface-rt.sh, but for DIFFERENT silicon — with the REVERSED PID guard.
#
# Run on THIS machine (VM). Connects over SSH to the laptop that the
# Surface 2 is physically attached to in APX mode, and runs run_bootloader.sh there.
#
# SAFETY (HARD):
#   0955:7335 = Tegra114 = Surface 2  -> OK, the T114 payload may be fired
#   0955:7130 = Tegra30  = Surface RT -> STOP! Wrong payload for this device.
# The script fires the T114 payload ONLY when it sees 7335 and does NOT see 7130.
#
# REQUIREMENTS (one-time deployment to the laptop):
#   - the fusee-tools directory on the laptop (FUSEE_DIR), containing run_bootloader.sh,
#     bct/surface-2.bct, utils/nvflash_v3.08.1700_miniloader_patched, utils/flash.cfg,
#     payloads/out/T114/patch_irom.bin  (BUILT) and
#   - u-boot-dtb-tegra.bin (surface-2_defconfig) in FUSEE_DIR (or passed with -b to run_bootloader.sh).
#
# Usage:
#   ./boot-surface2.sh            # check PID -> run_bootloader.sh -s T114
#   ./boot-surface2.sh --check    # only check APX mode (7335), fire nothing

set -u

# --- Configuration -----------------------------------------------------------
LAPTOP="ubuntu@192.0.2.10"
LAPTOP_KEY="/home/user/.ssh/id_surface"
FUSEE_DIR='~/fusee-tools-s2'        # fusee-tools directory ON THE LAPTOP (after deploy)
BCT='./bct/surface-2.bct'

SSH="ssh -i ${LAPTOP_KEY} -o StrictHostKeyChecking=no -o ConnectTimeout=10"

R='\033[0;31m'; G='\033[0;32m'; Y='\033[1;33m'; N='\033[0m'
ok()   { echo -e "${G}[OK]${N}  $*"; }
warn() { echo -e "${Y}[!!]${N}  $*"; }
die()  { echo -e "${R}[STOP]${N} $*" >&2; exit 1; }

MODE="full"; [[ "${1:-}" == "--check" ]] && MODE="check"

# --- Step 1: APX safety check ----------------------------------------------
echo "=== Step 1: checking APX mode on the laptop (${LAPTOP}) ==="
APX=$($SSH "$LAPTOP" '
  echo "T114:$(lsusb -d 0955:7335 | wc -l)"
  echo "T30:$(lsusb -d 0955:7130 | wc -l)"
' 2>/dev/null) || die "No SSH connection to the laptop (${LAPTOP})."

N7335=$(echo "$APX" | sed -n 's/^T114://p')
N7130=$(echo "$APX" | sed -n 's/^T30://p')

if [[ "${N7130:-0}" -gt 0 ]]; then
  die "Detected 0955:7130 = SURFACE RT (Tegra30)! This is NOT a Surface 2. NOT firing the T114 payload (risk). Connect the correct device."
fi
if [[ "${N7335:-0}" -eq 0 ]]; then
  warn "0955:7335 (Surface 2 in APX) not visible. Put the Surface 2 into RCM mode: Power + Volume-UP from full OFF."
  exit 2
fi
ok "0955:7335 (Surface 2 / Tegra114) present, 7130 absent -> safe."

if [[ "$MODE" == "check" ]]; then
  echo "(--check: only a check, nothing fired)"; exit 0
fi

# --- Step 2: check the deployment on the laptop -----------------------------
echo
echo "=== Step 2: checking fusee-tools on the laptop (${FUSEE_DIR}) ==="
CHK=$($SSH "$LAPTOP" "
  d=$FUSEE_DIR
  [ -f \$d/run_bootloader.sh ] && echo run_ok || echo run_missing
  [ -f \$d/bct/surface-2.bct ] && echo bct_ok || echo bct_missing
  [ -f \$d/payloads/out/T114/patch_irom.bin ] && echo payload_ok || echo payload_missing
  [ -f \$d/u-boot-dtb-tegra.bin ] && echo uboot_ok || echo uboot_missing
" 2>/dev/null)
echo "$CHK" | sed 's/^/    /'
if echo "$CHK" | grep -q missing; then
  die "Missing items on the laptop (see above). Perform the deployment per build.md (copy fusee-tools + the built payload + u-boot-dtb-tegra.bin to ${FUSEE_DIR})."
fi

# --- Step 3: firing ---------------------------------------------------------
echo
echo "=== Step 3: firing coldboot (run_bootloader.sh -s T114) ==="
$SSH "$LAPTOP" "cd $FUSEE_DIR && ./run_bootloader.sh -s T114 -t $BCT 2>&1 | tail -20"
echo
ok "Payload sent. The final nvflash message 'bootloader failed / download failed' = NORMAL (U-Boot took over)."
echo "U-Boot looks for extlinux.conf: microSD first, then eMMC. (Volume-DOWN during boot = bootmenu.)"
