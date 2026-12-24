# Procesor fragmentów Tegra 4 (T114) — ustalenia z pomiarów na Surface 2

Wszystko poniżej zmierzone 2026-12-23 na tablecie narzędziem `tools/assembler` / `tools/glsltest`
z zestawu grate (`exp/run.sh`, `exp/dump.sh`, pliki `exp/*.txt`), `alu_buffer_size = 1`,
stare UAPI (`GRATE_FORCE_OLD_UAPI=1`). Dokumentacja ISA: `downloads/grate/grate/docs/`.

## Rejestry

- **Na piksel istnieje 12 rejestrów**: wiersz `r0..r3` oraz „globalne" `g0..g7` (indeksy 16..23).
  Każdy to jedna wartość fp20 albo dwie fx10 (`.l`/`.h`) — połówki działają także w `g`.
  Wartości przeżywają dowolną liczbę instrukcji EXEC (testy e2b, g2, t6).
- **`r4..r15` NIE są na piksel** przy `alu_buffer_size = 1` — zawierają dane innych pikseli
  (testy w2, t4). Nie używać. `r4` = w fragmentu, tylko dla `sfu: rcp r4`.
- `alu_buffer_size > 1` (kompilator NVIDII ustawia 2..4 i używa `r4..r15` z rotacją wierszy):
  na T114 z otwartym stosem nic poprawnego się nie rysuje, także dla kodu NVIDII (test c2.frag).
  Nierozwiązane — brak śladów sterownika NVIDII dla T114.
- MFU (`sfu`, `ipl`) i TEX działają wyłącznie na `r0..r3`. `sfu` na `r5` daje śmieci (z2).

## Pakiety ALU (4 sloty)

- Zapis do rejestru (wiersz i globalny) jest **widoczny dopiero dla pakietu o 2 dalej** w tym
  samym EXEC albo od następnego EXEC (t1, t2, t3, t8, g3). Pakiet bezpośrednio następny i sloty
  tego samego pakietu czytają starą wartość (t7).
- **Zatrzaski `alu0..alu3`**: slot *i* pakietu *k+1* może czytać `alu_i` = wynik slotu *i* pakietu
  *k* (h2, l2). Odczyt `alu_j` innego slotu działa tylko, gdy slot *j* w bieżącym pakiecie jest
  NOP (l3). Odczyt zatrzasku innego slotu **w tym samym pakiecie jest zawodny** (l1, l4).
- Cel `lp` = wynik tylko do zatrzasku (bez rejestru).
- Akumulacja: `(other)` na ALU1 i ALU2 dodaje ich wyniki do ALU0 → iloczyn skalarny 3 składników
  w jednym pakiecie (w4, h5). ALU3 `(other)` trafia tylko do ALU2 — nie łańcuchuje się (v5).
  `(this)` dodaje wynik poprzedniego slotu, bez kumulacji (x6).
- Najwyżej 3 pakiety na EXEC (asembler nie przyjmuje więcej; szerszego formatu T114 nie badano).
- Kod warunku `(gt)` itd. daje 0/1; `-#1`, `* 2`, `.l/.h` działają jak w dokumentacji.

## MFU / interpolacja

- Wagi barycentryczne trzeba ustawiać w **każdym** EXEC, który pobiera varying
  (`sfu: rcp r4`, `mul0: bar, sfu, bar0`, `mul1: bar, sfu, bar1`) — ponowne pobranie w drugim
  EXEC działa (e1); samo `ipl` bez ustawienia wag daje złe `r0`,`r1` (x5).
- `ipl` zapisuje składową *k* wiersza TRAM do `r_k`; do 3 instrukcji MFU na EXEC.
- `sfu` (frc, rcp, rsq…) działa w miejscu na `r0..r3`, wynik dostępny dla ALU tego samego EXEC (z1).

## Kolejność w wyniku

`store rt1, r2, r3`: `r2.l`=R, `r2.h`=G, `r3.l`=B, `r3.h`=A (fx10).

## Kompilator NVIDII jako wzorzec

`downloads/l4t-r17/` (publiczny pakiet L4T R17.1 dla Tegra 4) → `libcgdrv.so` + `libnvos.so`
na tablecie w `~/src/l4t-libs`. `LD_LIBRARY_PATH=~/src/l4t-libs ~/src/grate-tests/build/tools/cgc -F plik.frag`
pokazuje kod, jaki generuje NVIDIA (format Tegra 2/3; `unknown0` = alu_buffer_size,
`unknown1` = liczba EXEC). Używany wyłącznie jako czarna skrzynka do podglądu wyników.

## Uzupełnienia z etapu 3 (2026-12-23)

