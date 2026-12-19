#!/bin/bash
# Package a Development Win64 build into Saved/Packaged. Takes the editor lock.
cd "$(dirname "$0")/../.."
ROOT="$(pwd -W)"
until mkdir "Saved/.editor_lock" 2>/dev/null; do sleep 15; done
trap 'rmdir Saved/.editor_lock' EXIT
"C:/Program Files/Epic Games/UE_5.9/Engine/Build/BatchFiles/RunUAT.bat" BuildCookRun \
  -project="$ROOT/LatterDaySaints.uproject" -platform=Win64 -clientconfig=Development \
  -build -cook -stage -pak -archive -archivedirectory="$ROOT/Saved/Packaged" -nop4 -utf8output -unattended -noP4 -compressed
