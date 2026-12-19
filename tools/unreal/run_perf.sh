#!/bin/bash
# usage: tools/unreal/run_perf.sh <tag> ["base cmds ;-separated"] [variants.json]; waits for the editor lock, polls VRAM into Saved/PerfValley/<tag>_vram.txt
cd "$(dirname "$0")/../.." || exit 1
E="/c/Program Files/Epic Games/UE_5.9/Engine/Binaries/Win64"
W="$(pwd -W | tr / '\\')"
TAG=$1
mkdir -p Saved/PerfValley
until mkdir "Saved/.editor_lock" 2>/dev/null; do sleep 15; done
rm -f Saved/PerfValley/${TAG}_vram.txt
( while true; do nvidia-smi --query-gpu=memory.used,utilization.gpu --format=csv,noheader >> "Saved/PerfValley/${TAG}_vram.txt"; sleep 2; done ) &
POLL=$!
V=""; [ -n "$3" ] && V="$(cygpath -w "$(realpath "$3")")"
LDS_PERF_TAG=$TAG LDS_PERF_BASE="$2" LDS_PERF_VARIANTS="$V" LDS_PERF_LOCS="$LOCS" timeout 1800 "$E/UnrealEditor.exe" "$W\\LatterDaySaints.uproject" "-ExecCmds=py $W\\tools\\unreal\\perf_valley.py" -nosplash -unattended -log=Perf_$TAG.txt
kill $POLL
rmdir "Saved/.editor_lock"
