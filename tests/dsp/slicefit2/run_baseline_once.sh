#!/bin/sh
# The runs of BASELINE-PREREGISTRATION.md.   run_baseline_once.sh PYTHON TOOL EVENTS WORK_DIR OUT_DIR RECORDS
# Refuses when a result is there already. Every part is run whatever the one before it says.
here=$(cd "$(dirname "$0")" && pwd); py=$1; tool=$2; events=$3; work=$4; out=$5; rec=$6
[ -e "$out/baseline-fresh-natural-2.txt" ] && { echo "it was run already: $out"; exit 2; }
mkdir -p "$out" "$work"
part() { name=$1; v=$2; shift 2; "$py" "$here/baseline.py" "$tool" "$events" "$v" "$work" "$out/baseline-$name" "$@" > "$work/$name.log" 2>&1; echo "$name: exit $?"; grep -E "^Supp|^The B5|ERROR|Error" "$work/$name.log"; }
part fresh-natural-2 2 natural 826100001 826100101 "$here/heldout-d71.json"
part fresh-stress-2  2 stress  826200001 826200101 0.65
part d70-natural-2   2 natural 812344001 812344101 "$here/heldout.json" "$rec/b5-natural-2.txt"
part d70-stress-2    2 stress  812355001 812355101 0.4 "$rec/b5-stress-new-2.txt"
part d70-stress-1    1 stress  812355001 812355101 0.4 "$rec/b5-stress-new-1.txt"
part d69-stress-2    2 stress  740227001 740227101 0.9 "$rec/b5-stress-old-2.txt"
