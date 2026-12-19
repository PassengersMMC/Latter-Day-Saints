#!/bin/bash
# usage: tools/playtest/run_scan.sh [label]   env: LDS_SCAN_STEP LDS_SCAN_X LDS_SCAN_Y   (takes the editor lock)
cd "$(dirname "$0")/../.." || exit 1
E="/c/Program Files/Epic Games/UE_5.9/Engine/Binaries/Win64"
W="$(pwd -W | tr / '\\')"
TS=$(date +%Y%m%d_%H%M%S); OUT="Saved/Playtest/scan_${TS}${1:+_$1}"; mkdir -p "$OUT"
until mkdir "Saved/.editor_lock" 2>/dev/null; do sleep 15; done
LDS_SCAN_OUT="$W\\${OUT//\//\\}" timeout 2400 "$E/UnrealEditor.exe" "$W\\LatterDaySaints.uproject" "-ExecCmds=py $W\\tools\\unreal\\scan_map_holes.py" -nosplash -unattended -log=Scan_$TS.txt
rmdir "Saved/.editor_lock"
python tools/unreal/scan_heatmap.py "$OUT" && echo "scan: $OUT"
