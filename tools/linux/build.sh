#!/bin/sh
# Optimised PC build into work/build-fast.
cd "$(dirname "$0")/../.." && . tools/env.sh && O=work/build-fast OPT=-O2 ARCH="-DRECOMP_MEM_BASE=0x200000000ull -DRECOMP_LOCAL_REGS -DRECOMP_X87_RING -DRECOMP_X87_LOCAL -fsigned-char -fwrapv -fno-strict-aliasing -ffp-contract=off -fno-pie -no-pie" ./build.sh && mkdir -p dist/linux && cp work/build-fast/nfspu dist/linux/nfspu
