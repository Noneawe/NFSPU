#!/bin/sh
# tools/r36s/package.sh            dist/r36s/nfspu.zip: the Ports folder in
#                                  dist/r36s/ports (with your game data) and the
#                                  current binary.
# tools/r36s/package.sh --release  dist/release/nfspu-portmaster.zip: the same
#                                  without any game file, safe to attach to a
#                                  release. tools/add_game.py adds your game.
set -e
cd "$(dirname "$0")/../.."
STRIP=${STRIP:-aarch64-linux-gnu-strip}
if [ "$1" = --release ]; then
    P=work/release-port
    rm -rf "$P"
    mkdir -p "$P/nfspu/game" dist/release
    echo "No game files here. Run tools/add_game.py from the project on this zip to add your own game." \
        > "$P/nfspu/game/PUT_GAME_FILES_HERE.txt"
    OUT=dist/release/nfspu-portmaster.zip
else
    P=dist/r36s/ports
    [ -d "$P/nfspu/game" ] || { echo "no $P/nfspu/game: add the game data first (tools/add_game.py)" >&2; exit 1; }
    OUT=dist/r36s/nfspu.zip
fi
$STRIP -o "$P/nfspu/nfspu.aarch64" work/build-arm-r36s/nfspu
cp -r tools/r36s/port/. "$P/nfspu/"
cp LICENSE "$P/nfspu/licenses/LICENSE-nfspu.txt"
cp NOTICE "$P/nfspu/licenses/NOTICE.txt"
cp "tools/r36s/NFS Porsche Unleashed.sh" "$P/"
rm -f "$OUT.new"
(cd "$P" && zip -qr "$OLDPWD/$OUT.new" .)
mv "$OUT.new" "$OUT"
[ "$1" = --release ] || cp "$P/nfspu/nfspu.aarch64" dist/r36s/nfspu.aarch64
ls -l "$OUT"
