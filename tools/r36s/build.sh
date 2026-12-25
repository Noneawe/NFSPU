#!/bin/sh
# Cross-build for the R36S (aarch64, glibc 2.30) into work/build-arm/nfspu.
# Needs the Ubuntu 20.04 cross image and the console's SDL2 libs in
# tools/sysroot-arm/lib (scp them from /usr/lib/aarch64-linux-gnu).
cd "$(dirname "$0")/../.." || exit 1
# PGO: the .gcda files beside the objects in $O/obj are used when present
exec docker run --rm -u "$(id -u):$(id -g)" -v "$PWD:/src" -w /src \
    -e CC=aarch64-linux-gnu-gcc -e OPT=-O2 -e O="${O:-work/build-arm-r36s}" \
    -e ARCH="-mcpu=cortex-a35 -fsigned-char -fno-pie -no-pie -DRECOMP_MEM_BASE=0x200000000ull -DRECOMP_LOCAL_REGS -DRECOMP_X87_RING -DRECOMP_X87_LOCAL ${EXTRA--fprofile-use -fprofile-correction -Wno-missing-profile -Wno-coverage-mismatch}" \
    -e SDL_CFLAGS="-Itools/sysroot-arm/include -Itools/sysroot-arm/include/SDL2 -D_REENTRANT" \
    -e SDL_LIBS="-Ltools/sysroot-arm/lib -lSDL2 -lSDL2_ttf -Wl,--allow-shlib-undefined" \
    nfs4-arm64-builder:20.04 ./build.sh
