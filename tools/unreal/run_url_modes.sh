#!/bin/bash
# usage: tools/unreal/run_url_modes.sh   -- opens each ?mode= URL standalone (-game, not unattended) and shoots it (pie_url.py). Takes the editor lock itself.
# Log per URL: Saved/Logs/Url_<tag>.txt  ([urlcheck], LogLDSModes, LogLDSExplore lines are echoed)
cd "$(dirname "$0")/../.." || exit 1
E="/c/Program Files/Epic Games/UE_5.9/Engine/Binaries/Win64"
W="$(pwd -W | tr / '\\')"
until mkdir "Saved/.editor_lock" 2>/dev/null; do sleep 15; done
run() { # tag url [cmds]
  LDS_URL_TAG=$1 LDS_URL_CMDS="$3" timeout 600 "$E/UnrealEditor.exe" "$W\\LatterDaySaints.uproject" "$2" -game -windowed -ResX=1280 -ResY=720 "-ExecCmds=py $W\\tools\\unreal\\pie_url.py" -nosplash -log=Url_$1.txt >/dev/null 2>&1
  grep -a "urlcheck\|LogLDSModes\|LogLDSExplore\|RegistrationFailed\|LogNavigation: Warning" "Saved/Logs/Url_$1.txt" | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-220 | head -30
}
for spec in ${LDS_URLS:-rig monsters explore walk_woods walk_town walk_river}; do
  case $spec in
    rig) run rig "/Game/Maps/L_Valley?mode=rig";;
    monsters) run monsters "/Game/Maps/L_Valley?mode=monsters";;
    explore) run explore "/Game/Maps/L_Valley?mode=explore" "LDSMode lit 7";;
    walk_woods) run walk_woods "/Game/Maps/L_Valley?mode=walk?study=woods";;
    walk_town) run walk_town "/Game/Maps/L_Valley?mode=walk?study=town";;
    rig_town) LDS_URL_TP="37800,1200,-2750" run rig_town "/Game/Maps/L_Valley?mode=rig" "LDSSpawn rig 1 12";;   # B-026
    rig_ledge) LDS_URL_TP="4600,5350,900" run rig_ledge "/Game/Maps/L_Valley?nowaves" "LDSSpawn rig 1 15";;   # B-022
    walk_river) run walk_river "/Game/Maps/L_Valley?mode=walk?study=river";;
  esac
done
rmdir "Saved/.editor_lock"
