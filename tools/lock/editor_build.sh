#!/bin/bash
# Run a C++ build or a package/cook: takes the exclusive lock, then waits for every editor_run job to finish.
# Usage: bash tools/lock/editor_build.sh <command> [args...]
cd "$(dirname "$0")/../.."
until mkdir Saved/.editor_lock 2>/dev/null; do sleep 10; done
trap 'rmdir Saved/.editor_lock' EXIT
mkdir -p Saved/.editor_slots
while ls -d Saved/.editor_slots/s* >/dev/null 2>&1; do sleep 5; done
"$@"
