#!/usr/bin/env bash
#
# boot-surface2.sh
# ----------------
# Odpala Surface 2 (Tegra 4 / T114) z trybu APX/RCM (coldboot U-Boota do RAM).
# Analog boot-surface-rt.sh, ale dla INNEGO krzemu — z ODWROTNYM zabezpieczeniem PID.
#
# Uruchamiany na TEJ maszynie (VM). Laczy sie po SSH z laptopem, do ktorego
# fizycznie podpiety jest Surface 2 w trybie APX, i tam odpala run_bootloader.sh.
#
# BEZPIECZENSTWO (TWARDE):
#   0955:7335 = Tegra114 = Surface 2  -> OK, payload T114 mozna odpalic
#   0955:7130 = Tegra30  = Surface RT -> STOP! Zly payload dla tego urzadzenia.
# Skrypt odpala payload T114 WYLACZNIE gdy widzi 7335 i NIE widzi 7130.
#
# WYMAGANIA (jednorazowy deployment na laptop):
#   - katalog fusee-tools na laptopie (FUSEE_DIR), zawierajacy run_bootloader.sh,
#     bct/surface-2.bct, utils/nvflash_v3.08.1700_miniloader_patched, utils/flash.cfg,
#     payloads/out/T114/patch_irom.bin  (ZBUDOWANY) oraz
#   - u-boot-dtb-tegra.bin (surface-2_defconfig) w FUSEE_DIR (lub podany -b w run_bootloader.sh).
#
# Uzycie:
#   ./boot-surface2.sh            # check PID -> run_bootloader.sh -s T114
#   ./boot-surface2.sh --check    # tylko sprawdz tryb APX (7335), nic nie odpalaj

set -u

# --- Konfiguracja -----------------------------------------------------------
LAPTOP="ubuntu@192.0.2.10"
LAPTOP_KEY="/home/user/.ssh/id_surface"
FUSEE_DIR='~/fusee-tools-s2'        # katalog fusee-tools NA LAPTOPIE (po deployu)
BCT='./bct/surface-2.bct'

SSH="ssh -i ${LAPTOP_KEY} -o StrictHostKeyChecking=no -o ConnectTimeout=10"

R='\033[0;31m'; G='\033[0;32m'; Y='\033[1;33m'; N='\033[0m'
ok()   { echo -e "${G}[OK]${N}  $*"; }
warn() { echo -e "${Y}[!!]${N}  $*"; }
die()  { echo -e "${R}[STOP]${N} $*" >&2; exit 1; }

MODE="full"; [[ "${1:-}" == "--check" ]] && MODE="check"

# --- Krok 1: check bezpieczenstwa APX --------------------------------------
echo "=== Krok 1: sprawdzam tryb APX na laptopie (${LAPTOP}) ==="
APX=$($SSH "$LAPTOP" '
  echo "T114:$(lsusb -d 0955:7335 | wc -l)"
  echo "T30:$(lsusb -d 0955:7130 | wc -l)"
' 2>/dev/null) || die "Brak polaczenia SSH z laptopem (${LAPTOP})."

N7335=$(echo "$APX" | sed -n 's/^T114://p')
N7130=$(echo "$APX" | sed -n 's/^T30://p')

if [[ "${N7130:-0}" -gt 0 ]]; then
  die "Wykryto 0955:7130 = SURFACE RT (Tegra30)! To NIE jest Surface 2. NIE odpalam payloadu T114 (ryzyko). Podlacz wlasciwe urzadzenie."
fi
if [[ "${N7335:-0}" -eq 0 ]]; then
  warn "Nie widac 0955:7335 (Surface 2 w APX). Wprowadz Surface 2 w tryb RCM: Power + Volume-UP z pelnego OFF."
  exit 2
fi
ok "0955:7335 (Surface 2 / Tegra114) obecny, 7130 nieobecny -> bezpiecznie."

if [[ "$MODE" == "check" ]]; then
  echo "(--check: tylko sprawdzenie, nic nie odpalono)"; exit 0
fi

# --- Krok 2: sprawdzenie deploymentu na laptopie ----------------------------
echo
echo "=== Krok 2: sprawdzam fusee-tools na laptopie (${FUSEE_DIR}) ==="
CHK=$($SSH "$LAPTOP" "
  d=$FUSEE_DIR
  [ -f \$d/run_bootloader.sh ] && echo run_ok || echo run_missing
  [ -f \$d/bct/surface-2.bct ] && echo bct_ok || echo bct_missing
  [ -f \$d/payloads/out/T114/patch_irom.bin ] && echo payload_ok || echo payload_missing
  [ -f \$d/u-boot-dtb-tegra.bin ] && echo uboot_ok || echo uboot_missing
" 2>/dev/null)
echo "$CHK" | sed 's/^/    /'
if echo "$CHK" | grep -q missing; then
  die "Brak elementow na laptopie (patrz wyzej). Wykonaj deployment wg build.md (skopiuj fusee-tools + zbudowany payload + u-boot-dtb-tegra.bin do ${FUSEE_DIR})."
fi

# --- Krok 3: odpalenie ------------------------------------------------------
echo
echo "=== Krok 3: odpalam coldboot (run_bootloader.sh -s T114) ==="
$SSH "$LAPTOP" "cd $FUSEE_DIR && ./run_bootloader.sh -s T114 -t $BCT 2>&1 | tail -20"
echo
ok "Payload wyslany. Koncowy komunikat nvflash 'bootloader failed / download failed' = NORMALNE (U-Boot przejal)."
echo "U-Boot szuka extlinux.conf: najpierw microSD, potem eMMC. (Volume-DOWN w trakcie = bootmenu.)"
