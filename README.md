# surface-tegra-linux

Narzędzia, skrypty i notatki do uruchamiania Linuksa na tabletach Microsoft Surface
opartych na NVIDIA Tegra:

| Projekt | Urządzenie | SoC | APX PID | Metoda boot |
|---|---|---|---|---|
| [`surfacert/`](surfacert/) | Surface RT | Tegra 3 (tegra30) | `0955:7130` | APX/RCM → fusée → U-Boot → kernel z SD |
| [`surface2-linux/`](surface2-linux/) | Surface 2 | Tegra 4 (tegra114) | `0955:7335` | UEFI (Secure Boot off) → EFI-stub kernel 5.17 → eMMC |

To są **osobiste narzędzia i notatki** — nie gotowa dystrybucja. Opisują konkretną
konfigurację (VM sterująca laptopem-hostem USB podłączonym do tabletu w trybie APX),
więc traktuj skrypty jako punkt wyjścia do adaptacji pod własną sieć/sprzęt.

## ⚠️ Bezpieczeństwo sprzętu
Payload Tegra jest specyficzny dla SoC. **Payload tegra30 (RT) NIGDY nie może trafić
do Surface 2 (`0955:7335`) i odwrotnie** — ryzyko uszkodzenia. Skrypty `boot-*.sh`
mają wbudowany check PID USB i odmawiają startu przy niewłaściwym urządzeniu.

## Konfiguracja (placeholdery)
Kod jest oczyszczony z prywatnych danych. W skryptach i dokumentacji występują
placeholdery — podmień na własne:

| Placeholder | Znaczenie |
|---|---|
| `user@laptop.lan`, `user@192.0.2.10` | konto i host laptopa będącego hostem USB (APX) |
| `tablet.lan`, `surface2.lan` | tablet po wstaniu systemu (WiFi/eth) |
| `vm.lan` / `wsl.lan` | maszyna sterująca / WSL na laptopie |
| `host.lan`, `192.168.x.x`, `192.0.2.x`, `nas.example` | inne adresy/host w LAN |
| `$HOME` / `/home/user`, `id_surface` | katalog domowy i klucz SSH |

Dwa podprojekty były scrubowane osobno, stąd dwa style placeholderów (RT: nazwy
`*.lan`; Surface 2: zakres dokumentacyjny `192.0.2.x` wg RFC 5737) — oba są
fikcyjne. Większość skryptów respektuje zmienne środowiskowe (`LAPTOP`, `SSH_KEY`,
`TABLET`). Co dokładnie wchodzi/nie wchodzi do części Surface 2 i dlaczego —
patrz [`surface2-linux/PUBLISHING.md`](surface2-linux/PUBLISHING.md). Licencje:
[`LICENSE`](LICENSE) (MIT dla kodu własnego; patche/DTS wg upstreamu, GPL-2.0/MIT/LGPL).

## Projekty społeczności (bazujemy na nich — nie wendorujemy ich tutaj)
- Open-SurfaceRT — https://openrt.gitbook.io/open-surfacert/
- U-Boot (board surface-rt / surface-2) — https://docs.u-boot.org/en/latest/board/microsoft/
- fusee-tools (Tegra RCM) — codeberg.org/vizPilot/fusee-tools
- dxmxzj/surface2-revival — Yahallo + EFI-stub recipe (Surface 2)
- sidchintamaneni/surface-2-arch-linux — bootstrap z obrazów open-rt

Duże artefakty (obrazy ISO/eMMC, rozpakowane rootfs, firmware, klony powyższych
repozytoriów) **nie są** w tym repo — patrz `.gitignore`.

## NOTICE / DISCLAIMER

- Materiały własne do **badań i nauki na własnym sprzęcie**. Brak gwarancji;
  używasz na własną odpowiedzialność. Modyfikacja urządzenia może je uszkodzić
  i unieważnić gwarancję.
- To repozytorium **nie redystrybuuje** żadnego oprogramowania, firmware ani
  kluczy Microsoftu. Narzędzia osób trzecich są jedynie **linkowane** do ich
  oryginalnych, publicznych źródeł.
- „Microsoft", „Surface", „Windows", „Tegra" i „NVIDIA" to znaki towarowe ich
  właścicieli; używane wyłącznie opisowo (nominatywnie) do wskazania sprzętu.
  Ten projekt nie jest powiązany z Microsoftem ani NVIDIA i nie jest przez nie
  wspierany.
