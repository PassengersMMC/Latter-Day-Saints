#!/bin/bash
# usage: tools/unreal/run_mp_check.sh [coop|duel|gungame]
# Two standalone games on this machine: a listen-server host on L_Valley and a client that joins 127.0.0.1, each running tools/unreal/pie_mp.py
# (LDS_ROLE=host|client). Takes the editor lock for the whole run. Logs: Saved/Logs/MpHost.txt and MpClient.txt ([mpcheck] and [netcheck] lines).
SCEN=${1:-coop}
cd "$(dirname "$0")/../.." || exit 1
E="/c/Program Files/Epic Games/UE_5.9/Engine/Binaries/Win64"
W="$(pwd -W | tr / '\\')"
case "$SCEN" in
  duel) MAP="/Game/Maps/L_Valley?listen?mode=duel" ;;
  gungame) MAP="/Game/Maps/L_Valley?listen?mode=gungame" ;;
  *) MAP="/Game/Maps/L_Valley?listen" ;;
esac
[ -n "$LDS_HAVE_LOCK" ] || until mkdir "Saved/.editor_lock" 2>/dev/null; do sleep 15; done
mkdir -p Saved/mp; rm -f Saved/mp/phase.txt
LDS_ROLE=host LDS_SCENARIO=$SCEN timeout 1200 "$E/UnrealEditor.exe" "$W\\LatterDaySaints.uproject" "$MAP" -game -windowed -ResX=960 -ResY=540 -WinX=0 -WinY=0 "-ExecCmds=py $W\\tools\\unreal\\pie_mp.py" -nosplash -unattended -nosound -log=MpHost.txt &
HOST=$!
sleep 60
LDS_ROLE=client LDS_SCENARIO=$SCEN timeout 1100 "$E/UnrealEditor.exe" "$W\\LatterDaySaints.uproject" 127.0.0.1 -game -windowed -ResX=960 -ResY=540 -WinX=980 -WinY=0 "-ExecCmds=py $W\\tools\\unreal\\pie_mp.py" -nosplash -unattended -nosound -log=MpClient.txt &
CLIENT=$!
wait $HOST $CLIENT
[ -n "$LDS_HAVE_LOCK" ] || rmdir "Saved/.editor_lock"
for f in MpHost MpClient; do echo "=== $f"; grep "mpcheck\|netcheck\|\[pvp\]\|\[net\]" "Saved/Logs/$f.txt" | sed 's/^\[[^]]*\]\[[^]]*\]//' | head -400; done
