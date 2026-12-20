#!/bin/bash
# Record PSOs from a packaged Development build and expand them into the bundled cache. Run it as: bash tools/lock/editor_build.sh bash tools/package/gather_pso.sh   (exclusive lock, ~12 min).
# Usage: tools/package/gather_pso.sh [archive_dir (default Saved/PackagedTest)]
#   Needs a package made with Config/DefaultEngine.ini [DevOptions.Shaders] NeedsShaderStableKeys=true (the cook then leaves
#   Saved/Cooked/Windows/LatterDaySaints/Metadata/PipelineCaches/ShaderStableInfo-*.shk). The .shk files must come from the SAME cook as the exe.
#   1. runs <archive>/Windows/LatterDaySaints.exe -PsoTour -PsoTourQuit -logPSO (ULDSPsoTourSubsystem + the LDSPsoTour command)
#   2. ShaderPipelineCacheTools expand: *.rec.upipelinecache + the .shk files -> Build/Windows/PipelineCaches/LatterDaySaints_PCD3D_SM6.spc
# The next package run then builds Content/PipelineCaches/Windows/LatterDaySaints_PCD3D_SM6.stable.upipelinecache into the pak.
cd "$(dirname "$0")/../.."
W="$(pwd -W)"; E="/c/Program Files/Epic Games/UE_5.9/Engine/Binaries/Win64"
ARCH="${1:-Saved/PackagedTest}"
EXE="$ARCH/Windows/LatterDaySaints.exe"
[ -f "$EXE" ] || { echo "no $EXE"; exit 1; }
GS="$ARCH/Windows/LatterDaySaints/Saved"
rm -rf "$GS/CollectedPSOs"
# real rendering is needed (no -nullrhi): PSOs are only recorded for draws that happen
"$EXE" -windowed -resx=1280 -resy=720 -log -logPSO -PsoTour -PsoTourQuit > /dev/null 2>&1
grep "LDSPsoTour: done" "$GS/Logs/LatterDaySaints.log"
ls -la "$GS/CollectedPSOs"
mkdir -p Build/Windows/PipelineCaches Saved/PSOGather
cp "$GS"/CollectedPSOs/*.rec.upipelinecache Saved/PSOGather/
KEYS="$W/Saved/Cooked/Windows/LatterDaySaints/Metadata/PipelineCaches"
"$E/UnrealEditor-Cmd.exe" "$W/LatterDaySaints.uproject" -run=ShaderPipelineCacheTools expand "$W/Saved/PSOGather/*.rec.upipelinecache" "$KEYS/ShaderStableInfo-*.shk" \
  "$W/Build/Windows/PipelineCaches/LatterDaySaints_PCD3D_SM6.spc" -unattended -nop4 -nosplash -stdout -FullStdOutLogOutput > Saved/PSOGather/expand.log 2>&1
grep -i "Generated\|Loaded\|error" Saved/PSOGather/expand.log | tail -5
ls -la Build/Windows/PipelineCaches
