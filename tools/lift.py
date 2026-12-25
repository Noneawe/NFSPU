#!/usr/bin/env python3
"""Lift work/install/Porsche.exe to C in work/gen (generated code, keep it private)."""
import os, sys
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
for d in ("lift", "pe", "disasm"):
    sys.path.insert(0, os.path.join(root, "tools/pcrecomp/tools", d))
from drive32 import lift_image

out = os.path.join(root, "work/gen")
import pefile

exe = os.path.join(root, "work/install/Porsche.exe")


def reloc_seeds(path):
    """Code addresses the relocation table names that the catalog can miss
    (static initialisers, callbacks)."""
    pe = pefile.PE(path)
    base, img = pe.OPTIONAL_HEADER.ImageBase, pe.get_memory_mapped_image()
    text = pe.sections[0]
    lo, hi = base + text.VirtualAddress, base + text.VirtualAddress + text.Misc_VirtualSize
    seeds = set()
    for block in pe.DIRECTORY_ENTRY_BASERELOC:
        for r in block.entries:
            if r.type != 3:
                continue
            t = int.from_bytes(img[r.rva:r.rva + 4], "little")
            if not lo <= t < hi:
                continue
            # from code: only what looks like a function start, not a jump table
            if lo <= base + r.rva < hi and (t % 16 or img[t - base - 1] not in (0x90, 0xCC, 0xC3)):
                continue
            seeds.add(t)
    return seeds


seeds = reloc_seeds(exe)
assert 0x004A5610 in seeds  # a static initialiser the catalog missed
stats, entries = lift_image(exe, os.path.join(root, "work/analysis/porsche_functions.json"), out, seeds=seeds)
with open(os.path.join(out, "recomp_dispatch.c"), "w") as f:
    f.write('#include "recomp_types.h"\n\n')
    f.writelines(f"void sub_{a:08X}(void);\n" for a in entries)
    f.write("\nconst recomp_dispatch_entry_t recomp_dispatch_table[] = {\n")
    f.writelines(f"    {{ 0x{a:08X}u, sub_{a:08X} }},\n" for a in entries)
    f.write(f"}};\nconst uint32_t recomp_dispatch_count = {len(entries)};\n")
with open(os.path.join(out, "recomp_funcs.h"), "w") as f:
    f.write("#pragma once\n")
    f.writelines(f"void sub_{a:08X}(void);\n" for a in entries)
print(stats)
# src/native.c stands in front of these (NFS_NATIVE, NFS_WIDE); same line, so PGO data still fits the rest
import glob, re
for f in glob.glob(os.path.join(out, "recomp_[0-9]*.c")):
    s = open(f).read()
    t = re.sub(r"^void (sub_(?:00539F50|0053A6C0|005376C0|005392D0|005391B0))\(void\)(?=\s*\{)", r"void \1_lifted(void)", s, flags=re.M)
    if t != s:
        open(f, "w").write(t)
