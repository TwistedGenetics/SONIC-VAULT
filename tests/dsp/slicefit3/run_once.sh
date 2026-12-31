#!/bin/sh
# The one held-out run of RULES.md.   run_once.sh PYTHON TOOL WORK_DIR OUT_DIR
# Refuses when a result is there already. Every part is run whatever the one before it says.
here=$(cd "$(dirname "$0")" && pwd); py=$1; tool=$2; work=$3; out=$4
ls "$out"/held-out-* > /dev/null 2>&1 && { echo "it was run already: $out"; exit 2; }
mkdir -p "$out" "$work"
"$py" "$here/laws.py" "$tool" "$work" 874300001 > "$out/held-out-laws.txt" 2>&1; echo "laws: exit $?"; grep -E "PASS|FAIL|ERROR|Error" "$out/held-out-laws.txt"
part() { name=$1; shift; "$py" "$here/judge3.py" "$tool" "$work" "$out/held-out-$name" "$@" > "$work/held-$name.log" 2>&1; echo "$name: exit $?"; grep -E "^/[23]|^The instrument|Error|ERROR" "$work/held-$name.log"; }
part natural natural 874100001 874100101 "$here/heldout-d74.json"
part stress  stress  874200001 874200101 0.85
