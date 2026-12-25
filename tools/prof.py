#!/usr/bin/env python3
"""prof.py <samples> <nfspu binary> [maps]: self time per thread and symbol."""
import bisect, collections, struct, subprocess, sys
data = open(sys.argv[1], "rb").read()
syms = []
for line in subprocess.check_output(["nm", "-n", "--defined-only", sys.argv[2]], text=True).splitlines():
    a, kind, name = line.split(None, 2)
    if kind in "tTwW":
        syms.append((int(a, 16), name))
addr = [s[0] for s in syms]
maps = []
if len(sys.argv) > 3:
    for line in open(sys.argv[3]):
        f = line.split()
        if len(f) > 5 and "x" in f[1]:
            lo, hi = (int(x, 16) for x in f[0].split("-"))
            maps.append((lo, hi, f[5].rsplit("/", 1)[-1]))
def lib(pc):
    return next((n for lo, hi, n in maps if lo <= pc < hi), None)
def name(pc):
    if (lib(pc) or "nfspu").startswith("nfspu") is False:
        return "<library>"
    i = bisect.bisect(addr, pc) - 1
    return syms[i][1] if i >= 0 and pc < addr[-1] + 0x10000 else "<library>"
rows = [struct.unpack_from("<3Q", data, o) for o in range(0, len(data) - 23, 24)]
total = len(rows)
tids = collections.Counter(r[0] for r in rows)
print(total, "samples; threads:", tids.most_common(5))
flat = collections.Counter(name(r[1]) for r in rows)
for n, c in flat.most_common(30):
    print(f"{100 * c / total:5.1f}% {n}")
gen = sum(c for n, c in flat.items() if n.startswith("sub_"))
main = tids.most_common(1)[0][0]
mine = [r for r in rows if r[0] == main]
libs = collections.Counter(lib(r[1]) for r in mine if name(r[1]) == "<library>")
print("game thread, library samples:", [(n, f"{100 * c / len(mine):.1f}%") for n, c in libs.most_common(8)])
callers = collections.Counter((lib(r[1]), name(r[2])) for r in mine if name(r[1]) == "<library>")
for (l, n), c in callers.most_common(12):
    print(f"  {100 * c / len(mine):5.1f}% {l} <- {n}")
print(f"lifted game code: {100 * gen / total:.1f}%, libraries: {100 * flat['<library>'] / total:.1f}%")
for t, n in tids.most_common(5)[1:]:
    flat = collections.Counter((lib(r[1]) if name(r[1]) == "<library>" else name(r[1])) for r in rows if r[0] == t)
    print(f"thread {t} ({100 * n / total:.0f}% of samples):", [(s, f"{100 * c / n:.0f}%") for s, c in flat.most_common(5)])
