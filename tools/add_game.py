#!/usr/bin/env python3
"""Put your own game into the release package.

    tools/add_game.py nfspu-portmaster.zip nfspu.zip [game dir, default work/install]

The result installs on the handheld and is the file the Android app asks for.
It holds game data: keep it to yourself."""
import os, sys, zipfile
from make_reg import registry, root

src, dst = sys.argv[1], sys.argv[2]
game = sys.argv[3] if len(sys.argv) > 3 else os.path.join(root, "work/install")
if not os.path.isfile(os.path.join(game, "Porsche.exe")):
    sys.exit(f"no Porsche.exe in {game}")
with zipfile.ZipFile(src) as a, zipfile.ZipFile(dst, "w", zipfile.ZIP_DEFLATED) as b:
    for i in a.infolist():
        if not i.filename.startswith("nfspu/game/"):
            b.writestr(i, a.read(i))
    for dirpath, dirs, files in os.walk(game):
        dirs[:] = [d for d in dirs if d != "#Crack"]
        for name in files:
            path = os.path.join(dirpath, name)
            b.write(path, "nfspu/game/" + os.path.relpath(path, game))
    # the launcher rewrites the card's directory in these paths at every start
    b.writestr("nfspu/registry.reg", registry(r"Z:\roms\ports\nfspu\game"))
print(dst)
