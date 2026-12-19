#!/bin/bash
# build + (optionally rebuild assets) + PIE shots under ONE editor lock. usage: [ASSETS=1] LDS_ATMOS_SPEC=.. tools/unreal/run_atmos_all.sh <logname>
cd "$(dirname "$0")/../.." || exit 1
E="/c/Program Files/Epic Games/UE_5.9/Engine/Binaries/Win64"; W="$(pwd -W | tr / '\\')"
until mkdir "Saved/.editor_lock" 2>/dev/null; do sleep 15; done
powershell -NoProfile -ExecutionPolicy Bypass -File tools/build_editor.ps1 > Saved/atmos_build.log 2>&1; rc=$?
echo "build rc=$rc"; grep -E "error" Saved/atmos_build.log | head -5 | cut -c1-300
if [ $rc = 0 ]; then
  if [ -n "$ASSETS" ]; then
    timeout 1200 "$E/UnrealEditor-Cmd.exe" "$W\\LatterDaySaints.uproject" -run=pythonscript "-script=$W\\tools\\unreal\\build_atmos_assets.py" -AllowCommandletRendering -unattended -nop4 -nosplash -stdout -FullStdOutLogOutput > Saved/atmos_assets.log 2>&1
    grep -E "\[atmos\]|Error:" Saved/atmos_assets.log | grep -v "Failed to load" | head -10 | cut -c1-250
  fi
  timeout 1800 "$E/UnrealEditor.exe" "$W\\LatterDaySaints.uproject" "-ExecCmds=py $W\\tools\\unreal\\pie_atmos.py" -nosplash -unattended -log=$1.txt
fi
rmdir "Saved/.editor_lock"
mkdir -p Saved/Screenshots/Atmos; cp -f Saved/Screenshots/WindowsEditor/atmos_*.png Saved/Screenshots/Atmos/ 2>/dev/null
echo finished
