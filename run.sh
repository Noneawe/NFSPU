#!/bin/sh
# Run the recompiled game. Extra env (SDL_VIDEODRIVER=dummy ...) passes through.
cd "$(dirname "$0")" && . tools/env.sh && cd work/install && { [ -f ../registry.reg ] || python3 ../../tools/make_reg.py; } && exec ${BIN:-../build/nfspu} "$PWD/Porsche.exe" ../registry.reg
