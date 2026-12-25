# Development log (Polish)

Working notes kept during the port: measurements and decisions, in order of writing. Parts are outdated; the README is current.


Uruchomienie: `tools/lift.py` (przez `work/venv/bin/python`), potem `./build.sh` i `./run.sh`.

Stan na 2026-12-22: gra przechodzi intro, menu (profil, singleplayer, quick race) i jedzie
w wyścigu (Côte d'Azur) w oknie Wayland oraz bez okna. Dźwięk nie był testowany
(`SDL_AUDIODRIVER=dummy`). Sterowanie sprawdzone tylko wstrzykiwanymi zdarzeniami SDL.

Zrzuty klatek: `NFS_SHOTS=/katalog ./run.sh` (PPM, co 2 s, maks. 400).
Sterowanie ze skryptu: `NFS_KEYS="14:click@320x353,66:Up/25"` (sekunda:klawisz[/czas trzymania];
współrzędne kliknięć w obrazie 640x480).

Droga do wyścigu z istniejącym profilem (pierwsze uruchomienie pokazuje "create player"):

    tools/nav.sh race 100 "14:click@320x353,21:click@320x400,28:click@232x54,35:click@320x262,42:click@354x466,62:Return,66:Up/25"

## Układ
- `src/shims.c`: importy, których brakuje w win32hle
- `src/thrash.c`: zamiennik `dx7z.dll` na OpenGL ES 2
- `src/input_script.c`: `NFS_KEYS`; `tools/nav.sh`: przebieg bez okna ze zrzutami
- `tools/pcrecomp`: sp00nznet/pcrecomp @ 5c61db4c98cded9c79acb5ff98dea9b907527f4b (zmienione: `runtime/win32hle/host_lite.c`, pula stosów wątków i kolejka FIFO na blokadzie maszyny)
- `tools/extract_advinst.py`: rozpakowuje instalator bez uruchamiania go
- `work/`: pliki gry i wygenerowany kod. **Nie publikować.**

## Odtworzenie `work/`
1. `tools/extract_advinst.py <instalator.exe> work/installer`
2. `msiextract -C work/tree work/installer/NFSPU.msi`, katalog `APPDIR:.` przenieść do `work/install`
3. `msiinfo export work/installer/NFSPU.msi Registry > work/analysis/registry.tsv`
4. `python3 -m venv work/venv && work/venv/bin/pip install capstone pefile`
5. `tools/pcrecomp/tools/disasm/disasm32.py work/install/Porsche.exe -o work/analysis/porsche_functions.json`

`tools/env.sh` wskazuje na SDL2_ttf rozpakowane lokalnie do `tools/sysroot` (bez sudo).

## Następne kroki
1. Dźwięk odsłuchać i sprawdzić sterowanie z prawdziwej klawiatury/pada. Sprawdzone tylko:
   `SDL_AUDIODRIVER=disk` daje niezerowy sygnał, domyślny PulseAudio się otwiera, sterowanie
   działa na wstrzykiwanych zdarzeniach SDL.
2. Porównać obraz z oryginałem pod Wine (nie zrobione). Do sprawdzenia: jaśniejszy pas przez
   górę ekranu w widoku zewnętrznym; inna sala menu po zgłoszeniu 32 MB pamięci wideo.
3. Renderer: nieobsłużone, bo gra tego nie używa w menu i w wyścigu Côte d'Azur (zmierzone):
   tekstury z paletą (tylko typy 3, 4, 7), mipmapy, tryb mieszania 2, mgła liniowa, drugi
   zestaw UV (skok zawsze 32), specular (zawsze 0). Sprawdzić ponownie na innych trasach,
   w deszczu i nocą.
4. `gimme.dll!ConvertFile` nie jest obsłużone (`ICALL: unresolved VA 0x00000000 from 0x004DBBA0`).
5. `difftest.py --pe` na funkcjach z x87; lift nie ma jeszcze testu poprawności.
6. `fldenv`/`fnstenv` w lifterze.
7. Build aarch64 i pierwsze uruchomienie na R36S.

## Folders
| | scripts | output |
|---|---|---|
| Linux | `tools/linux/build.sh` | `dist/linux/nfspu` |
| R36S | `tools/r36s/build.sh`, `package.sh`, `deploy_sd.sh` | `dist/r36s/nfspu.zip`, `nfspu.aarch64`, `archive/` |
| Android | `tools/android/build_apk.sh` | `dist/android/nfspu.apk` |

Temporary files go to `work/scratch/`, not `/tmp`. To update a console that already has the port,
replace only the binary the launcher starts (`ports/nfspu/nfspu.aarch64`; an older install runs `ports/nfspu/nfspu`): unpacking the whole zip overwrites `SaveData`.

## R36S
- Build: `tools/r36s/build.sh` (kontener `nfs4-arm64-builder:20.04`, biblioteki SDL2 z konsoli w
  `tools/sysroot-arm/lib`). Wgranie na kartę: `tools/r36s/deploy_sd.sh <partycja roms>`.
- Konsola: `/roms/ports/nfspu`, wpis „NFS Porsche Unleashed” w Ports, log w `log.txt`. Pad obsługuje
  sama gra (`src/pad.c`): w menu D-pad/gałki ruszają kursorem, A klika; w wyścigu skręt, R1/R2 gaz,
  L1/L2 hamulec, B ręczny, X kamera; Start Escape; Select+Start wyjście. Katalog `shots/` włącza zrzuty.
- Pomiary 2026-12-22 bez grafiki (`SDL_VIDEODRIVER=offscreen NFS_NOGL=1`), wyścig Côte d'Azur:
  - `-O2`, governor `interactive` (1008 MHz): 87-95 ms na klatkę.
  - flagi `RECOMP_MEM_BASE`, `RECOMP_LOCAL_REGS`, `RECOMP_X87_RING`, `RECOMP_X87_LOCAL`, cache w
    `recomp_lookup`, governor `performance`: 21-27 ms podczas jazdy (CPU wątku gry ok. 18-23 ms, w tym aktywne
    czekanie gry w `sub_004152E0`). Obie zmiany naraz, udział każdej nie jest zmierzony.
  - Z grafiką (KMSDRM, ekran konsoli): 25-40 ms w spokojnych i średnich miejscach, do 65 ms
    przy ok. 170 wywołaniach rysowania (przed ograniczeniem przekazywania blokady). Rysowanie
    1,5-6 ms, swap 2,5-4 ms; ogranicza CPU wątku gry. Profil: kod gry 51%, libmali 20%,
    libpthread 5% (było 14%, zanim `host_lite.c` zaczął oddawać blokadę najwyżej co 1 ms).
  - Skrypt testowy nie skręca: dłuższa jazda kończy się na skale, więc to nie jest pełna trasa.
  - Pad, uruchomienie z menu Ports i dźwięk na słuch: niesprawdzone.
- Test automatyczny na konsoli: `bash autotest.sh <sekundy> "<NFS_KEYS>"` w `/roms/ports/nfspu`
  (`tools/r36s/autotest.sh`); zatrzymuje EmulationStation i przywraca ją po teście.
- Wątek renderujący (`src/glq.h`, domyślnie włączony; `NFS_GLTHREAD=0` wyłącza): A/B 0/1/0/1 na
  konsoli, auto na starcie, governory `performance`:

  | widok | bez wątku | z wątkiem |
  |---|---|---|
  | 66 rysowań, ok. 3250 wierzchołków | 24-26 ms | 17 ms |
  | 86 rysowań, ok. 4600 wierzchołków | 32-33 ms | 22 ms |

  Gra czeka na renderer 0,5 ms na klatkę, ogranicza ją własna logika. Ciężkich scen w czasie jazdy
  po tej zmianie nie zmierzono. Obraz jest o jedną klatkę opóźniony względem logiki. Wyjście przez
  Select+Start z działającym wątkiem: kod 0, ES wraca. Wyjście z menu gry nie sprawdzone.
- Blokada wątków gościa: wątek komunikatów budzi się co 4 ms zamiast co 1 ms; czekanie wątku gry
  spadło z 4,2 do 2,6 ms, klatka z 22 do 20 ms.
- PGO (gcc 9, `-fprofile-generate` / `-fprofile-use`), A/B na przemian, mediany:

  | widok ze startu | bez PGO | z PGO |
  |---|---|---|
  | kokpit, 86 rysowań | 20,0 ms | 17,0 ms |
  | znad maski, 66 rysowań | 16,3 ms | 18,0 ms (wolniej) |

  Na konsoli jest wersja PGO (`nfspu`), zwykła leży obok jako `nfspu.nopgo`. Profil pochodzi z
  jednego przejazdu Côte d'Azur; po zmianie kodu trzeba go zebrać od nowa:
  `O=work/build-arm-pgo EXTRA=-fprofile-generate tools/r36s/build.sh`, przejazd na konsoli z
  `GCOV_PREFIX=/tmp/gcda` zakończony Select+Start, pliki `.gcda` do `work/build-arm-pgo/obj`,
  usunąć `*.o` i zbudować z `EXTRA="-fprofile-use -fprofile-correction"`.
- Inne trasy (z obecnym profilem quick race udostępnia poza Côte d'Azur tylko Pyrénées, Normandie, Monte Carlo Circuit 3;
  reszta z `GameData/Track` nie jest sprawdzona): na PC i na
  konsoli ładują się i jadą, zrzuty bez oczywistych błędów (nie porównane z oryginałem). Konsola, po dwa przebiegi na wersję,
  na przemian; mediany linii `[perf]`, w nawiasie druga para gdy się różni o ponad 0,5 ms:

  | trasa | postój | postój po `C` | jazda (30 s gazu) |
  |---|---|---|---|
  | Pyrénées | 18,7 → 15,9 ms | 23,2 → 19,6 ms | 22,9 (25,2) → 19,9 (19,6) ms |
  | Normandie | 18,3 → 16,0 ms | 23,2 → 19,5 ms | 23,0 → 19,5 ms |
  | Monte Carlo 3 | 32,8 → 28,6 ms | 35,2 → 30,5 ms | 28,3 (30,0) → 23,7 (27,1) ms |

  (bez PGO → z PGO; profil tylko z Côte d'Azur). Monte Carlo 3 jest najcięższa: ok. 30-35 ms na
  starcie, ogranicza wątek gry. Jazda bez skręcania, więc nie jest to pełne okrążenie. Na postoju
  w Pyrénées i Normandie wersja PGO miała pojedyncze dłuższe klatki (najgorsza 36-63 ms wobec
  24-33 ms bez PGO); przyczyna nieznana.
- Szukanie dalszych klatek (Monte Carlo 3, postój po `C`; żadna zmiana nie jest włączona w
  zainstalowanej grze):
  - Wątek gry zajmuje ok. 90% jednego rdzenia, wszystkie wątki razem ok. 133% z 400%. Renderer
    (9-10 ms) idzie już równolegle, zapis wywołań w `thrash.c` to ok. 1% próbek.
  - 1296 MHz zamiast 1248 (`scaling_max_freq`): 42,0 → 40,5 ms przy 213 rysowaniach (3,6%, jedna
    dopasowana faza, ok. 72°C).
  - `HLE_WAIT_US=1000` (domyślnie 200): ok. 0,7 ms (2%) w stałym widoku 177 rysowań.
  - Przypięcie wątków do rdzeni (`taskset`): brak zysku, w jednej parze faz o 1 ms wolniej.
  - Czekanie na blokadę maszyny: 3,3-4,9 ms na klatkę, ok. 85-90 przełączeń na klatkę. Kandydat,
    niezmierzone: `mach_unlock` w `host_lite.c` budzi wszystkich czekających, a `yield_hook` z pętli
    nie ma limitu 1 ms, który mają importy.
  - Profil wątku gry: kod z zakresu 0x53xxxx to 36% próbek (ok. 11 ms na klatkę).
  - Podział na części gry (perf na PC w Monte Carlo 3, nazwy z RTTI; PC ma inne proporcje niż
    A35): rysowanie 89% czasu poza pustym czekaniem (w tym auta 23%, HUD 18%), symulacja
    (`sub_00414FF0`: przeciwnicy i fizyka) 3%, sam AI ok. 1%. Na próbkach z konsoli przypisanych
    tymi ścieżkami: symulacja ok. 3%, AI ok. 1%; 23% próbek nieprzypisanych.
  - `sub_0053A6C0` (10,8% próbek wątku gry na konsoli) to rekurencyjny wyznacznik macierzy,
    wołany przy rysowaniu: kandydat na natywną wersję.
  - Wątki dla kodu gry wymagałyby rejestrów per wątek (dziś jeden globalny zestaw pod blokadą);
    część funkcji ma też zmienne tymczasowe pod stałymi adresami (np. `sub_005B0730`).
  - `work/build-arm-pgo` nie odpowiada już binarce na konsoli (przełącznik w `kernel32.c`, profil
    tego pliku częściowo niepasujący). Przed wdrożeniem zebrać PGO od nowa.
- Natywne funkcje (`src/native.c`, `NFS_NATIVE`: 0 domyślnie, 1 włączone, 2 porównanie z kodem gry;
  `tools/lift.py` zmienia nazwy oryginałów na `*_lifted`). Wyznacznik `sub_0053A6C0` i mnożenie
  macierzy przez punkty `sub_00539F50`; w trybie 2 na konsoli 0 różnic bitowych (4,8 mln i 400 tys.
  wywołań). Czas wywołania na A35: wyznacznik 4861 → 1229 ns, mnożenie 12151 → 11488 ns (natywna
  liczy się pierwsza, przy zimnej pamięci podręcznej). A/B z zainstalowaną wersją (Monte Carlo 3,
  postój po `C`, po dwa przebiegi): przy 177 rysowaniach 30,4 → 27,5 ms (ok. 3 ms, 9%).
  Zysk pochodzi z zastąpienia rekurencyjnego wyznacznika zwykłym C, nie z instrukcji ARM.
  Porównano z zainstalowaną wersją; nowej binarki z `NFS_NATIVE=0` nie mierzono. Inne trasy i jazda
  z `NFS_NATIVE=1` niesprawdzone. NEON (`float32x4`) w mnożeniu macierzy, osobny test na konsoli:
  39 → 22,5 ns na punkt, wyniki różne od kodu gry (względnie do 5e-5), w grze najwyżej ok. 0,4 ms;
  nie dodany.
- Profil: `NFS_PROF=<plik> [NFS_PROF_AFTER=<s>]`, potem `tools/prof.py <plik> <binarka>`
  (binarka musi być `-no-pie`).

## Pad controls

The mapping is in `src/pad.c` (table for players: `tools/r36s/port/README.md`). It sends the
game's default keys, listed on its Options, Controllers screens (game controls, advanced
controls, predefined keys). There is no HUD toggle: without the minimap the pad cannot tell that
a race is running.

Analog steering: `dinput.c` offers a two-axis "Gamepad" when the host sets `hle_joy_present`
(the game also needs `GetObjectInfo` for the axes, or its binding screen ignores the stick), and
`src/pad.c` feeds it the left stick. A profile steers with it only after "joystick 1x axis" is
bound to steer left and right in Options, Controllers; the game saves that when it is left
through its own exit button. A profile with keyboard defaults still steers with the arrow keys
`pad.c` sends.

## Android

`tools/android/build_apk.sh [abi ...]` builds `work/android/nfspu.apk` (arm64-v8a and x86_64,
Android 10 or newer, debug-signed). Needs the Android SDK and NDK 27, SDL2 release source
(`SDL2_SRC`), SDL2_ttf release source with its vendored FreeType (`TTF_SRC`) and the lifted code
in `work/gen`. The APK holds no game data but does hold the lifted code: **do not publish it.**

- First start asks for `nfspu.zip` (`dist/r36s/nfspu.zip`) and unpacks it into the app (about 550 MB).
- `Overlay.java` is the on-screen Xbox-style pad, a game controller to SDL, so `src/pad.c` handles
  it like the handheld's. It is not shown when a real gamepad is connected at start. Touches off
  the controls are mouse clicks. The Back button is Start.
- Select+Start quits without saving; the game's own exit button saves settings and bindings.
- The `INTERNET` permission is required: without sockets the game crashes at race start.
- No render thread and no PGO (`NFS_GLTHREAD=0`).
- Debugging: `adb shell am start -n local.nfspu/.GameActivity --es NFS_KEYS "..."`.
- 16 KB page devices are not tested (the guest memory code assumes it can map 4 KB pieces).

### Screen shape and resolution

Off by default; the Android app turns all three on.

- `NFS_WIDE=auto` (or a width): the video mode becomes that wide at 480 lines,
  and `src/native.c` passes the width to the game's mode search, so the HUD is
  laid out for it. The game passes aspect 4:3 to its perspective cameras
  whatever the width, so the same file passes them a wider field of view
  (the matrix and object culling both derive from it): in a race more is seen
  at the sides; in the front end (car showroom) the 3D goes into the same 4:3
  area as the menu. Menus, loading screens and movies stay 4:3, centred.
  To check a change here, compare car shapes against a 640 run, not only the
  scenery.
  Known: the sun is still drawn narrower than tall in a wide picture.
- `NFS_SCALE=auto` (or 1..4): renders that many pixels per game pixel.
- `NFS_FPS=1`: frame counter at the left edge, for debugging.

The community patches `n2spuwidescreen101.zip` and `nfs5verok106.zip` are
Windows DLL/EXE replacements and are not used.
