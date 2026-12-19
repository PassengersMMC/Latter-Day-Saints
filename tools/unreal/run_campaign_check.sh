#!/bin/bash
# usage: tools/unreal/run_campaign_check.sh [pie]
# Plays the campaign through (tools/unreal/pie_campaign.py) in a standalone 1920x1080 game on L_Valley?mode=campaign, or in the editor's PIE with "pie".
# Takes the editor lock. Log: Saved/Logs/CampCheck.txt  ([campcheck] lines). Screenshots: Saved/Screenshots/**/campcheck_*.png
cd "$(dirname "$0")/../.." || exit 1
E="/c/Program Files/Epic Games/UE_5.9/Engine/Binaries/Win64"
W="$(pwd -W | tr / '\\')"
until mkdir "Saved/.editor_lock" 2>/dev/null; do sleep 15; done
if [ "$1" = "pie" ]; then
  LDS_CAMP_PIE=1 timeout 1800 "$E/UnrealEditor.exe" "$W\\LatterDaySaints.uproject" "-ExecCmds=py $W\\tools\\unreal\\pie_campaign.py" -nosplash -unattended -log=CampCheck.txt
else
  timeout 1800 "$E/UnrealEditor.exe" "$W\\LatterDaySaints.uproject" "/Game/Maps/L_Valley?mode=campaign" -game -windowed -ResX=1920 -ResY=1080 "-ExecCmds=py $W\\tools\\unreal\\pie_campaign.py" -nosplash -unattended -log=CampCheck.txt
fi
rmdir "Saved/.editor_lock"
grep "campcheck\|LogLDSCampaign" "Saved/Logs/CampCheck.txt" | sed 's/^\[[^]]*\]\[[^]]*\]//' | head -200
