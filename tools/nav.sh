#!/bin/bash
# nav.sh <name> <seconds> <NFS_KEYS>: unattended run, montage of the last 12 shots
cd "$(dirname "$0")/.." && mkdir -p work/screenshots && rm -rf "$PWD/work/nav/${1:?name}" && mkdir -p "work/nav/$1"
SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy NFS_KEYS="$3" NFS_SHOTS="$PWD/work/nav/$1" timeout "$2" ./run.sh > work/run.log 2>&1
echo "exit $?"; grep -E 'ICALL|FATAL' work/run.log | sort | uniq -c
montage -label '%t' $(ls work/nav/$1/*.ppm | tail -12) -tile 4x -geometry 320x240+2+2 work/screenshots/nav.png
