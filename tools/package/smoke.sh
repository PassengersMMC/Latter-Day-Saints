#!/bin/bash
# Smoke-test the packaged game: menu shot, then Valley shots. Takes the editor lock.
# Usage: tools/package/smoke.sh   (screenshots go to Saved/pkgshots)
cd "$(dirname "$0")/../.."
W="$(pwd -W)"; G=Saved/Packaged/Windows/LatterDaySaints.exe
mkdir -p Saved/pkgshots
until mkdir Saved/.editor_lock 2>/dev/null; do sleep 15; done
trap 'rmdir Saved/.editor_lock' EXIT
shot() { powershell -NoProfile -ExecutionPolicy Bypass -File "$W/tools/package/shot.ps1" "$W/Saved/pkgshots/$1.png"; }
./$G -windowed -resx=1280 -resy=720 -log > /dev/null 2>&1 &
sleep 45; shot menu
taskkill //IM LatterDaySaints.exe //F > /dev/null 2>&1; sleep 5
./$G -windowed -resx=1280 -resy=720 -log -ExecCmds="open L_Valley,stat fps,stat unit" > /dev/null 2>&1 &
sleep 60; shot valley_60
sleep 60; shot valley_120
sleep 60; shot valley_180
taskkill //IM LatterDaySaints.exe //F > /dev/null 2>&1
