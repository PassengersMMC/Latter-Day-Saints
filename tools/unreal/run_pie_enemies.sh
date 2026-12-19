#!/bin/bash
# Usage: tools/unreal/run_pie_enemies.sh <type[:count[:extra env]]>...   e.g. hound:3 brute ruffian
# Takes the editor lock once for the whole batch; BUILD=1 builds the editor target first (log: Saved/Logs/LDSEnemy_build.txt).
# Extra env (LDS_DIST, LDS_TIMES, LDS_POSE, ...) is passed through; see pie_enemies.py. Logs: Saved/Logs/LDSEnemy_<type>.txt
cd "$(dirname "$0")/../.."
E="/c/Program Files/Epic Games/UE_5.9/Engine/Binaries/Win64"
W="$(pwd -W | tr '/' '\\')"
until mkdir "Saved/.editor_lock" 2>/dev/null; do sleep 15; done
if [ "${BUILD:-0}" = "1" ]; then
  powershell -NoProfile -ExecutionPolicy Bypass -File tools/build_editor.ps1 > "Saved/Logs/LDSEnemy_build.txt" 2>&1 || { echo "build failed"; rmdir "Saved/.editor_lock"; exit 1; }
fi
for spec in "$@"; do
  IFS=: read -r type count <<< "$spec"
  LDS_ENEMY=$type LDS_COUNT=${count:-1} LDS_TAG=$type timeout 900 "$E/UnrealEditor.exe" "$W\\LatterDaySaints.uproject" "-ExecCmds=py $W\\tools\\unreal\\pie_enemies.py" -nosplash -unattended -log=LDSEnemy_$type.txt
done
rmdir "Saved/.editor_lock"
