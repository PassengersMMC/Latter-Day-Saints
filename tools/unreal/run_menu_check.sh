#!/bin/bash
export MSYS2_ARG_CONV_EXCL="*"
# usage: tools/unreal/run_menu_check.sh <main|pause>:<width>:<height> ...   e.g. main:1920:1080 main:1280:720 pause:1920:1080
# Runs menu_check.py in a real `-game -windowed` window per spec (one editor lock for the batch) and copies the screenshots to Saved/Screenshots/Menu.
cd "$(dirname "$0")/../.." || exit 1
E="/c/Program Files/Epic Games/UE_5.9/Engine/Binaries/Win64"
W="$(pwd -W | tr / '\\')"
mkdir -p Saved/Screenshots/Menu
until mkdir "Saved/.editor_lock" 2>/dev/null; do sleep 15; done
for spec in "$@"; do
  IFS=: read -r MODE RX RY <<< "$spec"
  MAP=/Game/Maps/L_MainMenu; [ "$MODE" != main ] && MAP="/Game/Maps/L_Valley?nowaves"
  rm -f Saved/Screenshots/WindowsEditor/${MODE}${RY}_*.png
  [ "$MODE" = esc ] && powershell -NoProfile -ExecutionPolicy Bypass -File tools/unreal/send_esc.ps1 "$W\\Saved\\Logs\\MenuCheck_${MODE}${RY}.txt" &
  LDS_MENU_MODE=$MODE LDS_MENU_TAG=${MODE}${RY} timeout 600 "$E/UnrealEditor.exe" "$W\\LatterDaySaints.uproject" "$MAP" -game -windowed -ResX=$RX -ResY=$RY "-ExecCmds=py $W\\tools\\unreal\\menu_check.py" -nosplash -unattended -log=MenuCheck_${MODE}${RY}.txt
  cp Saved/Screenshots/WindowsEditor/${MODE}${RY}_*.png Saved/Screenshots/Menu/ 2>/dev/null
  cp Saved/Screenshots/Windows/${MODE}${RY}_*.png Saved/Screenshots/Menu/ 2>/dev/null
done
rmdir "Saved/.editor_lock"
ls Saved/Screenshots/Menu
