#!/usr/bin/env python3
"""MSI Registry table (work/analysis/registry.tsv) -> win32hle registry file."""
import os
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def registry(game):
    """The registry file text for a game installed at the Windows path `game`."""
    with open(os.path.join(root, "work/analysis/registry.tsv"), encoding="cp1252") as f:
        rows = [l.rstrip("\r\n").split("\t") for l in f][3:]
    lines = []
    for r in rows:
        _, hive, key, name, value, _ = r
        hives = {"1": "HKEY_CURRENT_USER", "2": "HKEY_LOCAL_MACHINE"}
        if hive not in hives or not name:
            continue
        value = value.replace("[WindowsVolume]Games\\NEEDFO~1", game)
        if name == "CD Drive":
            value = game + "\\"
        kind, value = ("dword", value[1:]) if value[:1] == "#" and value[1:].isdigit() else ("sz", value)
        lines.append(f"{hives[hive]}\\{key}\\{name}={kind}:{value}\n")
    return "".join(lines)


if __name__ == "__main__":
    with open(os.path.join(root, "work/registry.reg"), "w") as out:
        out.write(registry("Z:" + os.path.join(root, "work/install").replace("/", "\\")))
