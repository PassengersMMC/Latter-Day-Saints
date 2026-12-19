#!/bin/bash
# usage: tools/playtest/run_playtest.sh <script under tools/unreal, default playtest_survival.py> [label]
# Env passthrough: LDS_PT_WAVES LDS_PT_MINUTES LDS_PT_SHOT_EVERY LDS_PT_HOP_EVERY LDS_PT_WEAPONS. Takes the editor lock.
cd "$(dirname "$0")/../.." || exit 1
E="/c/Program Files/Epic Games/UE_5.9/Engine/Binaries/Win64"
W="$(pwd -W | tr / '\\')"
SCRIPT=${1:-playtest_survival.py}
TS=$(date +%Y%m%d_%H%M%S)
OUT="Saved/Playtest/${TS}${2:+_$2}"
mkdir -p "$OUT"
LOGN="Playtest_$TS.txt"
until mkdir "Saved/.editor_lock" 2>/dev/null; do sleep 15; done
START=$(date +%s)
LDS_PT_OUT="$W\\${OUT//\//\\}" timeout 2400 "$E/UnrealEditor.exe" "$W\\LatterDaySaints.uproject" "-ExecCmds=py $W\\tools\\unreal\\$SCRIPT" -nosplash -unattended -log=$LOGN
rmdir "Saved/.editor_lock"
python tools/playtest/report.py "$OUT" "Saved/Logs/$LOGN" "$START"
echo "report: $OUT/report.md"
