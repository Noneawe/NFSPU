# NFS Porsche Unleashed: native port for Linux, R36S and Android

A static recompilation of *Need for Speed: Porsche Unleashed* (PC, 2000). The x86 code of
`Porsche.exe` is translated to C with [pcrecomp](https://github.com/sp00nznet/pcrecomp) and built
into a native program. A small Win32 runtime stands in for Windows, and `src/thrash.c` replaces the
game's Direct3D 7 driver with OpenGL ES 2.

**You need your own copy of the game.** This repository holds no game files and no translated code.

| Platform | State |
|---|---|
| Linux x86-64 | menus, quick race, pause menu |
| R36S (ArkOS, RK3326) | playable; about 16-30 ms per frame on the tracks measured |
| Android 10+ | playable, touch pad overlay, widescreen |

## Screenshots

### Linux
| | |
|---|---|
| ![Main menu](docs/img/linux-menu.jpg) | ![Race](docs/img/linux-race.jpg) |
| ![Pause menu](docs/img/linux-pause.jpg) | |

### R36S
| | | |
|---|---|---|
| ![Car selection](docs/img/r36s-garage.jpg) | ![Start](docs/img/r36s-road.jpg) | ![Race](docs/img/r36s-race.jpg) |

### Android (widescreen)
| | |
|---|---|
| ![Coast road](docs/img/android-race.jpg) | ![Sunset](docs/img/android-race2.jpg) |

## Install a release

A release holds two files. Neither holds game data.

| File | For |
|---|---|
| `nfspu-portmaster.zip` | R36S and other aarch64 PortMaster handhelds |
| `nfspu.apk` | Android, arm64-v8a and x86_64 (debug-signed) |

Both need your game added once. Do steps 1-2 of *Prepare the game* below, then:

    tools/add_game.py nfspu-portmaster.zip nfspu.zip

`nfspu.zip` now holds your game and its registry file. **Keep it to yourself.**

### R36S
1. Unpack `nfspu.zip` into the `ports` folder of the card (`/roms/ports/`).
2. Start **NFS Porsche Unleashed** from the Ports menu. The log is `ports/nfspu/log.txt`.
3. To update later, replace only `ports/nfspu/nfspu.aarch64`. Unpacking the whole zip again
   overwrites your saves (`game/SaveData`).

### Android
1. Install `nfspu.apk` (`adb install -r nfspu.apk`, or open the file on the phone).
2. Copy `nfspu.zip` to the phone.
3. On first start choose `nfspu.zip`. The app unpacks it (about 550 MB).

## Controls

### Handheld and Android (same layout)

| Button | Race | Menu and pause menu |
|---|---|---|
| Left stick | steer | move pointer |
| D-Pad | up: hazard lights; left/right: turn signals; down: reset car | move pointer |
| R2 / L2 | accelerate / brake and reverse | |
| R1 / L1 | shift up / down | |
| A | horn | click |
| B | hand brake | back |
| X | camera | |
| Y | rear view mirror | type a letter (player name) |
| R3 | lights | |
| Right stick | look left, right, behind | move pointer |
| Start | pause | back |
| Select + Start | quit without saving | quit without saving |

Holding Select during a race turns the pad into the menu pointer.

**First start:** choose "create player", press Y once or more to type a name **before** you pick a
driver portrait (the portrait takes the focus from the name field; click the field to get it back),
pick a portrait and click "done".

**Analog steering:** the left stick is also a joystick named "Gamepad". In Options, Controllers bind
"joystick 1x axis" to steer left and steer right. Leave that screen and the game through their own
exit buttons, or the binding is not saved.

On Android the on-screen pad is hidden when a real gamepad is connected at start. Touches outside
the controls are mouse clicks. The Back button is Start.

### Linux
Keyboard and mouse, with the game's own default keys (see Options, Controllers). A connected
gamepad works as above.

## Build your own

All commands run from the repository root. Tested on Ubuntu.

### Prepare the game

The scripts expect the Advanced Installer edition of the game. `tools/lift.py` was written for
this `Porsche.exe`:

    sha256  e4684948ca9bfb552a0fc0eeb7024a13bfe67f2e40ebb6ba121ae6a81dd166bb

Other builds of the executable are not supported.

    sudo apt install gcc pkg-config python3-venv msitools zip \
        libsdl2-dev libsdl2-ttf-dev libgles2 fonts-liberation

1. Unpack the installer (nothing is executed):

        mkdir -p work/installer work/tree work/install work/analysis
        python3 tools/extract_advinst.py /path/to/your-installer.exe work/installer
        msiextract -C work/tree work/installer/NFSPU.msi
        cp -a "work/tree/APPDIR:./." work/install/
        sha256sum work/install/Porsche.exe

2. Export the registry table:

        msiinfo export work/installer/NFSPU.msi Registry > work/analysis/registry.tsv

3. `tools/add_game.py` now has everything it needs. To build from source, continue with the
   function catalogue and the translation to C (a few minutes):

        python3 -m venv work/venv
        work/venv/bin/pip install capstone pefile
        work/venv/bin/python tools/pcrecomp/tools/disasm/disasm32.py work/install/Porsche.exe \
            -o work/analysis/porsche_functions.json
        work/venv/bin/python tools/lift.py

   The translated code appears in `work/gen`.

### Linux

    tools/linux/build.sh
    BIN=$PWD/dist/linux/nfspu ./run.sh

Without root, SDL2_ttf can be unpacked into `tools/sysroot/usr`; `tools/env.sh` picks it up.

### R36S

Needs Docker and `binutils-aarch64-linux-gnu`.

    docker build -t nfs4-arm64-builder:20.04 tools/r36s

The binary links against the console's own SDL2. Copy two things into `tools/sysroot-arm`:

    mkdir -p tools/sysroot-arm/lib tools/sysroot-arm/include/SDL2
    scp ark@CONSOLE:/usr/lib/aarch64-linux-gnu/libSDL2-2.0.so.0 \
        ark@CONSOLE:/usr/lib/aarch64-linux-gnu/libSDL2_ttf-2.0.so.0 tools/sysroot-arm/lib/
    ln -s libSDL2-2.0.so.0 tools/sysroot-arm/lib/libSDL2.so
    ln -s libSDL2_ttf-2.0.so.0 tools/sysroot-arm/lib/libSDL2_ttf.so
    # headers: include/*.h of the SDL2 release with the console's version (2.32.10 here),
    # plus SDL_ttf.h from SDL2_ttf, into tools/sysroot-arm/include/SDL2/

Then:

    tools/r36s/build.sh
    tools/r36s/package.sh --release          # dist/release/nfspu-portmaster.zip, no game data
    tools/add_game.py dist/release/nfspu-portmaster.zip nfspu.zip

To write straight to a mounted card instead: `python3 tools/make_reg.py`, then
`tools/r36s/deploy_sd.sh /run/media/$USER/EASYROMS`.

For a profile-guided build, build with `O=work/build-arm-pgo EXTRA=-fprofile-generate`, play a race
on the console with `GCOV_PREFIX` set, copy the `.gcda` files to `work/build-arm-r36s/obj`, delete the
`*.o` files there (keep the `.gcda`) and build again. `docs/PERF_LOG_pl.md` has the details and the measured gain.

### Android

Needs the Android SDK (platform 35, build-tools 35.0.0, CMake 3.22.1), NDK 27.2.12479018, a JDK 17,
and the source releases of SDL2 2.32.10 and SDL2_ttf 2.22.0 (with `external/freetype`).

    SDL2_SRC=/path/to/SDL2-2.32.10 TTF_SRC=/path/to/SDL2_ttf-2.22.0 tools/android/build_apk.sh

The result is `dist/android/nfspu.apk`. Options in the app (set by `GameActivity`):

- `NFS_WIDE=auto`: the video mode takes the screen's proportions; menus and movies stay 4:3.
- `NFS_SCALE=auto`: renders several pixels per game pixel.
- `NFS_FPS=1`: frame counter at the left edge.

## Testing and debugging

- `NFS_SHOTS=<dir>`: save frames as PPM (`NFS_SHOTS_MS` sets the interval).
- `NFS_KEYS="14:click@320x353,66:Up/25"`: scripted input, `second:key[/held]`; clicks are in the
  640x480 picture; `pad:a`, `pad:righttrigger=1/6` drive a virtual controller.
- `tools/r36s/autotest.sh` runs a scripted test on the console.

## Layout

| Path | Contents |
|---|---|
| `src/` | graphics (`thrash.c`), pad (`pad.c`), hooks (`native.c`), missing imports (`shims.c`) |
| `tools/pcrecomp/` | the lifter and runtime, with local changes |
| `tools/linux`, `tools/r36s`, `tools/android` | build and packaging per platform |
| `work/`, `dist/` | your game, translated code and builds; ignored by git |

## Known issues

- Android widescreen: the sun is drawn narrower than tall.
- The rear view mirror has not been checked in widescreen.
- Multiplayer is not tested.
- Android devices with 16 KB pages are not tested.
- The Android app has no render thread and no profile-guided build.

## Credits and licences

- [sp00nznet/pcrecomp](https://github.com/sp00nznet/pcrecomp) (MIT), commit
  `5c61db4c98cded9c79acb5ff98dea9b907527f4b`: the source repository that made this recompilation
  possible. `tools/pcrecomp` is a copy with local changes in `runtime/`.
- [SDL2](https://libsdl.org) and SDL_ttf (zlib), FreeType (FTL), Liberation fonts (OFL 1.1).
- EA Canada, for the game.

The port's own code is under the MIT licence (`LICENSE`). Third-party terms are in `NOTICE`.

**Legal note.** Built binaries contain code translated from Electronic Arts' executable. No licence
in this repository covers that part. Keep the binaries and packages for your own use with your own
copy, and keep the repository and its releases private. Need for Speed is a trademark of Electronic
Arts; Porsche is a trademark of Dr. Ing. h.c. F. Porsche AG. This project is not affiliated with
either.
