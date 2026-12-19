#!/bin/bash
# usage: build_then_tune_q.sh <spec.json abs path> [logname]  -- retries the build (other agents may be mid-edit) then tunes, holding the editor lock throughout
cd "$(dirname "$0")/../.." || exit 1
E="/c/Program Files/Epic Games/UE_5.9/Engine/Binaries/Win64"
W="$(pwd -W | tr / '\\')"
for try in $(seq 1 30); do
  until mkdir "Saved/.editor_lock" 2>/dev/null; do sleep 15; done
  "/c/Program Files/Epic Games/UE_5.9/Engine/Build/BatchFiles/Build.bat" LatterDaySaintsEditor Win64 Development "-Project=$W\\LatterDaySaints.uproject" -WaitMutex -NoHotReloadFromIDE ${NOUNITY:+-DisableUnity} > Saved/build_vm.txt 2>&1
  if grep -q "Result: Succeeded" Saved/build_vm.txt; then
    LDS_TUNE="$1" LDS_TUNE_MAP=L_Sandbox timeout 1800 "$E/UnrealEditor.exe" "$W\\LatterDaySaints.uproject" "-ExecCmds=py $W\\tools\\unreal\\pie_vm_tune.py" -nosplash -unattended -log="${2:-VmTune.txt}"
    mkdir -p Saved/Screenshots/VmFix
    python -c "import json,shutil,sys,os; [shutil.copy('Saved/Screenshots/WindowsEditor/LDS_tune_%s.png'%v['name'],'Saved/Screenshots/VmFix/') for v in json.load(open(sys.argv[1])) if os.path.exists('Saved/Screenshots/WindowsEditor/LDS_tune_%s.png'%v['name'])]" "$1"
    rmdir "Saved/.editor_lock"; echo "TUNED after $try tries"; exit 0
  fi
  rmdir "Saved/.editor_lock"; sleep 180
done
echo "BUILD NEVER SUCCEEDED"; exit 1
