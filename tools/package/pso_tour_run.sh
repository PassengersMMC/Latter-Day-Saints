#!/bin/bash
# Measure hitches over the scripted tour on a packaged build (no PSO logging). Run it as:
#   bash tools/lock/editor_build.sh bash tools/package/pso_tour_run.sh [archive_dir]   (exclusive: it needs the whole GPU for ~5 min)
# Prints the tour's "frames / over 33 ms / over 100 ms / worst" line and whether the bundled cache was opened.
cd "$(dirname "$0")/../.."
ARCH="${1:-Saved/PackagedTest}"
GS="$ARCH/Windows/LatterDaySaints/Saved"
"$ARCH/Windows/LatterDaySaints.exe" -windowed -resx=1280 -resy=720 -log -PsoTour -PsoTourQuit > /dev/null 2>&1
grep -E "LDSPsoTour: done|Opened FPipelineCacheFile|Could not open FPipelineCacheFile.*stable|PSOs? .*precompil" "$GS/Logs/LatterDaySaints.log" | cut -c1-220 | head -8
