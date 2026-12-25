#!/bin/bash
# PORTMASTER: nfspu.zip, NFS Porsche Unleashed.sh

XDG_DATA_HOME=${XDG_DATA_HOME:-$HOME/.local/share}

if [ -d "/opt/system/Tools/PortMaster/" ]; then
  controlfolder="/opt/system/Tools/PortMaster"
elif [ -d "/opt/tools/PortMaster/" ]; then
  controlfolder="/opt/tools/PortMaster"
elif [ -d "$XDG_DATA_HOME/PortMaster/" ]; then
  controlfolder="$XDG_DATA_HOME/PortMaster"
else
  controlfolder="/roms/ports/PortMaster"
fi

source $controlfolder/control.txt
[ -f "${controlfolder}/mod_${CFW_NAME}.txt" ] && source "${controlfolder}/mod_${CFW_NAME}.txt"
get_controls

GAMEDIR=/$directory/ports/nfspu
BINARY=nfspu.${DEVICE_ARCH}

cd "$GAMEDIR/game" || exit 1

> "$GAMEDIR/log.txt" && exec > >(tee "$GAMEDIR/log.txt") 2>&1

if [ ! -f Porsche.exe ] || [ ! -f ../registry.reg ]; then
  echo "Game files are missing: see nfspu/README.md and the project README (tools/add_game.py)."
  sleep 5
  exit 1
fi

# the registry holds absolute paths: follow the card the port is on
d=${directory//\//\\\\}
sed -i "s#Z:.*\\\\ports\\\\nfspu#Z:\\\\$d\\\\ports\\\\nfspu#g" ../registry.reg

# full clocks while the game runs, the old governors afterwards
govs="/sys/devices/system/cpu/cpufreq/policy0/scaling_governor /sys/class/devfreq/ff400000.gpu/governor /sys/class/devfreq/dmc/governor"
declare -A old
restore() { for g in "${!old[@]}"; do echo "${old[$g]}" | $ESUDO tee "$g" >/dev/null; done; }
trap restore EXIT
for g in $govs; do
  [ -e "$g" ] && old[$g]=$(cat "$g") && echo performance | $ESUDO tee "$g" >/dev/null
done

export SDL_GAMECONTROLLERCONFIG="$sdl_controllerconfig"
export NFS_FULLSCREEN=1
[ -d "$GAMEDIR/shots" ] && export NFS_SHOTS="$GAMEDIR/shots" NFS_SHOTS_MS=10000

$ESUDO chmod +x "$GAMEDIR/$BINARY"
$GPTOKEYB2 "$BINARY" > /dev/null 2>&1 &
pm_platform_helper "$GAMEDIR/$BINARY"
"$GAMEDIR/$BINARY" "$PWD/Porsche.exe" ../registry.reg

pm_finish
