#!/bin/bash
# autotest.sh <seconds> <NFS_KEYS> [VAR=value...]: run on the console's screen with
# EmulationStation stopped; everything is put back on exit.  Shots in ../shots.
# BIN=../nfspu.nopgo selects the binary (path relative to game/).
cd /roms/ports/nfspu || exit 1
govs="/sys/devices/system/cpu/cpufreq/policy0/scaling_governor /sys/class/devfreq/ff400000.gpu/governor /sys/class/devfreq/dmc/governor"
declare -A old
restore() {
  for g in "${!old[@]}"; do echo "${old[$g]}" | sudo -n tee "$g" >/dev/null; done
  sudo -n systemctl start emulationstation
  echo restored
}
trap restore EXIT
trap '' HUP
for g in $govs; do old[$g]=$(cat "$g"); echo performance | sudo -n tee "$g" >/dev/null; done
sudo -n systemctl stop emulationstation
secs=$1 keys=$2; shift 2
mkdir -p shots; rm -f shots/*.ppm
cd game
env NFS_FULLSCREEN=1 NFS_SHOTS=../shots NFS_SHOTS_MS=8000 NFS_KEYS="$keys" "$@" timeout "$secs" "${BIN:-../nfspu.aarch64}" "$PWD/Porsche.exe" ../registry.reg > ../test.log 2>&1
echo "exit $?"
