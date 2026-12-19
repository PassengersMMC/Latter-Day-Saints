#!/bin/bash
# usage: [ASSETS=1] [BUILD=1] tools/unreal/run_fx_shots.sh "<spec.json|Map|LogName>" ...
#   takes the editor lock once, optionally builds and rebuilds /Game/FX, then runs each PIE session. Shots -> Saved/Screenshots/FX/
cd "$(dirname "$0")/../.." || exit 1
E="/c/Program Files/Epic Games/UE_5.9/Engine/Binaries/Win64"
W="$(pwd -W | tr / '\\')"
until mkdir "Saved/.editor_lock" 2>/dev/null; do sleep 15; done
if [ -n "$BUILD" ]; then
  powershell -NoProfile -ExecutionPolicy Bypass -File tools/build_editor.ps1 > Saved/fx_build.log 2>&1 || { echo BUILD FAILED; rmdir "Saved/.editor_lock"; exit 1; }
fi
if [ -n "$ASSETS" ]; then
  timeout 1800 "$E/UnrealEditor.exe" "$W\\LatterDaySaints.uproject" "-ExecCmds=py $W\\tools\\unreal\\build_fx_assets.py" -nosplash -unattended -log=FxAssets.txt
fi
mkdir -p Saved/Screenshots/FX
for ENTRY in "$@"; do
  IFS="|" read -r SPEC MAP LOG <<< "$ENTRY"
  rm -f Saved/Screenshots/WindowsEditor/LDS_fx_*.png
  LDS_FX="$(cygpath -m "$SPEC")" LDS_FX_MAP="${MAP:-L_Sandbox}" timeout 1800 "$E/UnrealEditor.exe" "$W\\LatterDaySaints.uproject" "-ExecCmds=py $W\\tools\\unreal\\pie_fx_shots.py" -nosplash -unattended -log="${LOG:-FxShots}.txt"
  cp Saved/Screenshots/WindowsEditor/LDS_fx_*.png Saved/Screenshots/FX/ 2>/dev/null
done
rmdir "Saved/.editor_lock"
