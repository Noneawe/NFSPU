#!/bin/sh
# deploy_sd.sh <mounted roms partition of the R36S card>
# Copies game data, the ARM binary, registry, and Ports launcher.
set -e
ROMS=$(cd "${1:?mount point of the card roms partition}" && pwd)
cd "$(dirname "$0")/../.."
[ -d "$ROMS/ports" ] || { echo "no ports/ in $ROMS: wrong partition?" >&2; exit 1; }
D=$ROMS/ports/nfspu
mkdir -p "$D/game"
# no owners or modes: the card is FAT/exFAT
# settings and key bindings already on the card stay
skip=; [ -d "$D/game/SaveData" ] && skip=--exclude=./SaveData
(cd work/install && tar cf - $skip .) | tar xf - -C "$D/game" --no-same-owner --no-same-permissions
aarch64-linux-gnu-strip -o "$D/nfspu.aarch64" work/build-arm-r36s/nfspu
cp -r tools/r36s/port/. "$D/"
sed "s#Z:$(pwd | sed 's#/#\\\\#g')\\\\work\\\\install#Z:\\\\roms\\\\ports\\\\nfspu\\\\game#g" work/registry.reg > "$D/registry.reg"
cp "tools/r36s/NFS Porsche Unleashed.sh" "$ROMS/ports/"
sync
diff -rq -x SaveData work/install "$D/game" && grep -c 'roms.ports' "$D/registry.reg" && echo OK
