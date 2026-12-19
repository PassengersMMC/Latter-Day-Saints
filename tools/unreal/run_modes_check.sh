#!/bin/bash
# usage: tools/unreal/run_modes_check.sh   (env LDS_MODES=rig,monsters,explore,walks to pick)
# Plays the single-player modes through (tools/unreal/pie_modes.py) in a standalone 1920x1080 game on L_Valley, unattended (the script starts each
# mode with LDSMode). Takes the editor lock. Log: Saved/Logs/ModeCheck.txt  ([modecheck] lines). Screenshots: Saved/Screenshots/**/modecheck_*.png
cd "$(dirname "$0")/../.." || exit 1
E="/c/Program Files/Epic Games/UE_5.9/Engine/Binaries/Win64"
W="$(pwd -W | tr / '\\')"
until mkdir "Saved/.editor_lock" 2>/dev/null; do sleep 15; done
timeout 1800 "$E/UnrealEditor.exe" "$W\\LatterDaySaints.uproject" "/Game/Maps/L_Valley?nowaves" -game -windowed -ResX=1920 -ResY=1080 "-ExecCmds=py $W\\tools\\unreal\\pie_modes.py" -nosplash -unattended -log=ModeCheck.txt
rmdir "Saved/.editor_lock"
grep "modecheck\|LogLDSModes\|LogLDSExplore\|LDSMode" "Saved/Logs/ModeCheck.txt" | sed 's/^\[[^]]*\]\[[^]]*\]//' | head -250
