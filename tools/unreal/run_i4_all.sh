#!/bin/bash
# One lock hold for a whole I4 cycle:  run_i4_all.sh <tag> [before.json] [after.json]
#   1. before.json shots (old build)  2. editor build  3. tools/unreal/rebuild_mats.py (LDS_REBUILD from env)  4. after.json shots
cd "$(dirname "$0")/../.."
W="$(pwd -W)"; E="/c/Program Files/Epic Games/UE_5.9/Engine/Binaries/Win64"
TAG="$1"; BEFORE="$2"; AFTER="$3"
until mkdir "Saved/.editor_lock" 2>/dev/null; do sleep 5; done
trap 'rmdir Saved/.editor_lock' EXIT
shots() {
  export LDS_I4_SPEC="$(cygpath -w "$(realpath "$1")")"
  timeout 1800 "$E/UnrealEditor.exe" "$W\\LatterDaySaints.uproject" "-ExecCmds=py $W/tools/unreal/i4_shots.py" -nosplash -unattended -log=$2.txt
}
[ -n "$BEFORE" ] && shots "$BEFORE" "${TAG}_before"
# GATE=1: wait for Saved/i4/go_<tag> (the agent's edits are finished) before building
if [ -n "$GATE" ]; then until [ -f "Saved/i4/go_${TAG}" ]; do sleep 5; done; fi
if [ -z "$NOBUILD" ]; then
  powershell -NoProfile -ExecutionPolicy Bypass -File tools/build_editor.ps1 > "Saved/i4/${TAG}_build.txt" 2>&1; echo "build exit $?" >> "Saved/i4/${TAG}_build.txt"
fi
if [ -n "$LDS_REBUILD" ] || [ -n "$REBUILD" ]; then
  timeout 1800 "$E/UnrealEditor.exe" "$W\\LatterDaySaints.uproject" "-ExecCmds=py $W/tools/unreal/rebuild_mats.py" -nosplash -unattended -log=${TAG}_mats.txt
fi
[ -n "$AFTER" ] && shots "$AFTER" "${TAG}_after"
echo ALLDONE > "Saved/i4/${TAG}.done"
