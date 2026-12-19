#!/bin/bash
# usage: vm3_run.sh <spec.json abs> [log name] -- holds the editor lock; REIMPORT=1 re-imports the data tables first, BUILD=1 builds first.
# Shots (LDS_tune_<name>.png) are copied to Saved/Screenshots/VmV3/.
cd "$(dirname "$0")/../.." || exit 1
E="/c/Program Files/Epic Games/UE_5.9/Engine/Binaries/Win64"
W="$(pwd -W | tr / '\\')"
until mkdir "Saved/.editor_lock" 2>/dev/null; do sleep 15; done
if [ -n "$BUILD" ]; then
  "/c/Program Files/Epic Games/UE_5.9/Engine/Build/BatchFiles/Build.bat" LatterDaySaintsEditor Win64 Development "-Project=$W\\LatterDaySaints.uproject" -WaitMutex -NoHotReloadFromIDE > Saved/build_vm3.txt 2>&1
  grep -q "Result: Succeeded" Saved/build_vm3.txt || { tail -30 Saved/build_vm3.txt; rmdir "Saved/.editor_lock"; echo BUILD FAILED; exit 1; }
fi
if [ -n "$REIMPORT" ]; then
  timeout 900 "$E/UnrealEditor-Cmd.exe" "$W\\LatterDaySaints.uproject" -run=pythonscript "-script=$W\\tools\\unreal\\import_data_tables.py" -unattended -nop4 -nosplash -stdout -FullStdOutLogOutput 2>&1 | grep -E "\[data\]"
fi
if [ -n "$PY" ]; then
  timeout 1800 "$E/UnrealEditor-Cmd.exe" "$W\\LatterDaySaints.uproject" -run=pythonscript "-script=$W\\tools\\unreal\\$PY" -unattended -nop4 -nosplash -stdout -FullStdOutLogOutput > "Saved/vm3_py.txt" 2>&1
fi
if [ -n "$FULLPY" ]; then
  timeout 1800 "$E/UnrealEditor.exe" "$W\\LatterDaySaints.uproject" "-ExecCmds=py $W\\tools\\unreal\\$FULLPY" -nosplash -unattended -log=Vm3Full.txt
  cp "Saved/Logs/Vm3Full.txt" Saved/vm3_full.log 2>/dev/null
fi
if [ -n "$1" ]; then
LDS_TUNE="$1" LDS_TUNE_MAP="${MAP:-L_Sandbox}" timeout 1800 "$E/UnrealEditor.exe" "$W\\LatterDaySaints.uproject" "-ExecCmds=py $W\\tools\\unreal\\pie_vm_tune.py" -nosplash -unattended -log="${2:-Vm3.txt}"
mkdir -p Saved/Screenshots/VmV3
python -c "import json,shutil,sys,os; [shutil.copy('Saved/Screenshots/WindowsEditor/LDS_tune_%s.png'%v['name'],'Saved/Screenshots/VmV3/') for v in json.load(open(sys.argv[1])) if os.path.exists('Saved/Screenshots/WindowsEditor/LDS_tune_%s.png'%v['name'])]" "$1"
cp "Saved/Logs/${2:-Vm3.txt}" "Saved/vm3_last.log" 2>/dev/null
fi
rmdir "Saved/.editor_lock"; echo VM3_DONE
