#!/bin/bash
# usage: tools/unreal/reimport_tables.sh   (takes the editor lock; re-imports Data/*.csv as DataTables headless)
cd "$(dirname "$0")/../.." || exit 1
E="/c/Program Files/Epic Games/UE_5.9/Engine/Binaries/Win64"
W="$(pwd -W | tr / '\\')"
until mkdir "Saved/.editor_lock" 2>/dev/null; do sleep 15; done
timeout 900 "$E/UnrealEditor-Cmd.exe" "$W\\LatterDaySaints.uproject" -run=pythonscript "-script=$W\\tools\\unreal\\import_data_tables.py" -unattended -nop4 -nosplash -stdout -FullStdOutLogOutput 2>&1 | grep -E "\[data\]"
rmdir Saved/.editor_lock
