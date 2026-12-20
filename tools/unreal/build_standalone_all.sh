#!/bin/bash
# Rebuild L_Woods and L_Town end to end (docs/maps.md). The editor lock is taken once per GROUP of steps, held only while they run.
#   tools/unreal/build_standalone_all.sh [group ...]   a group is steps joined by +, e.g. cpp+ground woods+hills+campaign
#   steps: cpp ground woods hills campaign attach1 fort attach2 portals attach3
#   default groups: cpp+ground  woods+hills+campaign+attach1+fort+portals+attach3
cd "$(dirname "$0")/../.."
W="$(pwd -W)"; E="/c/Program Files/Epic Games/UE_5.9/Engine/Binaries/Win64"
GROUPS_="${@:-cpp+ground woods+hills+campaign+attach1+fort+portals+attach3}"
ed()  { local log=$1 script=$2; shift 2; env "$@" timeout 2400 "$E/UnrealEditor.exe" "$W\\LatterDaySaints.uproject" "-ExecCmds=py $W/$script" -nosplash -unattended -log=$log.txt; }
cmd() { local script=$1; shift; env "$@" timeout 1800 "$E/UnrealEditor-Cmd.exe" "$W\\LatterDaySaints.uproject" -run=pythonscript "-script=$W/$script" -unattended -nop4 -nosplash -stdout -FullStdOutLogOutput; }
step() {
  echo "=== $1 $(date +%T)"
  case $1 in
    cpp)      powershell -NoProfile -ExecutionPolicy Bypass -File tools/build_editor.ps1 || { echo BUILD FAILED; return 1; } ;;
    ground)   ed maps_ground tools/unreal/build_standalone_maps.py LDS_MAP_STEP=ground ;;
    woods)    cmd tools/unreal/build_woods_level.py LDS_WOODS_STANDALONE=1 ;;
    hills)    ed maps_hills_w tools/unreal/build_hills_level.py LDS_HILLS_TARGET=woods
              ed maps_hills_t tools/unreal/build_hills_level.py LDS_HILLS_TARGET=town ;;
    campaign) cmd tools/unreal/build_campaign_level.py LDS_WOODS_STANDALONE=1 ;;
    attach1)  ed maps_attach1 tools/unreal/build_standalone_maps.py LDS_MAP_STEP=attach LDS_MAPS=woods,town ;;
    fort)     ed maps_fort tools/unreal/build_fort_level.py LDS_FORT_TARGET=woods ;;
    attach2)  ed maps_attach2 tools/unreal/build_standalone_maps.py LDS_MAP_STEP=attach LDS_MAPS=woods ;;
    portals)  ed maps_portals tools/unreal/build_town_portals_level.py ;;
    attach3)  ed maps_attach3 tools/unreal/build_standalone_maps.py LDS_MAP_STEP=attach LDS_MAPS=woods,town ;;
  esac
  local rc=$?; echo "=== $1 done rc=$rc"; return $rc
}
for g in $GROUPS_; do
  until mkdir "Saved/.editor_lock" 2>/dev/null; do sleep 3; done
  echo "##### group $g got the lock $(date +%T)"
  for s in ${g//+/ }; do step $s || break; done
  rmdir "Saved/.editor_lock"
  echo "##### group $g released $(date +%T)"
done
