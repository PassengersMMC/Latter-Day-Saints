#!/bin/bash
# usage: tools/unreal/run_fx_shots.sh <spec.json> [map] [log name] [--assets]   (takes the editor lock; shots -> Saved/Screenshots/FX/)
cd "$(dirname "$0")/../.." || exit 1
E="/c/Program Files/Epic Games/UE_5.9/Engine/Binaries/Win64"
W="$(pwd -W | tr / '\\')"
LOG="${3:-FxShots.txt}"
until mkdir "Saved/.editor_lock" 2>/dev/null; do sleep 15; done
if [ "$5" = "--build" ]; then
  powershell -NoProfile -ExecutionPolicy Bypass -File tools/build_editor.ps1 > Saved/fx_build.log 2>&1 || { echo BUILD FAILED; rmdir "Saved/.editor_lock"; exit 1; }
fi
if [ "$4" = "--assets" ]; then
  timeout 1800 "$E/UnrealEditor.exe" "$W\\LatterDaySaints.uproject" "-ExecCmds=py $W\\tools\\unreal\\build_fx_assets.py" -nosplash -unattended -log=FxAssets.txt
fi
rm -f Saved/Screenshots/WindowsEditor/LDS_fx_*.png
LDS_FX="$1" LDS_FX_MAP="${2:-L_Sandbox}" timeout 1800 "$E/UnrealEditor.exe" "$W\\LatterDaySaints.uproject" "-ExecCmds=py $W\\tools\\unreal\\pie_fx_shots.py" -nosplash -unattended -log="$LOG"
mkdir -p Saved/Screenshots/FX
cp Saved/Screenshots/WindowsEditor/LDS_fx_*.png Saved/Screenshots/FX/ 2>/dev/null
rmdir "Saved/.editor_lock"
