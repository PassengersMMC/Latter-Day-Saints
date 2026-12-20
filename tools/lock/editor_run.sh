#!/bin/bash
# Run an editor/PIE/headless job that does NOT build C++ or package. Up to SLOTS such jobs run at once.
# Usage: bash tools/lock/editor_run.sh <command> [args...]
# Waits while a build/package holds Saved/.editor_lock (builds need every editor closed: the DLLs are locked).
#
# Watchdog (when the command has -log=<Name>): closes THIS job's editor if its Python script dies
# (a "LogPython: Error: Traceback" with no new log output for 45 s) or the log stops growing for
# LDS_IDLE_SECS (default 240). A self-driving script that throws stops ticking and the editor would
# otherwise sit idle until the outer timeout.
cd "$(dirname "$0")/../.."
SLOTS=${LDS_EDITOR_SLOTS:-2}
IDLE=${LDS_IDLE_SECS:-240}
mkdir -p Saved/.editor_slots

LOGNAME=""
for a in "$@"; do case "$a" in -log=*) LOGNAME="${a#-log=}";; esac; done

watchdog() {   # $1 = pid of the job
  local log="Saved/Logs/$LOGNAME" last_size=-1 still=0 tb_still=0
  sleep 30
  while kill -0 "$1" 2>/dev/null; do
    sleep 15
    [ -f "$log" ] || continue
    local size; size=$(stat -c %s "$log" 2>/dev/null || echo 0)
    if [ "$size" = "$last_size" ]; then still=$((still + 15)); else still=0; last_size=$size; fi
    if grep -q "LogPython: Error: Traceback" "$log" 2>/dev/null; then tb_still=$still; else tb_still=0; fi
    if [ "$tb_still" -ge 45 ] || [ "$still" -ge "$IDLE" ]; then
      echo "[editor_run] watchdog: closing the editor for -log=$LOGNAME (script died or idle ${still}s)" >&2
      powershell -NoProfile -Command "Get-CimInstance Win32_Process -Filter \"Name like 'UnrealEditor%'\" | Where-Object { \$_.CommandLine -like '*-log=$LOGNAME*' } | ForEach-Object { Stop-Process -Id \$_.ProcessId -Force }" >/dev/null 2>&1
      return
    fi
  done
}

while true; do
  if [ ! -d Saved/.editor_lock ]; then
    for i in $(seq 1 "$SLOTS"); do
      if mkdir "Saved/.editor_slots/s$i" 2>/dev/null; then
        if [ -d Saved/.editor_lock ]; then rmdir "Saved/.editor_slots/s$i"; break; fi   # a build got in first: back off
        echo "$$ $(date +%H:%M:%S) $*" > "Saved/.editor_slots/s$i.owner" 2>/dev/null
        trap 'rm -f "Saved/.editor_slots/s'"$i"'.owner"; rmdir "Saved/.editor_slots/s'"$i"'"' EXIT
        "$@" &
        JOB=$!
        if [ -n "$LOGNAME" ]; then watchdog "$JOB" & WD=$!; fi
        wait "$JOB"; RC=$?
        [ -n "$WD" ] && kill "$WD" 2>/dev/null
        exit $RC
      fi
    done
  fi
  sleep 10
done
