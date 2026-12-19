#!/bin/bash
# usage: tools/unreal/build_then_tune.sh <spec.json> [map]   (editor lock: build the editor target, then take shots)
cd "$(dirname "$0")/../.." || exit 1
until mkdir "Saved/.editor_lock" 2>/dev/null; do sleep 15; done
powershell -NoProfile -ExecutionPolicy Bypass -File tools/build_editor.ps1 > Saved/vmfix_build.log 2>&1
echo "build exit $?"
rmdir "Saved/.editor_lock"
grep -E "error C|Error:|Result" Saved/vmfix_build.log | head
tools/unreal/run_tune.sh "$@"
