#!/bin/bash
# Package a Development Win64 build into Saved/Packaged (or $ARCHIVE, e.g. ARCHIVE=Saved/PackagedTest). Run it as: bash tools/lock/editor_build.sh bash tools/package/package.sh
cd "$(dirname "$0")/../.."
ROOT="$(pwd -W)"
"C:/Program Files/Epic Games/UE_5.9/Engine/Build/BatchFiles/RunUAT.bat" BuildCookRun \
  -project="$ROOT/LatterDaySaints.uproject" -platform=Win64 -clientconfig=Development \
  -build -cook -stage -pak -archive -archivedirectory="$ROOT/${ARCHIVE:-Saved/Packaged}" -nop4 -utf8output -unattended -noP4 -compressed
