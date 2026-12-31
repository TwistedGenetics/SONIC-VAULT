#!/bin/sh
# The one held-out run of FASTER-RULES.md.   run_faster_once.sh PYTHON TOOLS WORK_DIR OUT_DIR      refuses a second time
here=$(cd "$(dirname "$0")" && pwd)
ls "$4"/held-out-faster* > /dev/null 2>&1 && { echo "it was run already: $4"; exit 2; }
mkdir -p "$3"; : > "$4/held-out-faster-started"
"$1" "$here/faster.py" held-out "$2" "$3" "$4/held-out-faster" > "$3/faster.log" 2>&1; echo "exit $?"; tail -8 "$3/faster.log"
