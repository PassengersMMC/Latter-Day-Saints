#!/bin/bash
# usage: LDS_ATMOS_VIEWS=spawn LDS_ATMOS_PRESETS=Night tools/unreal/run_atmos_pie.sh <logname>
cd "$(dirname "$0")/../.." || exit 1
E="/c/Program Files/Epic Games/UE_5.9/Engine/Binaries/Win64"; W="$(pwd -W | tr / '\\')"
until mkdir "Saved/.editor_lock" 2>/dev/null; do sleep 15; done
timeout 1800 "$E/UnrealEditor.exe" "$W\\LatterDaySaints.uproject" "-ExecCmds=py $W\\tools\\unreal\\pie_atmos.py" -nosplash -unattended -log=$1.txt
rmdir "Saved/.editor_lock"
mkdir -p Saved/Screenshots/Atmos; cp -f Saved/Screenshots/WindowsEditor/atmos_*.png Saved/Screenshots/Atmos/ 2>/dev/null
