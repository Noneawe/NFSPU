#!/bin/sh
# Build work/build/nfspu (Linux x86-64, based guest memory).  Run tools/lift.py first.
set -e
cd "$(dirname "$0")"
[ -n "$SDL_LIBS" ] || . tools/env.sh      # cross builds bring their own SDL
SDL_CFLAGS="${SDL_CFLAGS:-$(pkg-config --cflags sdl2 SDL2_ttf)}"
export SDL_LIBS="${SDL_LIBS:-$(. tools/env.sh; pkg-config --libs sdl2 SDL2_ttf)}" ARCH
R=tools/pcrecomp/runtime
# CC, OPT (generated code), O (output dir) override; a change of flags needs a new O
export CC="${CC:-gcc}" OPT="${OPT:--O0}" O="${O:-work/build}"
mkdir -p $O/obj
FLAGS="-I$R/recomp32 -I$R/win32hle -Iwork/gen $SDL_CFLAGS $ARCH"
# generated code unoptimised (fast to build); -fwrapv: signed overflow wraps like x86
{
  for c in work/gen/*.c; do [ "$c" = work/gen/recomp_part.c ] || echo "$c $OPT -w"; done  # part.c: Windows DLL split only
  for c in $R/win32hle/*.c src/*.c; do
    case $c in *_selftest.c) continue;; esac
    [ "$OPT" = -O0 ] && echo "$c -O1" || echo "$c $OPT"
  done
} | xargs -P "$(nproc)" -L 1 sh -c 'c=$1; shift; o=$O/obj/$(basename "$c" .c).o
  [ "$o" -nt "$c" ] || $CC -fwrapv -fno-strict-aliasing -ffp-contract=off -g1 '"$FLAGS"' "$@" -c "$c" -o "$o" || exit 255' _
$CC $O/obj/*.o -o $O/nfspu $ARCH $SDL_LIBS -lpthread -lm
