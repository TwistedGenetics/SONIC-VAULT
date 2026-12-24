#!/bin/bash
# The self-tests of the new screens (D-61) on macOS, with what a failure or a crash needs to be understood from the log alone.
# usage: mac_screens_selftests.sh APP SHOWCASE_DATA WORK OUT
# After a crash: the newest report that macOS wrote of it, then the same test once more under lldb with every thread's stack.
set -u
APP=$1; DATA=$2; WORK=$3; OUT=$4; bad=0
REPORTS="$HOME/Library/Logs/DiagnosticReports"
mkdir -p "$WORK" "$OUT"
sudo -n DevToolsSecurity -enable > /dev/null 2>&1 || true          # lldb may attach without a dialogue
fresh () { rm -rf "$WORK/$1-data"; cp -R "$DATA" "$WORK/$1-data"; }
for t in groups lists pack-drop save-add; do
  fresh $t; touch "$WORK/$t.started"
  "$APP" --$t-selftest "$OUT/$t-selftest" --db "$WORK/$t-data/library.sqlite" --peaks "$WORK/$t-data/peaks.sqlite"; rc=$?
  [ $rc -eq 0 ] && continue
  bad=1; echo "::error::$t self-test failed (exit $rc)"
  [ $rc -gt 128 ] || continue
  echo "===== $t: CRASHED, signal $((rc - 128)); the report of macOS"
  report=""
  for i in $(seq 30); do
    report=$(find "$REPORTS" -name 'SonicVault*' -newer "$WORK/$t.started" 2>/dev/null | head -1); [ -n "$report" ] && break; sleep 2
  done
  if [ -n "$report" ]; then python3 "$(dirname "$0")/print_crash_report.py" "$report" || head -c 60000 "$report"; else echo "(no report within a minute)"; fi
  echo "===== $t: once more under lldb"
  fresh $t
  # no `timeout` on macOS: a watchdog of our own ends this run after 5 minutes
  lldb --batch -o run -k "thread backtrace all" -k "quit 1" -- "$APP" --$t-selftest "$OUT/$t-again" --db "$WORK/$t-data/library.sqlite" --peaks "$WORK/$t-data/peaks.sqlite" > "$WORK/$t.lldb.txt" 2>&1 &
  debugger=$!
  ( sleep 300; kill $debugger ) > /dev/null 2>&1 & dog=$!              # writes nothing: it must not hold the log open
  wait $debugger; kill $dog 2>/dev/null
  tail -400 "$WORK/$t.lldb.txt"
  echo "===== $t: end"
done
exit $bad
