#!/bin/bash
# Usage: tools/unreal/run_i4.sh <spec.json> <logname>   (takes the editor lock; full editor PIE shot run)
cd "$(dirname "$0")/../.."
W="$(pwd -W)"; E="/c/Program Files/Epic Games/UE_5.9/Engine/Binaries/Win64"
until mkdir "Saved/.editor_lock" 2>/dev/null; do sleep 15; done
export LDS_I4_SPEC="$(cygpath -w "$(realpath "$1")")"
SCRIPT="${I4_SCRIPT:-$W/tools/unreal/i4_shots.py}"
timeout 1800 "$E/UnrealEditor.exe" "$W\\LatterDaySaints.uproject" "-ExecCmds=py $SCRIPT" -nosplash -unattended -log=$2.txt
rmdir "Saved/.editor_lock"
