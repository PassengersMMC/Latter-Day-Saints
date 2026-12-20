#!/bin/bash
# Usage: tools/unreal/run_ed.sh <script.py> <logname>  (editor lock, full editor, script must quit_editor itself)
cd "$(dirname "$0")/../.."
W="$(pwd -W)"; E="/c/Program Files/Epic Games/UE_5.9/Engine/Binaries/Win64"

timeout 1800 "$E/UnrealEditor.exe" "$W\\LatterDaySaints.uproject" "-ExecCmds=py $W/$1" -nosplash -unattended -log=$2.txt