- **Odczyt render targetu:** słowo PSEQ `1<<23 | rt<<16 | zestaw<<1` (rt 1 = pierwszy bufor koloru; zestaw 0 → r0,r1; 1 → r2,r3) wczytuje bieżący piksel jako 4× fx10 w tym samym układzie co `store` (dla BGRA: r0.l=B, r0.h=G, r1.l=R, r1.h=A). Wartość jest widoczna już w pakiecie 0 tego EXEC. Test: `exp/p1.txt`, `exp/p2.txt` (tło 0,3 + stałe → 0xCB987F66).
- **Tekstury:** wynik TEX to prawdziwe RGBA (r.l=R, r.h=G, r+1.l=B, r+1.h=A), jeśli pamięć BGRA opisać formatem 0xe (BGRA8888). Wiersze: POT → wyrównanie do 16 B, NPOT → do 64 B (2×2 RGBA działa z pitch 16, nie z 8/32/64; 3×3…200×200 działają tylko z 64).
- **Głębia:** bufor Z16 z pitch wyrównanym do 256 B jest adresowany przez sprzęt inaczej niż liniowo — czyszczenie 2D samego prostokąta okna zostawia nieczyszczone bloki 8 px co 24 px (okno 300×300). Czyszczenie pełnej szerokości pitch i wysokości wyrównanej do 16 usuwa problem.
- **Perspektywa:** `sfu: rcp r4` + `mul0/mul1` w każdym EXEC z pobraniem varyingów daje interpolację poprawną perspektywicznie (test `t4` „perspective uv/texture", w=1…2).
- **Rysowanie:** `DRAW_PRIMITIVES` przyjmuje najwyżej 4096 indeksów; dłuższe siatki = kilka par `DRAW_PARAMS`/`DRAW_PRIMITIVES` w jednym zadaniu (paski z zakładką 2, krok parzysty).
- **Translator wierzchołków:** 32 rejestry tymczasowe, instrukcja adresuje jedną stałą i jeden atrybut; pozycja musi być w eksporcie 0.

## Uzupełnienia z etapu 4 (2026-12-23, przeglądarka)

- **Stałe w pakiecie ALU:** slot ALU3 można zamienić na trzy stałe fp20 (`imm0..imm2`, rejestry źródłowe 28..30; bity 4..23, 24..43, 44..63 dwóch słów slotu, słowa bez zamiany kolejności). Działa na T114, także `imm × imm` i w kilku pakietach jednego EXEC (`exp/i1.txt` → 0xFFBF407F, `exp/i2.txt` → 0xDF6040FF).
- **Rejestrów uniformów jest dokładnie 32** (0x820..0x83f, źródła 32..63). Przesunięcie numeracji poza 32 psuje wyniki (t4: 41/43 przy bazie 28, 24/43 przy 32), bez zawieszeń.
- **Długość programu:** słowo harmonogramu ALU na T114 ma 8-bitowe pola liczby pakietów (bity 8..15) i adresu (16..23) obok starych pól 2+6 bitów. Program z 74 pakietami działa (t4 „blur loop, 16 lookups"). **Na jeden EXEC działa do 7 pakietów**; 8 daje błędny obraz (t4 z limitem 8: 1 błąd w jedynym programie z 8 pakietami).
- **Szablon:** osobny bufor S8 jako render target 2. `STENCIL_FRONT1/BACK1` (0x400/0x401: maska wartości bity 0..7, funkcja 8..10), `STENCIL_PARAMS` 0x402 (TEST bit 5, WRITE_EARLY bit 6, |0x8), `FRONT2/BACK2` 0xe28/0xe29 (wartość odniesienia od bitu 17, operacje fail/zfail/zpass, maska zapisu bity 9..16). Tryb „późny" z libgrate (0x40f=0x60, `DW store stencil`) na T114 niczego nie zapisuje — używany jest tylko wczesny, więc `discard` nie cofa zapisu szablonu.
- **Pozycja fragmentu:** rejestry źródłowe 72/73 = 8192 + x, 8192 + y (liczby całkowite); y liczone **od górnego wiersza** celu, tak samo w oknie i w FBO.
- **Kolejkowanie:** jednostki 3D nie wolno programować, gdy rysuje. Kilka rysowań w jednym zadaniu bez oczekiwania zatrzymuje kanał w środku stanu następnego rysowania (`cdma_timeout`, rejestr 0x753 albo 0xe44) i jednostka zostaje zablokowana do restartu tabletu. Poprawnie: po każdym `DRAW_PRIMITIVES` inkrement syncpointu z warunkiem OP_DONE, a przed następnym rysowaniem polecenie host1x `WAIT_SYNCPT_BASE` (klasa 1, rejestr 9: syncpoint, baza z `DRM_TEGRA_GET_SYNCPT_BASE`, przesunięcie = liczba dotychczasowych inkrementów zadania). Jądro ładuje bazę wartością syncpointu na początku każdego zadania.
- GATHER w host1x: pole długości 14 bitów (≤ 16383 słów) — zadanie jest zamykane przy 16000 słowach.
- dma-buf: `lseek(fd, 0, SEEK_CUR)` zwraca EINVAL; rozmiar tylko przez `SEEK_END`.
- **Zatrzask po zapisie do połówki:** gdy slot zapisuje wynik tylko do połówki rejestru (`g0.l*` / `g0.*h`), zatrzask `aluN` trzeba w następnym pakiecie czytać jako fx10 z **tą samą** połówką (`alu0.l`, `alu1.h`); odczyt jako fp20 albo drugiej połówki daje 0 (`exp/L1.txt` → 0xFFBF0000, `exp/L2.txt` → 0xFFBF407F, `exp/L3.txt` → 0xFFBF0000). Dwa sloty jednego pakietu mogą pisać dwie połówki tego samego rejestru, także wyniki warunków 0/1 (`exp/c1..c4.txt`).

## Uzupełnienia z etapu 5 (2026-12-23, kompilator fragmentów dla przeglądarki)

- **Zapis rejestru a pusty pakiet:** wartość zapisana do rejestru w pakiecie `p` jest czytelna od `p+2`. Zostawienie jednego pustego pakietu (same NOP) jest dużo tańsze niż nowy EXEC — kompilator próbuje więc także pakietu „o jeden za końcem". Przycinanie do zaokrąglonych rogów WebKit: 25 → 13 EXEC.
- **Kolor wyjściowy w połówkach:** składowa koloru, która tylko czeka na pozostałe, może od razu trafić do połówki rejestru (fx10, z nasyceniem) — cztery składowe zajmują 2 rejestry zamiast 4, bez zmiany wyniku (i tak jest przycinana i skracana przy zapisie do r2/r3). Dzięki temu mieszczą się 4-kolorowe gradienty Skia z mieszaniem.
- **`1/sqrt(x)`:** `RCP(SQRT(x))` to jedna funkcja `RSQ` (jeden EXEC zamiast dwóch).
- **Sprzęt nie ma pętli ani skoków**, więc: (1) pętle o stałej liczbie obrotów rozwija NIR (`max_unroll_iterations = 1000`, bo limit kosztu przejścia to `iteracje × ciało ≤ limit × 26`); (2) pętle i warunki zależne od uniformu (`u_roundedRectNumber`) są kompilowane **osobno dla każdej wartości uniformu** (`finalize_nir` + `set_inlinable_constants`, najwyżej 12 wariantów na shader). Analiza Mesy `nir_find_inlinable_uniforms` nie znała `load_ubo_vec4` (ścieżka NIR→TGSI) — dopisane w `src/compiler/nir/nir_inline_uniforms.c` (jedyny plik łatki poza katalogiem sterownika; `sync.sh` kopiuje go razem ze sterownikiem).
- **Wyrażenia z samych uniformów liczy CPU:** wszystko, co zależy tylko od stałych i uniformów (sumy, iloczyny, `1/promień`, porównania), kompilator wyjmuje z programu pikseli do tablicy `info.exprs`; sterownik wylicza ją przy ładowaniu uniformów (`grate_fp_eval_exprs`) i wpisuje wyniki do rejestrów uniformów albo stałych w pakietach. Zwalnia to rejestry (bez tego przycinanie zaokrąglone nie mieściło się w 12) i pakiety. Wyłącznik diagnostyczny: `GRATE_NO_FOLD=1`.
- **Diagnostyka:** `GRATE_MAX_EXECS=n` pomija rysowania programami dłuższymi niż `n` EXEC (sprawdzenie, czy stronę ogranicza wypełnianie); `GRATE_NO_FX10_OUT=1` wyłącza połówki dla koloru.
- **Wyścig w Mesie:** tablice `u_index_init()`/`u_unfilled_init()` wypełniają się przy pierwszym użyciu bez blokady; dwa wątki rysujące WebKit trafiały na pustą tablicę (SIGSEGV pod adresem 0 w `primconvert_init_draw`). Sterownik wypełnia je przy tworzeniu ekranu.
- **Nierozwiązane:** błędy kontrolera pamięci `idxsrd: read @0x0284… EMEM address decode error` (odczyt indeksów/wierzchołków spod adresu poniżej RAM) pojawiają się seriami przy przewijaniu w WebKit i w glmark `jellyfish`; bez widocznych skutków i bez zawieszeń.
- **Bufory (CMA):** `CmaFree` w `/proc/meminfo` nie mówi, ile zajmuje GPU — jądro wypełnia obszar CMA przenaszalną pamięcią i zwalnia ją na żądanie; patrzeć na `cma_alloc_fail` w `/proc/vmstat`. Bufor wolnych buforów w `drm/tegra_bo_cache.c`: najwyżej 24 MB, klasy co 1/8 od 256 KiB, duże bufory nie leżą 60 s, po błędzie `GEM_CREATE` czyszczenie i druga próba.
- **Wideo w WebKit (tryb GPU):** zielony pas z prawej (64 px dopełnienia wiersza z dekodera) to nie sterownik, tylko `libgstgl` na GLES 2 — poprawiona kopia w `/opt/grate/lib`, patrz `build/gst-gl/`. Sterownik musi dalej zgłaszać `GL_EXT_unpack_subimage`.
