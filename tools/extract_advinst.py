#!/usr/bin/env python3
"""Unpack an Advanced Installer EXE (ADVINSTSFX) without running it."""
import os, struct, sys

exe, out = sys.argv[1], sys.argv[2]
with open(exe, "rb") as f:
    d = f.read()
assert d.rstrip(b"\0").endswith(b"ADVINSTSFX"), "not an Advanced Installer EXE"
for name in ("NFSPU.msi", "NFSPU1.cab", "NFSPU.ini"):
    at = d.rfind(name.encode("utf-16le"))
    size, off, length = struct.unpack_from("<III", d, at - 12)
    assert length == len(name) and off + size <= len(d), name
    # the first 512 bytes of each member are stored inverted
    head = bytes(b ^ 0xFF for b in d[off:off + min(size, 512)])
    if name.endswith(".ini") and not head.startswith((b"\xff\xfe", b"[")):
        head = d[off:off + len(head)]
    with open(os.path.join(out, name), "wb") as f:
        f.write(head + d[off + len(head):off + size])
    print(name, size)
