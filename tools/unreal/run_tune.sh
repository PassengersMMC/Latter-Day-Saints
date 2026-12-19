#!/bin/bash
# usage: tools/unreal/run_tune.sh <spec.json abs path> [map]   (takes the editor lock; shots land in Saved/Screenshots/WindowsEditor/LDS_tune_<name>.png)
cd "$(dirname "$0")/../.." || exit 1
E="/c/Program Files/Epic Games/UE_5.9/Engine/Binaries/Win64"
W="$(pwd -W | tr / '\\')"
until mkdir "Saved/.editor_lock" 2>/dev/null; do sleep 15; done
LDS_TUNE="$1" LDS_TUNE_MAP="${2:-L_Sandbox}" timeout 1800 "$E/UnrealEditor.exe" "$W\\LatterDaySaints.uproject" "-ExecCmds=py $W\\tools\\unreal\\pie_vm_tune.py" -nosplash -unattended -log=Tune.txt
# copy this run's shots out before another agent's run can clear the folder
mkdir -p Saved/Screenshots/VmFix
python -c "import json,shutil,sys; [shutil.copy('Saved/Screenshots/WindowsEditor/LDS_tune_%s.png'%v['name'],'Saved/Screenshots/VmFix/') for v in json.load(open(sys.argv[1])) if __import__('os').path.exists('Saved/Screenshots/WindowsEditor/LDS_tune_%s.png'%v['name'])]" "$1"
rmdir "Saved/.editor_lock"
