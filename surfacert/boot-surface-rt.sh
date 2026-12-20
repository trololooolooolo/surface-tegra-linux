#!/usr/bin/env bash
#
# boot-surface-rt.sh
# ------------------
# Odpala Surface RT (Tegra30) z trybu APX/RCM i sprawdza dostep SSH.
#
# Uruchamiany na TEJ maszynie (VM). Laczy sie po SSH z laptopem, do ktorego
# fizycznie podpiety jest Surface w trybie APX, i tam odpala payload.
#
# BEZPIECZENSTWO:
#   0955:7130 = Tegra30 = Surface RT  -> OK, payload mozna odpalic
#   0955:7335 = Tegra114 = Surface 2  -> STOP! Payload tegra30 moze USZKODZIC sprzet.
# Skrypt NIGDY nie odpala payloadu, jesli widzi 7335 albo nie widzi 7130.
#
# Uzycie:
#   ./boot-surface-rt.sh            # pelny cykl: check -> fire -> SSH probe
#   ./boot-surface-rt.sh --check    # tylko sprawdz tryb APX, nic nie odpalaj
#   ./boot-surface-rt.sh --no-probe # odpal, ale pomin sprawdzanie SSH

set -u

# --- Konfiguracja -----------------------------------------------------------
LAPTOP="ubuntu@laptop.lan"
LAPTOP_KEY="$HOME/.ssh/id_surface"
BOOT_SCRIPT='~/surface-boot.sh'        # skrypt catch-and-fire na laptopie
TABLET_IPS=("tablet.lan" "tablet.lan")  # WiFi(mlan0), eth0
BOOT_WAIT=25                           # s na wstanie systemu przed sonda SSH

SSH="ssh -i ${LAPTOP_KEY} -o StrictHostKeyChecking=no -o ConnectTimeout=10"

# --- Kolory ----------------------------------------------------------------
R='\033[0;31m'; G='\033[0;32m'; Y='\033[1;33m'; N='\033[0m'
ok()   { echo -e "${G}[OK]${N}  $*"; }
warn() { echo -e "${Y}[!!]${N}  $*"; }
die()  { echo -e "${R}[STOP]${N} $*" >&2; exit 1; }

MODE="full"
[[ "${1:-}" == "--check" ]]    && MODE="check"
[[ "${1:-}" == "--no-probe" ]] && MODE="noprobe"

# --- Krok 1: check bezpieczenstwa APX --------------------------------------
echo "=== Krok 1: sprawdzam tryb APX na laptopie (${LAPTOP}) ==="
APX=$($SSH "$LAPTOP" '
  echo "T30:$(lsusb -d 0955:7130 | wc -l)"
  echo "T114:$(lsusb -d 0955:7335 | wc -l)"
' 2>/dev/null) || die "Brak polaczenia SSH z laptopem (${LAPTOP})."

N7130=$(echo "$APX" | sed -n 's/^T30://p')
N7335=$(echo "$APX" | sed -n 's/^T114://p')

if [[ "${N7335:-0}" -gt 0 ]]; then
  die "Wykryto 0955:7335 = SURFACE 2 (Tegra114)! NIE odpalam payloadu tegra30 (ryzyko uszkodzenia). Odlacz Surface 2."
fi
if [[ "${N7130:-0}" -eq 0 ]]; then
  warn "Nie widac 0955:7130 (Surface RT w APX). Wprowadz Surface RT w tryb APX i sprobuj ponownie."
  exit 2
fi
ok "0955:7130 (Surface RT / Tegra30) obecny, 7335 nieobecny -> bezpiecznie."

if [[ "$MODE" == "check" ]]; then
  echo "(--check: tylko sprawdzenie, payload nie odpalony)"
  exit 0
fi

# --- Krok 2: odpalenie payloadu --------------------------------------------
echo
echo "=== Krok 2: odpalam payload (U-Boot) na laptopie ==="
$SSH "$LAPTOP" "bash $BOOT_SCRIPT 2>&1 | tail -12"
echo
ok "Payload wyslany. Koncowy 'bootloader failed / NvError 0x0' = NORMALNE (U-Boot przejal, bootuje kernel z SD)."

if [[ "$MODE" == "noprobe" ]]; then
  echo "(--no-probe: pomijam sprawdzanie SSH)"
  exit 0
fi

# --- Krok 3: sonda SSH ------------------------------------------------------
echo
echo "=== Krok 3: czekam ${BOOT_WAIT}s i sprawdzam SSH na tablecie ==="
sleep "$BOOT_WAIT"
FOUND=""
for ip in "${TABLET_IPS[@]}"; do
  if $SSH "$LAPTOP" "timeout 6 bash -c 'echo > /dev/tcp/$ip/22'" 2>/dev/null; then
    ok "SSH OTWARTY: $ip"
    [[ -z "$FOUND" ]] && FOUND="$ip"
  else
    echo "    brak ssh: $ip"
  fi
done

echo
if [[ -n "$FOUND" ]]; then
  ok "Surface RT wstal. Dostep: z laptopa -> pi@${FOUND} (haslo: raspberry, sudo bez hasla)."
else
  warn "Port 22 jeszcze nie odpowiada. Daj jeszcze kilka sekund i sprawdz recznie, albo zerknij na ekran Surface."
fi
