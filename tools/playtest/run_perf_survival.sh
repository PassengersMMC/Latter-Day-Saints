#!/bin/bash
# usage: tools/playtest/run_perf_survival.sh [label]  (takes the editor lock). Time-resolved survival profile.
cd "$(dirname "$0")/../.." || exit 1
E="/c/Program Files/Epic Games/UE_5.9/Engine/Binaries/Win64"
W="$(pwd -W | tr / '\\')"
TS=$(date +%Y%m%d_%H%M%S); OUT="Saved/Playtest/psurv_${TS}${1:+_$1}"; mkdir -p "$OUT"
until mkdir "Saved/.editor_lock" 2>/dev/null; do sleep 15; done
timeout 1500 "$E/UnrealEditor.exe" "$W\\LatterDaySaints.uproject" "-ExecCmds=py $W\\tools\\unreal\\perf_survival.py" -nosplash -unattended -log=PerfSurv_$TS.txt
rmdir "Saved/.editor_lock"
python tools/unreal/perf_survival.py "Saved/Logs/PerfSurv_$TS.txt" "$OUT"
